/*
 * Anteprima dello scatto sulla GPU (OpenCL C, compilato a runtime dal driver).
 *
 * È la versione in float del ray tracer di src/core/ShotRender.cpp: stesso pavimento, stesse
 * primitive (pannelli, sfere, parallelepipedi, dischi, cilindri), stessi manichini SDF con
 * occlusione e ombre morbide, stesso modello di luce. Ogni work-item calcola un pixel con i suoi
 * campioni di sovracampionamento; sfocato, mosso e rumore restano sulla CPU.
 *
 * I dati arrivano "impacchettati" in array di float (vedi ShotRender.cpp, packForGpu):
 *   geo   : GP_STRIDE float per primitiva
 *   fprim : FP_STRIDE float per parte di manichino
 *   figs  : FG_STRIDE float per manichino
 *   lights: LS_STRIDE float per luce
 *   P     : parametri della fotocamera e dell'esposizione (indici SP_*)
 */

#define GP_STRIDE 20
#define FP_STRIDE 18
#define FG_STRIDE 26
#define LS_STRIDE 12

#define SP_ORIGIN 0
#define SP_FWD 3
#define SP_RIGHT 6
#define SP_UP 9
#define SP_HALFW 12
#define SP_HALFH 13
#define SP_FLOOR 14
#define SP_OUTDOOR 17
#define SP_AMBLUX 18
#define SP_AMBC 19
#define SP_LUXCORRECT 22
#define SP_FLASHFIRES 23
#define SP_SHUTTER 24
#define SP_COUNT 25

#define TMIN 0.05f
#define LAYER_BACKGROUND 0
#define LAYER_SUBJECT 1
#define LAYER_OTHER 2
#define MAT_SKIN 0
#define MAT_HAIR 4

typedef struct {
    float t;
    float3 n;
    float3 alb;
    float3 em;
    int layer;
    float ao;
    float wrap;
    int fig;
} Hit;

inline float3 v3(__global const float* g) { return (float3)(g[0], g[1], g[2]); }

inline void set_hit(Hit* h, float t, float3 n, __global const float* g, int emit) {
    h->t = t;
    h->n = n;
    h->alb = v3(g + 11);
    h->em = emit ? v3(g + 14) : (float3)(0.0f);
    h->layer = (int)g[1];
}

/* Pannello verticale: g[3..9] = cx, cy, nx, ny, larghezza, z0, z1. */
void hit_panel(float3 o, float3 d, __global const float* g, Hit* h) {
    const float3 n = (float3)(g[5], g[6], 0.0f);
    const float den = dot(d, n);
    if (fabs(den) < 1e-6f) return;
    const float3 c = (float3)(g[3], g[4], 0.0f);
    const float t = dot(c - o, n) / den;
    if (t <= TMIN || t >= h->t) return;
    const float3 p = o + d * t;
    const float3 tg = (float3)(-n.y, n.x, 0.0f);
    if (fabs(dot(p - c, tg)) > g[7] * 0.5f || p.z < g[8] || p.z > g[9]) return;
    const int front = den < 0.0f;
    set_hit(h, t, front ? n : -n, g, front || g[2] > 0.5f);
}

/* Sfera: g[3..6] = centro, raggio. */
void hit_sphere(float3 o, float3 d, __global const float* g, Hit* h) {
    const float3 oc = o - v3(g + 3);
    const float b = dot(oc, d), cc = dot(oc, oc) - g[6] * g[6];
    const float disc = b * b - cc;
    if (disc < 0.0f) return;
    const float t = -b - sqrt(disc);
    if (t <= TMIN || t >= h->t) return;
    set_hit(h, t, normalize(o + d * t - v3(g + 3)), g, 1);
}

