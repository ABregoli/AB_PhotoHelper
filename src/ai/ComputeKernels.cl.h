/*
 * Funzioni di calcolo condivise tra CPU (C++) e GPU (OpenCL C).
 *
 * Questo file viene incluso dal C++ e, come testo, compilato a runtime dal driver OpenCL:
 * per questo usa solo il sottoinsieme comune ai due linguaggi (niente classi, niente std::).
 *   - PH_REAL  : double su CPU, float su GPU (non tutte le GPU supportano fp64)
 *   - R(x)     : costante letterale del tipo giusto
 */
#ifndef PH_COMPUTE_KERNELS
#define PH_COMPUTE_KERNELS

#ifdef __OPENCL_VERSION__
#define PH_REAL float
#define R(x) x##f
#define PH_GLOBAL __global
#define PH_CONST __global const
#define PH_INLINE inline
#else
#include <cmath>
#define PH_REAL double
#define R(x) x
#define PH_GLOBAL
#define PH_CONST const
#define PH_INLINE inline
using std::exp;
using std::fabs;
using std::log2;
using std::pow;
using std::sqrt;
using std::cos;
using std::sin;
#endif

/* Indici del vettore dei parametri dell'esposizione. */
#define P_EV100 0
#define P_FLASH 1           /* 1 se ci sono flash */
#define P_FLASH_N100 2      /* diaframma corretto dei flash a ISO 100 */
#define P_BASE_ISO 3
#define P_USABLE_ISO 4
#define P_VIDEO 5
#define P_VIDEO_SHUTTER 6
#define P_MOTION_LIMIT 7    /* 1e30 = nessun limite */
#define P_HANDHELD_LIMIT 8
#define P_NIGHT_TRIPOD 9
#define P_WANTS_INFINITY 10
#define P_REQUIRED_DOF 11
#define P_GOAL_PREF 12      /* 0 = sfocato (ritratto/evento/video), 1 = f/8 (prodotto/paesaggio/notte), 2 = sport */
#define P_MAX_N 13
#define P_DIFFRACTION_N 14
#define P_SHARP_GOAL 15     /* 1 per prodotto/paesaggio: evita la tutta apertura */
#define P_COUNT 16

/* Costo di una combinazione diaframma n / tempo t / ISO; restituisce anche l'errore di esposizione. */
PH_INLINE PH_REAL ph_candidate_cost(PH_CONST PH_REAL* p, PH_REAL n, PH_REAL t, PH_REAL iso, PH_REAL dofTotal,
                                    PH_REAL farInfinite, PH_REAL* errOut) {
    const PH_REAL ambErr = p[P_EV100] + log2(iso / R(100.0)) - log2(n * n / t);
    PH_REAL err = ambErr;
    if (p[P_FLASH] > R(0.5)) {
        const PH_REAL flashErr = R(2.0) * log2(p[P_FLASH_N100] * sqrt(iso / R(100.0)) / n);
        err = log2(pow(R(2.0), flashErr) + pow(R(2.0), ambErr));
    }
    PH_REAL cost = (err > R(0.0) ? R(14.0) : R(10.0)) * err * err;
    /* Rumore. */
    cost += R(0.35) * log2(iso / p[P_BASE_ISO]);
    if (iso > p[P_USABLE_ISO]) {
        const PH_REAL k = log2(iso / p[P_USABLE_ISO]);
        cost += R(3.0) * k * k + R(1.0);
    }
    /* Mosso. */
    if (p[P_VIDEO] > R(0.5)) {
        cost += R(6.0) * fabs(log2(t / p[P_VIDEO_SHUTTER]));
    } else if (t > p[P_MOTION_LIMIT]) {
        const PH_REAL k = log2(t / p[P_MOTION_LIMIT]);
        cost += R(2.0) + R(8.0) * k * k;
    } else if (t > p[P_HANDHELD_LIMIT]) {
        const PH_REAL k = log2(t / p[P_HANDHELD_LIMIT]);
        cost += R(1.0) + R(4.0) * k * k;
    }
    if (p[P_NIGHT_TRIPOD] > R(0.5)) {
        const PH_REAL tt = t * R(30.0);
        cost -= R(0.1) * log2(tt > R(1.0) ? tt : R(1.0));
    }
    /* Profondità di campo. */
    if (p[P_WANTS_INFINITY] > R(0.5)) {
        if (farInfinite < R(0.5)) cost += R(3.0);
    } else if (dofTotal < p[P_REQUIRED_DOF]) {
        const PH_REAL k = log2(p[P_REQUIRED_DOF] / (dofTotal > R(0.0001) ? dofTotal : R(0.0001)));
        cost += R(5.0) * k * k;
    }
    if (p[P_GOAL_PREF] < R(0.5))
        cost += R(0.45) * log2(n / p[P_MAX_N]);
    else if (p[P_GOAL_PREF] < R(1.5))
        cost += R(0.6) * fabs(log2(n / R(8.0)));
    else
        cost += R(0.2) * log2(n / p[P_MAX_N]);
    /* Diffrazione e morbidezza a tutta apertura. */
    if (n > p[P_DIFFRACTION_N]) cost += R(0.8) * log2(n / p[P_DIFFRACTION_N]);
    if (p[P_SHARP_GOAL] > R(0.5) && n < p[P_MAX_N] * R(1.2)) cost += R(0.3);
    *errOut = err;
    return cost;
}