/* Parallelepipedo: g[3..10] = cx, cy, fx, fy, larghezza, profondità, z0, z1. */
void hit_box(float3 o, float3 d, __global const float* g, Hit* h) {
    const float3 f = (float3)(g[5], g[6], 0.0f), sd = (float3)(-g[6], g[5], 0.0f);
    const float3 rel = o - (float3)(g[3], g[4], 0.0f);
    float ol[3], dl[3], lo[3], hi[3];
    ol[0] = dot(rel, f); ol[1] = dot(rel, sd); ol[2] = rel.z;
    dl[0] = dot(d, f); dl[1] = dot(d, sd); dl[2] = d.z;
    lo[0] = -g[8] * 0.5f; lo[1] = -g[7] * 0.5f; lo[2] = g[9];
    hi[0] = g[8] * 0.5f; hi[1] = g[7] * 0.5f; hi[2] = g[10];
    float tNear = -1e30f, tFar = 1e30f, sign = 1.0f;
    int axis = 0;
    for (int i = 0; i < 3; ++i) {
        if (fabs(dl[i]) < 1e-12f) {
            if (ol[i] < lo[i] || ol[i] > hi[i]) return;
            continue;
        }
        float t0 = (lo[i] - ol[i]) / dl[i], t1 = (hi[i] - ol[i]) / dl[i], s0 = -1.0f;
        if (t0 > t1) { const float tmp = t0; t0 = t1; t1 = tmp; s0 = 1.0f; }
        if (t0 > tNear) { tNear = t0; axis = i; sign = s0; }
        tFar = fmin(tFar, t1);
    }
    if (tNear > tFar || tNear <= TMIN || tNear >= h->t) return;
    const float3 n = axis == 0 ? f : axis == 1 ? sd : (float3)(0.0f, 0.0f, 1.0f);
    set_hit(h, tNear, n * sign, g, 0);
}

/* Disco orizzontale: g[3..6] = cx, cy, r, z. */
void hit_disk(float3 o, float3 d, __global const float* g, Hit* h) {
    if (fabs(d.z) < 1e-9f) return;
    const float t = (g[6] - o.z) / d.z;
    if (t <= TMIN || t >= h->t) return;
    const float3 p = o + d * t;
    const float dx = p.x - g[3], dy = p.y - g[4];
    if (dx * dx + dy * dy > g[5] * g[5]) return;
    set_hit(h, t, (float3)(0.0f, 0.0f, o.z > g[6] ? 1.0f : -1.0f), g, 0);
}

/* Cilindro verticale: g[3..7] = cx, cy, r, z0, z1. */
void hit_cylinder(float3 o, float3 d, __global const float* g, Hit* h) {
    const float ox = o.x - g[3], oy = o.y - g[4], r = g[5];
    const float a = d.x * d.x + d.y * d.y, b = 2.0f * (ox * d.x + oy * d.y), c = ox * ox + oy * oy - r * r;
    const float disc = b * b - 4.0f * a * c;
    if (a < 1e-9f || disc < 0.0f) return;
    const float t = (-b - sqrt(disc)) / (2.0f * a);
    if (t <= TMIN || t >= h->t) return;
    const float3 p = o + d * t;
    if (p.z < g[6] || p.z > g[7]) return;
    set_hit(h, t, normalize((float3)(p.x - g[3], p.y - g[4], 0.0f)), g, 0);
}

/* ------------------------------------------------------------------ manichini (SDF) */

float sd_round_cone(float3 p, float3 a, float3 b, float r1, float r2) {
    const float3 ba = b - a;
    const float l2 = dot(ba, ba), rr = r1 - r2, a2 = l2 - rr * rr, il2 = 1.0f / l2;
    const float3 pa = p - a;
    const float y = dot(pa, ba), z = y - l2;
    const float3 xv = pa * l2 - ba * y;
    const float x2 = dot(xv, xv), y2 = y * y * l2, z2 = z * z * l2;
    const float k = (rr > 0.0f ? 1.0f : rr < 0.0f ? -1.0f : 0.0f) * rr * rr * x2;
    if ((z > 0.0f ? 1.0f : -1.0f) * a2 * z2 > k) return sqrt(x2 + z2) * il2 - r2;
    if ((y > 0.0f ? 1.0f : -1.0f) * a2 * y2 < k) return sqrt(x2 + y2) * il2 - r1;
    return (sqrt(x2 * a2 * il2) + y * rr) * il2 - r1;
}