/* Luci per la mappa: 5 valori ciascuna (x, y, angolo in radianti, lux a 1 m, riservato). */
#define L_STRIDE 5

/* Illuminamento (lux) nel punto (px, py) del piano, senza la luce ambiente. */
PH_INLINE PH_REAL ph_point_lux(PH_CONST PH_REAL* lights, int count, PH_REAL px, PH_REAL py) {
    PH_REAL total = R(0.0);
    for (int i = 0; i < count; ++i) {
        PH_CONST PH_REAL* l = lights + i * L_STRIDE;
        const PH_REAL dx = px - l[0], dy = py - l[1];
        PH_REAL d = sqrt(dx * dx + dy * dy);
        const PH_REAL f = d > R(1e-6) ? (cos(l[2]) * dx + sin(l[2]) * dy) / d : R(1.0);
        if (d < R(0.3)) d = R(0.3);
        /* l[4] > 0.5: lampadina nuda, emette in tutte le direzioni */
        const PH_REAL dir = l[4] > R(0.5) ? R(1.0) : (f > R(0.0) ? R(0.25) + R(0.75) * f : R(0.03));
        total += l[3] * dir / (d * d);
    }
    return total;
}

#ifdef __OPENCL_VERSION__
__kernel void evaluate_candidates(__global const float* params, __global const float* cand, __global float* out,
                                  int count) {
    const int i = get_global_id(0);
    if (i >= count) return;
    __global const float* c = cand + i * 5; /* n, t, iso, dofTotal, farInfinite */
    float err;
    const float cost = ph_candidate_cost(params, c[0], c[1], c[2], c[3], c[4], &err);
    out[i * 2] = cost;
    out[i * 2 + 1] = err;
}

/* Mappa: per ogni pixel calcola il lux e scrive l'EV100 (log2(lux / 2.5)). */
__kernel void light_map(__global const float* lights, int count, float ambient, float originX, float originY,
                        float metersPerPixel, int width, int height, __global float* out) {
    const int px = get_global_id(0), py = get_global_id(1);
    if (px >= width || py >= height) return;
    const float x = originX + px * metersPerPixel, y = originY + py * metersPerPixel;
    const float lux = ambient + ph_point_lux(lights, count, x, y);
    out[py * width + px] = log2(lux / 2.5f);
}
#endif

#endif /* PH_COMPUTE_KERNELS */