float sd_ellipsoid(float3 q, float3 r) {
    const float3 a = q / r, b = q / (r * r);
    const float k0 = length(a), k1 = length(b);
    return k1 > 1e-12f ? k0 * (k0 - 1.0f) / k1 : -fmin(r.x, fmin(r.y, r.z));
}

inline float smin_k(float a, float b, float k) {
    const float h = fmax(k - fabs(a - b), 0.0f) / k;
    return fmin(a, b) - h * h * k * 0.25f;
}

/* Distanza dal manichino fg e materiale della parte più vicina. */
float figure_dist(__global const float* fg, __global const float* fprim, float3 p, int* mat) {
    const float k = 0.035f;
    const float3 f = (float3)(fg[2], fg[3], 0.0f), sd = (float3)(fg[4], fg[5], 0.0f);
    const int start = (int)fg[8], count = (int)fg[9];
    float d = 1e9f, nearest = 1e9f;
    int m = 1;
    for (int i = 0; i < count; ++i) {
        __global const float* pr = fprim + (start + i) * FP_STRIDE;
        const float bound = length(p - v3(pr + 13)) - pr[16];
        if (bound > d + k) continue;
        float di;
        if (pr[0] > 0.5f) {
            const float3 q = p - v3(pr + 1);
            di = sd_ellipsoid((float3)(dot(q, sd), dot(q, f), q.z), v3(pr + 9));
        } else {
            di = sd_round_cone(p, v3(pr + 1), v3(pr + 4), pr[7], pr[8]);
        }
        const int pm = (int)pr[12];
        if (di < nearest - (pm == MAT_HAIR ? 0.004f : 0.0f)) { nearest = di; m = pm; }
        d = d >= 1e8f ? di : smin_k(d, di, k);
    }
    *mat = m;
    return d;
}

int figure_bounds(__global const float* fg, float3 o, float3 d, float* t0, float* t1) {
    const float ox = o.x - fg[0], oy = o.y - fg[1], R = fg[6], top = fg[7];
    const float a = d.x * d.x + d.y * d.y, b = 2.0f * (ox * d.x + oy * d.y), c = ox * ox + oy * oy - R * R;
    if (a < 1e-12f) {
        if (c > 0.0f) return 0;
        *t0 = 0.0f;
        *t1 = 1e9f;
    } else {
        const float disc = b * b - 4.0f * a * c;
        if (disc < 0.0f) return 0;
        const float sq = sqrt(disc);
        *t0 = (-b - sq) / (2.0f * a);
        *t1 = (-b + sq) / (2.0f * a);
    }
    if (fabs(d.z) > 1e-12f) {
        float za = (0.0f - o.z) / d.z, zb = (top - o.z) / d.z;
        if (za > zb) { const float tmp = za; za = zb; zb = tmp; }
        *t0 = fmax(*t0, za);
        *t1 = fmin(*t1, zb);
    } else if (o.z < 0.0f || o.z > top) {
        return 0;
    }
    *t0 = fmax(*t0, 0.0f);
    return *t1 > *t0;
}

void hit_figure(__global const float* fg, __global const float* fprim, float3 o, float3 d, Hit* h) {
    float t0, t1;
    if (!figure_bounds(fg, o, d, &t0, &t1) || t0 >= h->t) return;
    float t = t0;
    const float tEnd = fmin(t1, h->t);
    int mat;
    for (int i = 0; i < 120 && t < tEnd; ++i) {
        const float dist = figure_dist(fg, fprim, o + d * t, &mat);
        if (dist < 0.0004f + 0.0004f * t) {
            const float3 p = o + d * t;
            const float e = 0.0015f;
            const float3 k1 = (float3)(1, -1, -1), k2 = (float3)(-1, -1, 1), k3 = (float3)(-1, 1, -1), k4 = (float3)(1, 1, 1);
            int tmp;
            const float3 n = normalize(k1 * figure_dist(fg, fprim, p + k1 * e, &tmp) + k2 * figure_dist(fg, fprim, p + k2 * e, &tmp) +
                                       k3 * figure_dist(fg, fprim, p + k3 * e, &tmp) + k4 * figure_dist(fg, fprim, p + k4 * e, &tmp));
            float occ = 0.0f, w = 1.0f;
            for (int j = 1; j <= 4; ++j) {
                const float hh = 0.018f * j;
                occ += (hh - figure_dist(fg, fprim, p + n * hh, &tmp)) * w;
                w *= 0.6f;
            }
            h->t = t;
            h->n = n;
            h->alb = v3(fg + 10 + mat * 3);
            h->em = (float3)(0.0f);
            h->layer = LAYER_SUBJECT;
            h->ao = clamp(1.0f - 6.0f * occ, 0.25f, 1.0f);
            h->wrap = mat == MAT_SKIN ? 0.35f : 0.2f;
            h->fig = 1;
            return;
        }
        t += fmax(dist, 0.0008f);
    }
}

float figure_shadow(__global const float* fg, __global const float* fprim, float3 p, float3 L, float dl, float soft) {
    float t0, t1;
    if (!figure_bounds(fg, p, L, &t0, &t1) || t0 >= dl) return 1.0f;
    float res = 1.0f, t = fmax(t0, 0.02f);
    const float tEnd = fmin(t1, dl);
    int mat;
    for (int i = 0; i < 64 && t < tEnd; ++i) {
        const float hd = figure_dist(fg, fprim, p + L * t, &mat);
        res = fmin(res, soft * hd / t);
        if (res < 0.003f) return 0.0f;
        t += clamp(hd, 0.006f, 0.15f);
    }
    return clamp(res, 0.0f, 1.0f);
}

/* ------------------------------------------------------------------ kernel */

__kernel void render_shot(__global const float* P, __global const float* geo, int nGeo, __global const float* fprim,
                          __global const float* figs, int nFigs, __global const float* lights, int nLights, int W, int H,
                          int ss, int rowOffset, __global float* lin, __global float* depth, __global uchar* mask) {
    const int px = get_global_id(0), py = get_global_id(1) + rowOffset;
    if (px >= W || py >= H) return;
    const float3 origin = v3(P + SP_ORIGIN), fwd = v3(P + SP_FWD), right = v3(P + SP_RIGHT), up = v3(P + SP_UP);
    const float halfW = P[SP_HALFW], halfH = P[SP_HALFH];
    const int outdoor = P[SP_OUTDOOR] > 0.5f, flashFires = P[SP_FLASHFIRES] > 0.5f;
    const float ambLux = P[SP_AMBLUX];
    const float3 ambC = v3(P + SP_AMBC);
    float3 acc = (float3)(0.0f);
    float distC = 0.0f;
    int layerC = LAYER_BACKGROUND;
    for (int sy = 0; sy < ss; ++sy)
        for (int sx = 0; sx < ss; ++sx) {
            const float u = (2.0f * (px + (sx + 0.5f) / ss) / W - 1.0f) * halfW;
            const float v = (1.0f - 2.0f * (py + (sy + 0.5f) / ss) / H) * halfH;
            const float3 d = normalize(fwd + right * u + up * v);
            Hit h;
            h.t = 1e30f;
            h.n = (float3)(0.0f, 0.0f, 1.0f);
            h.alb = (float3)(0.5f);
            h.em = (float3)(0.0f);
            h.layer = LAYER_BACKGROUND;
            h.ao = 1.0f;
            h.wrap = 0.0f;
            h.fig = 0;
            if (d.z < -1e-4f) {
                const float t = -origin.z / d.z;
                if (t < h.t) {
                    h.t = t;
                    h.n = (float3)(0.0f, 0.0f, 1.0f);
                    h.alb = v3(P + SP_FLOOR);
                }
            }
            for (int i = 0; i < nGeo; ++i) {
                __global const float* g = geo + i * GP_STRIDE;
                switch ((int)g[0]) {
                    case 0: hit_panel(origin, d, g, &h); break;
                    case 1: hit_sphere(origin, d, g, &h); break;
                    case 2: hit_box(origin, d, g, &h); break;
                    case 3: hit_disk(origin, d, g, &h); break;
                    default: hit_cylinder(origin, d, g, &h); break;
                }
            }
            for (int f = 0; f < nFigs; ++f) hit_figure(figs + f * FG_STRIDE, fprim, origin, d, &h);
            float3 color;
            float dist;
            if (h.t >= 1e29f) {
                if (outdoor) {
                    const float k = clamp(d.z * 2.0f, 0.0f, 1.0f);
                    const float sky = ambLux * (0.9f + 0.6f * k);
                    color = (float3)(ambC.x * (0.75f - 0.2f * k), ambC.y * (0.85f - 0.1f * k), ambC.z * (1.1f + 0.2f * k)) * sky;
                    dist = 60.0f;
                } else {
                    color = ambC * (ambLux * 0.35f);
                    dist = 8.0f;
                }
            } else {
                dist = h.t;
                const float3 p = origin + d * h.t;
                float ao = h.ao;
                if (!h.fig)
                    for (int f = 0; f < nFigs; ++f) {
                        __global const float* fg = figs + f * FG_STRIDE;
                        if (hypot(p.x - fg[0], p.y - fg[1]) < fg[6] + 0.3f && p.z < fg[7] + 0.3f) {
                            int mat;
                            ao = fmin(ao, 0.45f + 0.55f * clamp(figure_dist(fg, fprim, p, &mat) / 0.3f, 0.0f, 1.0f));
                        }
                    }
                const float ambK = ambLux * (0.55f + 0.45f * fmax(0.0f, h.n.z)) * (outdoor ? 1.0f : 0.8f) * ao;
                float3 light = ambC * ambK;
                for (int li = 0; li < nLights; ++li) {
                    __global const float* l = lights + li * LS_STRIDE;
                    const int flash = l[6] > 0.5f;
                    if (flash && !flashFires) continue;
                    float3 L = v3(l) - p;
                    const float dl = fmax(0.3f, length(L));
                    L = L / dl;
                    const float ndl = fmax(0.0f, (dot(h.n, L) + h.wrap) / (1.0f + h.wrap));
                    if (ndl <= 0.0f) continue;
                    const float f = -(L.x * l[3] + L.y * l[4]);
                    const float dir = l[7] > 0.5f ? 1.0f : f > 0.0f ? 0.25f + 0.75f * f : 0.03f;
                    float lux = l[5] * dir * ndl / (dl * dl);
                    const float3 ps = p + h.n * 0.01f;
                    for (int fi = 0; fi < nFigs && lux > 0.0f; ++fi)
                        lux *= figure_shadow(figs + fi * FG_STRIDE, fprim, ps, L, dl, l[11]);
                    if (h.fig) lux *= 0.6f + 0.4f * h.ao;
                    if (flash) lux *= (1.0f / 125.0f) / P[SP_SHUTTER];
                    light += v3(l + 8) * lux;
                }
                color = h.alb * light + h.em;
            }
            acc += color;
            if (sx == ss / 2 && sy == ss / 2) {
                distC = dist;
                layerC = h.layer;
            }
        }
    const int i = py * W + px;
    const float inv = 1.0f / (ss * ss * P[SP_LUXCORRECT]);
    lin[i * 3 + 0] = acc.x * inv;
    lin[i * 3 + 1] = acc.y * inv;
    lin[i * 3 + 2] = acc.z * inv;
    depth[i] = distC;
    mask[i] = layerC == LAYER_SUBJECT ? 1 : 0;
}
