#include "ShotRender.h"

#include "Equipment.h"
#include "ai/ComputeBackend.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <thread>

namespace ph {

namespace {
constexpr double kPi = 3.14159265358979323846;

struct V3 {
    double x, y, z;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double len(V3 a) { return std::sqrt(dot(a, a)); }
V3 norm(V3 a) {
    const double l = len(a);
    return l > 0 ? a * (1.0 / l) : a;
}

enum class Layer { Background, Subject, Other };

struct Hit {
    double t = 1e30;
    V3 n{0, 0, 1};
    V3 albedo{0.5, 0.5, 0.5};
    V3 emission{0, 0, 0};
    Layer layer = Layer::Background;
    double ao = 1;      // occlusione ambientale (figure)
    double wrap = 0;    // luce "avvolgente" oltre il terminatore
    bool figure = false;
};

// Piano verticale rettangolare: centro (cx, cy), direzione normale ang, larghezza w, da z0 a z1.
void hitPanel(const V3& o, const V3& d, double cx, double cy, double ang, double w, double z0, double z1, Hit& h,
              V3 albedo, V3 emission, bool twoSided, Layer layer) {
    const V3 n{std::cos(ang), std::sin(ang), 0};
    const double denom = dot(d, n);
    if (std::fabs(denom) < 1e-6) return;
    const double t = dot(V3{cx, cy, 0} - o, n) / denom;
    if (t <= 0.05 || t >= h.t) return;
    const V3 p = o + d * t;
    const V3 tangent{-n.y, n.x, 0};
    const double u = dot(p - V3{cx, cy, 0}, tangent);
    if (std::fabs(u) > w / 2 || p.z < z0 || p.z > z1) return;
    const bool front = denom < 0;
    h.t = t;
    h.n = front ? n : n * -1;
    h.albedo = albedo;
    h.emission = (front || twoSided) ? emission : V3{0, 0, 0};
    h.layer = layer;
}

// Sfera (anche luminosa: lampadine).
void hitSphere(const V3& o, const V3& d, V3 c, double r, Hit& h, V3 albedo, V3 emission, Layer layer) {
    const V3 oc = o - c;
    const double b = dot(oc, d), cc = dot(oc, oc) - r * r;
    const double disc = b * b - cc;
    if (disc < 0) return;
    const double t = -b - std::sqrt(disc);
    if (t <= 0.05 || t >= h.t) return;
    h.t = t;
    h.n = norm(o + d * t - c);
    h.albedo = albedo;
    h.emission = emission;
    h.layer = layer;
}

// Parallelepipedo appoggiato sul pavimento e ruotato di ang: profondità lungo la direzione,
// larghezza di lato, da z0 a z1.
void hitBox(const V3& o, const V3& d, double cx, double cy, double ang, double width, double depth, double z0, double z1,
            Hit& h, V3 albedo, Layer layer) {
    const V3 f{std::cos(ang), std::sin(ang), 0}, sd{-std::sin(ang), std::cos(ang), 0}, up{0, 0, 1};
    const V3 rel = o - V3{cx, cy, 0};
    const double ol[3] = {dot(rel, f), dot(rel, sd), rel.z}, dl[3] = {dot(d, f), dot(d, sd), d.z};
    const double lo[3] = {-depth / 2, -width / 2, z0}, hi[3] = {depth / 2, width / 2, z1};
    double tNear = -1e30, tFar = 1e30;
    int axis = 0;
    double sign = 1;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(dl[i]) < 1e-12) {
            if (ol[i] < lo[i] || ol[i] > hi[i]) return;
            continue;
        }
        double t0 = (lo[i] - ol[i]) / dl[i], t1 = (hi[i] - ol[i]) / dl[i];
        double s0 = -1;
        if (t0 > t1) std::swap(t0, t1), s0 = 1;
        if (t0 > tNear) tNear = t0, axis = i, sign = s0;
        tFar = std::min(tFar, t1);
    }
    if (tNear > tFar || tNear <= 0.05 || tNear >= h.t) return;
    const V3 axes[3] = {f, sd, up};
    h.t = tNear;
    h.n = axes[axis] * sign;
    h.albedo = albedo;
    h.emission = {0, 0, 0};
    h.layer = layer;
}

// Disco orizzontale (coperchio dei cilindri).
void hitDisk(const V3& o, const V3& d, double cx, double cy, double r, double z, Hit& h, V3 albedo, Layer layer) {
    if (std::fabs(d.z) < 1e-9) return;
    const double t = (z - o.z) / d.z;
    if (t <= 0.05 || t >= h.t) return;
    const V3 p = o + d * t;
    if ((p.x - cx) * (p.x - cx) + (p.y - cy) * (p.y - cy) > r * r) return;
    h.t = t;
    h.n = {0, 0, o.z > z ? 1.0 : -1.0};
    h.albedo = albedo;
    h.emission = {0, 0, 0};
    h.layer = layer;
}

// Colore RGB a 8 bit (0xRRGGBB) come riflettanza lineare.
V3 albedoFromRgb(unsigned rgb) {
    auto lin = [](unsigned v) { return std::pow(v / 255.0, 2.2); };
    return {lin(rgb >> 16 & 0xFF), lin(rgb >> 8 & 0xFF), lin(rgb & 0xFF)};
}

// Altezza della sorgente di luce sopra il pavimento.
double lightHeight(ElementKind k) {
    switch (k) {
        case ElementKind::Window: return 1.5;
        case ElementKind::Monitor: return 1.0;
        case ElementKind::FluorescentTube: return 2.4;  // plafoniera a soffitto
        case ElementKind::IncandescentBulb:
        case ElementKind::LedBulb: return 2.0;          // lampadina appesa
        case ElementKind::LedStrip: return 1.2;
        default: return 1.8;
    }
}

// Cilindro verticale.
void hitCylinder(const V3& o, const V3& d, double cx, double cy, double r, double z0, double z1, Hit& h, V3 albedo,
                 Layer layer) {
    const double ox = o.x - cx, oy = o.y - cy;
    const double a = d.x * d.x + d.y * d.y, b = 2 * (ox * d.x + oy * d.y), c = ox * ox + oy * oy - r * r;
    const double disc = b * b - 4 * a * c;
    if (a < 1e-9 || disc < 0) return;
    const double t = (-b - std::sqrt(disc)) / (2 * a);
    if (t <= 0.05 || t >= h.t) return;
    const V3 p = o + d * t;
    if (p.z < z0 || p.z > z1) return;
    h.t = t;
    h.n = norm(V3{p.x - cx, p.y - cy, 0});
    h.albedo = albedo;
    h.emission = {0, 0, 0};
    h.layer = layer;
}

// ------------------------------------------------------------------ figura umana
// Manichino senza volto modellato con funzioni di distanza (SDF): coni arrotondati ed ellissoidi
// uniti con un raccordo morbido, così le giunture (spalle, collo, anche) sono continue come in una
// figura scolpita. La superficie si trova con il ray marching; servono anche per ombre morbide e
// occlusione ambientale.

enum FigMat { MatSkin, MatShirt, MatTrousers, MatShoes, MatHair, MatCount };

struct Prim {
    bool ellipsoid;
    V3 a, b;          // cono: estremi; ellissoide: a = centro
    double ra, rb;    // raggi del cono
    V3 r;             // ellissoide: semiassi (lato, avanti, alto) nel riferimento della figura
    int mat;
    V3 bc;            // sfera di ingombro
    double br;
};

struct Figure {
    double cx, cy;    // posizione sul pavimento
    V3 f, sd;         // direzione dello sguardo e lato
    std::vector<Prim> prims;
    V3 color[MatCount];
    double radius = 0.5, top = 1.85;
};

double sdRoundCone(const V3& p, const V3& a, const V3& b, double r1, double r2) {
    // Cono con estremi arrotondati (I. Quilez).
    const V3 ba = b - a;
    const double l2 = dot(ba, ba), rr = r1 - r2, a2 = l2 - rr * rr, il2 = 1.0 / l2;
    const V3 pa = p - a;
    const double y = dot(pa, ba), z = y - l2;
    const V3 xv = pa * l2 - ba * y;
    const double x2 = dot(xv, xv), y2 = y * y * l2, z2 = z * z * l2;
    const double k = (rr > 0 ? 1 : rr < 0 ? -1 : 0) * rr * rr * x2;
    if ((z > 0 ? 1 : -1) * a2 * z2 > k) return std::sqrt(x2 + z2) * il2 - r2;
    if ((y > 0 ? 1 : -1) * a2 * y2 < k) return std::sqrt(x2 + y2) * il2 - r1;
    return (std::sqrt(x2 * a2 * il2) + y * rr) * il2 - r1;
}

double sdEllipsoid(const V3& q, const V3& r) {
    const double k0 = std::sqrt((q.x / r.x) * (q.x / r.x) + (q.y / r.y) * (q.y / r.y) + (q.z / r.z) * (q.z / r.z));
    const double k1 = std::sqrt((q.x / (r.x * r.x)) * (q.x / (r.x * r.x)) + (q.y / (r.y * r.y)) * (q.y / (r.y * r.y)) +
                                (q.z / (r.z * r.z)) * (q.z / (r.z * r.z)));
    return k1 > 1e-12 ? k0 * (k0 - 1) / k1 : -std::min({r.x, r.y, r.z});
}

double smin(double a, double b, double k) {
    const double h = std::max(k - std::fabs(a - b), 0.0) / k;
    return std::min(a, b) - h * h * k * 0.25;
}

Figure makeFigure(double cx, double cy, double angRad, int variant) {
    Figure fg;
    fg.cx = cx;
    fg.cy = cy;
    fg.f = {std::cos(angRad), std::sin(angRad), 0};
    fg.sd = {-std::sin(angRad), std::cos(angRad), 0};
    // Punto nel riferimento della figura: lato (destra +), avanti, altezza.
    auto P = [&](double side, double fwd, double z) { return V3{cx, cy, z} + fg.sd * side + fg.f * fwd; };
    auto cone = [&](V3 a, V3 b, double ra, double rb, int mat) {
        Prim p{false, a, b, ra, rb, {0, 0, 0}, mat, (a + b) * 0.5, len(b - a) / 2 + std::max(ra, rb)};
        fg.prims.push_back(p);
    };
    auto ell = [&](V3 c, V3 r, int mat) {
        Prim p{true, c, c, 0, 0, r, mat, c, std::max({r.x, r.y, r.z})};
        fg.prims.push_back(p);
    };
    for (int sgn : {-1, 1}) {
        const double sd = sgn;
        // Scarpe, polpaccio, ginocchio e coscia.
        cone(P(sd * 0.1, -0.035, 0.045), P(sd * 0.105, 0.135, 0.035), 0.046, 0.038, MatShoes);
        cone(P(sd * 0.095, 0.0, 0.09), P(sd * 0.092, -0.005, 0.32), 0.042, 0.058, MatTrousers);
        cone(P(sd * 0.092, -0.005, 0.32), P(sd * 0.09, 0.01, 0.5), 0.058, 0.054, MatTrousers);
        cone(P(sd * 0.09, 0.01, 0.5), P(sd * 0.095, 0.0, 0.88), 0.056, 0.085, MatTrousers);
        // Trapezio: dal collo alla spalla, in discesa.
        cone(P(sd * 0.075, -0.012, 1.425), P(sd * 0.165, -0.01, 1.395), 0.045, 0.048, MatShirt);
        // Deltoide, braccio, avambraccio e mano.
        ell(P(sd * 0.185, -0.005, 1.365), {0.06, 0.065, 0.07}, MatShirt);
        cone(P(sd * 0.198, -0.01, 1.37), P(sd * 0.222, -0.03, 1.1), 0.046, 0.037, MatShirt);
        cone(P(sd * 0.222, -0.03, 1.1), P(sd * 0.232, 0.02, 0.86), 0.036, 0.027, MatShirt);
        ell(P(sd * 0.236, 0.028, 0.79), {0.021, 0.04, 0.07}, MatSkin);
    }
    // Bacino, vita e petto (sezione ellittica, più larga che profonda).
    ell(P(0, 0, 0.93), {0.165, 0.105, 0.11}, MatTrousers);
    ell(P(0, 0.0, 1.08), {0.14, 0.095, 0.15}, MatShirt);
    ell(P(0, 0.008, 1.27), {0.172, 0.105, 0.165}, MatShirt);
    // Collo corto e testa senza volto, con mandibola e capelli.
    cone(P(0, -0.005, 1.39), P(0, 0.008, 1.53), 0.054, 0.05, MatSkin);
    ell(P(0, 0.01, 1.615), {0.075, 0.092, 0.112}, MatSkin);
    ell(P(0, 0.025, 1.548), {0.058, 0.068, 0.06}, MatSkin);
    ell(P(0, -0.024, 1.652), {0.083, 0.1, 0.1}, MatHair);

    static const V3 shirts[] = {{0.17, 0.28, 0.46}, {0.48, 0.12, 0.12}, {0.2, 0.36, 0.22}, {0.42, 0.42, 0.44}};
    static const V3 skins[] = {{0.58, 0.4, 0.31}, {0.42, 0.28, 0.2}, {0.62, 0.45, 0.36}, {0.3, 0.2, 0.14}};
    static const V3 hair[] = {{0.06, 0.04, 0.025}, {0.25, 0.16, 0.08}, {0.03, 0.025, 0.02}, {0.35, 0.3, 0.25}};
    const int v = variant & 3;
    fg.color[MatSkin] = skins[v];
    fg.color[MatShirt] = shirts[v];
    fg.color[MatTrousers] = {0.07, 0.08, 0.11};
    fg.color[MatShoes] = {0.04, 0.035, 0.03};
    fg.color[MatHair] = hair[v];
    return fg;
}

// Distanza dalla figura e materiale della parte più vicina.
double figureDist(const Figure& fg, const V3& p, int* mat) {
    constexpr double k = 0.035;  // raggio del raccordo
    double d = 1e9, nearest = 1e9;
    int m = MatShirt;
    for (const auto& pr : fg.prims) {
        const double bound = len(p - pr.bc) - pr.br;
        if (bound > d + k) continue;  // la parte non può influire
        double di;
        if (pr.ellipsoid) {
            const V3 q = p - pr.a;
            di = sdEllipsoid({dot(q, fg.sd), dot(q, fg.f), q.z}, pr.r);
        } else {
            di = sdRoundCone(p, pr.a, pr.b, pr.ra, pr.rb);
        }
        // I capelli coprono la testa: hanno la precedenza a parità di distanza.
        if (di < nearest - (pr.mat == MatHair ? 0.004 : 0)) nearest = di, m = pr.mat;
        d = d >= 1e8 ? di : smin(d, di, k);
    }
    if (mat) *mat = m;
    return d;
}

// Intervallo del raggio dentro il cilindro di ingombro della figura (false se non lo attraversa).
bool figureBounds(const Figure& fg, const V3& o, const V3& d, double& t0, double& t1) {
    const double ox = o.x - fg.cx, oy = o.y - fg.cy, R = fg.radius;
    const double a = d.x * d.x + d.y * d.y, b = 2 * (ox * d.x + oy * d.y), c = ox * ox + oy * oy - R * R;
    if (a < 1e-12) {
        if (c > 0) return false;
        t0 = 0;
        t1 = 1e9;
    } else {
        const double disc = b * b - 4 * a * c;
        if (disc < 0) return false;
        const double sq = std::sqrt(disc);
        t0 = (-b - sq) / (2 * a);
        t1 = (-b + sq) / (2 * a);
    }
    // Limiti in altezza.
    if (std::fabs(d.z) > 1e-12) {
        double za = (0 - o.z) / d.z, zb = (fg.top - o.z) / d.z;
        if (za > zb) std::swap(za, zb);
        t0 = std::max(t0, za);
        t1 = std::min(t1, zb);
    } else if (o.z < 0 || o.z > fg.top) {
        return false;
    }
    t0 = std::max(t0, 0.0);
    return t1 > t0;
}

void hitFigure(const Figure& fg, const V3& o, const V3& d, Hit& h) {
    double t0, t1;
    if (!figureBounds(fg, o, d, t0, t1) || t0 >= h.t) return;
    double t = t0;
    const double tEnd = std::min(t1, h.t);
    for (int i = 0; i < 120 && t < tEnd; ++i) {
        const double dist = figureDist(fg, o + d * t, nullptr);
        if (dist < 0.0004 + 0.0004 * t) {
            const V3 p = o + d * t;
            int mat = MatShirt;
            figureDist(fg, p, &mat);
            // Normale con quattro campioni a tetraedro.
            const double e = 0.0015;
            const V3 k1{1, -1, -1}, k2{-1, -1, 1}, k3{-1, 1, -1}, k4{1, 1, 1};
            const V3 n = norm(k1 * figureDist(fg, p + k1 * e, nullptr) + k2 * figureDist(fg, p + k2 * e, nullptr) +
                              k3 * figureDist(fg, p + k3 * e, nullptr) + k4 * figureDist(fg, p + k4 * e, nullptr));
            // Occlusione ambientale: quanto la figura stessa chiude lo spazio intorno al punto.
            double occ = 0, w = 1;
            for (int j = 1; j <= 4; ++j) {
                const double hh = 0.018 * j;
                occ += (hh - figureDist(fg, p + n * hh, nullptr)) * w;
                w *= 0.6;
            }
            h.t = t;
            h.n = n;
            h.albedo = fg.color[mat];
            h.emission = {0, 0, 0};
            h.layer = Layer::Subject;
            h.ao = std::clamp(1 - 6 * occ, 0.25, 1.0);
            h.wrap = mat == MatSkin ? 0.35 : 0.2;  // pelle e tessuto diffondono la luce oltre il terminatore
            h.figure = true;
            return;
        }
        t += std::max(dist, 0.0008);
    }
}

// Ombra morbida della figura sul segmento dal punto alla luce (1 = illuminato).
double figureShadow(const Figure& fg, const V3& p, const V3& L, double dl, double soft) {
    double t0, t1;
    if (!figureBounds(fg, p, L, t0, t1) || t0 >= dl) return 1;
    double res = 1, t = std::max(t0, 0.02);
    const double tEnd = std::min(t1, dl);
    for (int i = 0; i < 64 && t < tEnd; ++i) {
        const double hd = figureDist(fg, p + L * t, nullptr);
        res = std::min(res, soft * hd / t);
        if (res < 0.003) return 0;
        t += std::clamp(hd, 0.006, 0.15);
    }
    return std::clamp(res, 0.0, 1.0);
}

// ------------------------------------------------------------------ geometria della scena
// Ogni elemento diventa una o più primitive semplici; la stessa lista (convertita in float) è
// tracciata dalla CPU qui sotto e dal kernel OpenCL dell'anteprima (ShotKernel.cl).

enum GeoType { GeoPanel = 0, GeoSphere = 1, GeoBox = 2, GeoDisk = 3, GeoCylinder = 4 };

struct GeoPrim {
    GeoType type;
    Layer layer;
    bool twoSided;
    // Pannello: cx, cy, ang, w, z0, z1. Sfera: cx, cy, cz, r. Box: cx, cy, ang, larghezza, profondità, z0, z1.
    // Disco: cx, cy, r, z. Cilindro: cx, cy, r, z0, z1.
    double p[8];
    V3 albedo, emission;
};

void hitGeo(const V3& o, const V3& d, const GeoPrim& g, Hit& h) {
    const double* p = g.p;
    switch (g.type) {
        case GeoPanel: hitPanel(o, d, p[0], p[1], p[2], p[3], p[4], p[5], h, g.albedo, g.emission, g.twoSided, g.layer); break;
        case GeoSphere: hitSphere(o, d, {p[0], p[1], p[2]}, p[3], h, g.albedo, g.emission, g.layer); break;
        case GeoBox: hitBox(o, d, p[0], p[1], p[2], p[3], p[4], p[5], p[6], h, g.albedo, g.layer); break;
        case GeoDisk: hitDisk(o, d, p[0], p[1], p[2], p[3], h, g.albedo, g.layer); break;
        case GeoCylinder: hitCylinder(o, d, p[0], p[1], p[2], p[3], p[4], h, g.albedo, g.layer); break;
    }
}

std::vector<GeoPrim> buildGeometry(const Scene& scene) {
    std::vector<GeoPrim> out;
    const double ambLux = scene.ambientLuxValue();
    const V3 none{0, 0, 0};
    auto panel = [&](double cx, double cy, double ang, double w, double z0, double z1, V3 alb, V3 em, bool two, Layer l) {
        out.push_back({GeoPanel, l, two, {cx, cy, ang, w, z0, z1, 0, 0}, alb, em});
    };
    auto cylinder = [&](double cx, double cy, double r, double z0, double z1, V3 alb, Layer l) {
        out.push_back({GeoCylinder, l, false, {cx, cy, r, z0, z1, 0, 0, 0}, alb, none});
    };
    auto box = [&](double cx, double cy, double ang, double w, double dp, double z0, double z1, V3 alb, Layer l) {
        out.push_back({GeoBox, l, false, {cx, cy, ang, w, dp, z0, z1, 0}, alb, none});
    };
    for (const auto& e : scene.elements()) {
        const double ang = e.angleDeg * kPi / 180;
        const auto& info = e.info();
        const double pw = std::clamp(e.powerPct, 1.0, 100.0) / 100.0;
        double c[3];
        kelvinToRgb(e.colorTempK, c);
        switch (e.kind) {
            case ElementKind::Backdrop: panel(e.x, e.y, ang, info.widthM, 0, 2.7, {0.5, 0.5, 0.52}, none, true, Layer::Background); break;
            case ElementKind::GreenScreen: panel(e.x, e.y, ang, info.widthM, 0, 2.4, {0.1, 0.55, 0.15}, none, true, Layer::Background); break;
            case ElementKind::Person:
            case ElementKind::Group:
            case ElementKind::ShootPoint: break;  // figure umane: tracciate a parte (vedi Figure)
            case ElementKind::Product:
                cylinder(e.x, e.y, 0.45, 0, 0.75, {0.45, 0.36, 0.28}, Layer::Other);
                cylinder(e.x, e.y, 0.1, 0.75, 1.0, {0.7, 0.15, 0.12}, Layer::Subject);
                break;
            case ElementKind::Diffuser: panel(e.x, e.y, ang, info.widthM, 0.6, 1.9, {0.85, 0.85, 0.85}, none, true, Layer::Other); break;
            case ElementKind::Reflector: panel(e.x, e.y, ang, info.widthM, 0.5, 1.4, {0.9, 0.9, 0.92}, none, true, Layer::Other); break;
            case ElementKind::BlackFlag: panel(e.x, e.y, ang, info.widthM, 0.8, 1.6, {0.03, 0.03, 0.03}, none, true, Layer::Other); break;
            case ElementKind::MusicStand: {
                // Asta, piedi, leggio inclinato verso il musicista e foglio dello spartito.
                const double top = std::clamp(e.objHeightM, 0.6, 1.6);
                const double fx = std::cos(ang), fy = std::sin(ang);
                const V3 metal{0.05, 0.05, 0.055};
                cylinder(e.x, e.y, 0.012, 0.0, top - 0.25, metal, Layer::Other);
                for (int leg = 0; leg < 3; ++leg) {
                    const double la = ang + leg * 2 * kPi / 3;
                    box(e.x + std::cos(la) * 0.14, e.y + std::sin(la) * 0.14, la, 0.02, 0.3, 0.0, 0.02, metal, Layer::Other);
                }
                panel(e.x, e.y, ang, 0.5, top - 0.32, top, metal, none, true, Layer::Other);
                panel(e.x + fx * 0.006, e.y + fy * 0.006, ang, 0.42, top - 0.3, top - 0.03, {0.78, 0.76, 0.7}, none, false, Layer::Other);
                break;
            }
            case ElementKind::CustomObject: {
                const V3 alb = albedoFromRgb(e.objColor);
                const double H = std::max(0.02, e.objHeightM);
                if (e.shape == 1) {
                    const double r = std::max(0.02, std::max(e.objWidthM, e.objDepthM) / 2);
                    cylinder(e.x, e.y, r, 0, H, alb, Layer::Other);
                    out.push_back({GeoDisk, Layer::Other, false, {e.x, e.y, r, H, 0, 0, 0, 0}, alb, none});
                } else {
                    box(e.x, e.y, ang, std::max(0.02, e.objWidthM), std::max(0.02, e.objDepthM), 0, H, alb, Layer::Other);
                }
                break;
            }
            case ElementKind::IncandescentBulb:
            case ElementKind::LedBulb: {
                // Lampadina appesa al filo: molto luminosa rispetto alla sua superficie.
                const double em = e.outputLux1m * pw * 60;
                const double z = lightHeight(e.kind);
                out.push_back({GeoSphere, Layer::Other, false, {e.x, e.y, z, 0.04, 0, 0, 0, 0}, {0.9, 0.9, 0.9},
                               {c[0] * em, c[1] * em, c[2] * em}});
                cylinder(e.x, e.y, 0.004, z + 0.03, 3.2, {0.02, 0.02, 0.02}, Layer::Other);
                break;
            }
            case ElementKind::FluorescentTube:
            case ElementKind::LedStrip: {
                if (e.kind == ElementKind::FluorescentTube) c[1] *= 1.07;
                const double em = e.outputLux1m * pw * 8;
                const double z = lightHeight(e.kind);
                panel(e.x, e.y, ang, info.widthM, z - 0.025, z + 0.025, {0.9, 0.9, 0.9}, {c[0] * em, c[1] * em, c[2] * em}, true,
                      Layer::Other);
                break;
            }
            default:
                if (info.emitsLight) {
                    // Superficie luminosa della luce: emissione in lux equivalenti.
                    const double em = (info.isFlash ? 0.0 : e.outputLux1m * pw * 0.6) + ambLux * 0.2;
                    const double z0 = e.kind == ElementKind::Window ? 0.9 : 1.4;
                    panel(e.x, e.y, ang, std::max(0.3, info.widthM), z0, 2.2, {0.1, 0.1, 0.1}, {c[0] * em, c[1] * em, c[2] * em},
                          false, Layer::Other);
                }
                break;
        }
    }
    return out;
}

struct LightSrc {
    V3 pos;
    double angle;
    double lux1m;  // per le luci flash: equivalente a 1/125 s
    bool flash;
    bool omni;    // lampadina nuda: in tutte le direzioni
    V3 color;
    double soft;  // morbidezza dell'ombra: sorgenti grandi = penombra ampia
};

bool isOutdoor(const std::string& loc) {
    return loc == "campo_sole" || loc == "campo_tramonto" || loc == "bosco" || loc == "spiaggia" || loc == "citta_notte";
}

double srgbEncode(double v) {
    v = std::clamp(v, 0.0, 1.0);
    return v <= 0.0031308 ? 12.92 * v : 1.055 * std::pow(v, 1 / 2.4) - 0.055;
}

// Curva a S della fotocamera (su valori sRGB 0..1).
double sCurve(double v) {
    v = std::clamp(v, 0.0, 1.0);
    return v + 0.18 * v * (1 - v) * (2 * v - 1) * 2.2;
}

// Sfocatura a box con raggio variabile per pixel (tabella delle somme).
void variableBlur(std::vector<float>& img, int w, int h, const std::vector<float>& radius) {
    // Un canale per thread, ognuno con la sua tabella delle somme in double.
    std::vector<float> out(img.size());
    auto channel = [&](int c) {
        std::vector<double> sat(static_cast<size_t>(w + 1) * (h + 1), 0.0);
        auto S = [&](int x, int y) -> double& { return sat[static_cast<size_t>(y) * (w + 1) + x]; };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                S(x + 1, y + 1) = img[(static_cast<size_t>(y) * w + x) * 3 + c] + S(x, y + 1) + S(x + 1, y) - S(x, y);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int r = static_cast<int>(radius[static_cast<size_t>(y) * w + x] + 0.5f);
                const int x0 = std::max(0, x - r), x1 = std::min(w, x + r + 1), y0 = std::max(0, y - r), y1 = std::min(h, y + r + 1);
                const double area = double(x1 - x0) * (y1 - y0);
                out[(static_cast<size_t>(y) * w + x) * 3 + c] = static_cast<float>((S(x1, y1) - S(x0, y1) - S(x1, y0) + S(x0, y0)) / area);
            }
    };
    std::thread t1(channel, 1), t2(channel, 2);
    channel(0);
    t1.join();
    t2.join();
    img.swap(out);
}

// Mosso orizzontale sui pixel indicati dalla maschera.
void motionBlur(std::vector<float>& img, int w, int h, const std::vector<uint8_t>& mask, int radius) {
    if (radius < 1) return;
    std::vector<float> out = img;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!mask[static_cast<size_t>(y) * w + x]) continue;
            double acc[3] = {0, 0, 0};
            int n = 0;
            for (int k = -radius; k <= radius; ++k) {
                const int xx = std::clamp(x + k, 0, w - 1);
                for (int c = 0; c < 3; ++c) acc[c] += img[(static_cast<size_t>(y) * w + xx) * 3 + c];
                ++n;
            }
            for (int c = 0; c < 3; ++c) out[(static_cast<size_t>(y) * w + x) * 3 + c] = static_cast<float>(acc[c] / n);
        }
    img.swap(out);
}
}  // namespace

void kelvinToRgb(double kelvin, double rgb[3]) {
    // Approssimazione del corpo nero (Tanner Helland), convertita in lineare e normalizzata sul verde.
    const double t = std::clamp(kelvin, 1500.0, 15000.0) / 100.0;
    double r, g, b;
    if (t <= 66) {
        r = 255;
        g = 99.4708025861 * std::log(t) - 161.1195681661;
        b = t <= 19 ? 0 : 138.5177312231 * std::log(t - 10) - 305.0447927307;
    } else {
        r = 329.698727446 * std::pow(t - 60, -0.1332047592);
        g = 288.1221695283 * std::pow(t - 60, -0.0755148492);
        b = 255;
    }
    auto lin = [](double v) { return std::pow(std::clamp(v, 1.0, 255.0) / 255.0, 2.2); };
    rgb[0] = lin(r);
    rgb[1] = lin(g);
    rgb[2] = lin(b);
    const double gnorm = rgb[1];
    for (int i = 0; i < 3; ++i) rgb[i] /= gnorm;
}

LinearShot renderLinear(const Scene& scene, const ShotSettings& st, int W, int H, int supersample) {
    LinearShot out;
    const int ss = std::clamp(supersample, 1, 4);
    out.width = W;
    out.height = H;
    const SceneElement* sp = scene.shootPoint();
    if (!sp || W <= 0 || H <= 0) return out;
    const auto& db = EquipmentDatabase::instance();
    const Camera& cam = db.cameras()[sp->cameraIndex];
    const Lens& lens = db.lenses()[sp->lensIndex];
    const double focal = std::clamp(sp->focalMm, lens.focalMin, std::max(lens.focalMin, lens.focalMax));

    // Soggetto principale (per la messa a fuoco e l'altezza della fotocamera).
    const SceneElement* subject = nullptr;
    double best = 1e30;
    for (const auto& e : scene.elements())
        if (e.info().category == ElementCategory::Subject) {
            const double d = std::hypot(e.x - sp->x, e.y - sp->y);
            if (d < best) best = d, subject = &e;
        }
    const bool product = subject && subject->kind == ElementKind::Product;
    const double camZ = product ? 1.1 : 1.5;
    const V3 origin{sp->x, sp->y, camZ};
    const double yaw = sp->angleDeg * kPi / 180;
    V3 target = subject ? V3{subject->x, subject->y, product ? 0.88 : 1.45} : V3{sp->x + std::cos(yaw) * 3, sp->y + std::sin(yaw) * 3, camZ};
    // La fotocamera guarda nella sua direzione; l'inclinazione verticale punta al soggetto.
    const double horiz = std::max(0.3, std::hypot(target.x - origin.x, target.y - origin.y));
    const double pitch = subject ? std::atan2(target.z - origin.z, horiz) : 0;
    const V3 fwd = norm(V3{std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)});
    const V3 right = norm(V3{-std::sin(yaw), std::cos(yaw), 0});
    const V3 up{fwd.y * right.z - fwd.z * right.y, fwd.z * right.x - fwd.x * right.z, fwd.x * right.y - fwd.y * right.x};
    const double halfW = cam.sensorWidthMm / 2 / focal;
    const double halfH = halfW * H / W;
    const double focusDist = subject ? std::max(lens.minFocusM, len(target - origin)) : 3.0;

    // Luci.
    std::vector<LightSrc> lights;
    for (const auto& e : scene.elements()) {
        const auto& info = e.info();
        if (!info.emitsLight) continue;
        const double p = std::clamp(e.powerPct, 1.0, 100.0) / 100.0;
        LightSrc l;
        l.pos = {e.x, e.y, lightHeight(e.kind)};
        l.omni = info.omnidirectional;
        l.angle = e.angleDeg * kPi / 180;
        l.flash = info.isFlash;
        l.lux1m = info.isFlash ? e.guideNumber * e.guideNumber * p * 2.5 * 125.0 : e.outputLux1m * p;
        double c[3];
        kelvinToRgb(info.isFlash ? 5500 : e.colorTempK, c);
        if (e.kind == ElementKind::FluorescentTube) c[1] *= 1.07;  // tipica dominante verde dei neon
        l.color = {c[0], c[1], c[2]};
        l.soft = std::clamp(3.5 / std::max(0.05, info.widthM), 3.0, 40.0);
        lights.push_back(l);
    }
    const double ambLux = scene.ambientLuxValue();
    double ambC[3];
    kelvinToRgb(scene.ambientKelvin(), ambC);
    const bool outdoor = isOutdoor(scene.location);

    // Geometria della scena come elenco di primitive (la stessa usata dal kernel della GPU).
    const std::vector<GeoPrim> geo = buildGeometry(scene);
    V3 floorAlb = outdoor ? (scene.location == "spiaggia" ? V3{0.55, 0.48, 0.36} : V3{0.16, 0.26, 0.1}) : V3{0.3, 0.28, 0.26};
    if (scene.location == "studio") floorAlb = {0.35, 0.35, 0.36};
    if (scene.location == "citta_notte") floorAlb = {0.12, 0.12, 0.13};

    // Esposizione: lux che le impostazioni rendono come grigio medio.
    const double evSet = std::log2(st.aperture * st.aperture / st.shutterS) - std::log2(st.iso / 100.0);
    const double luxCorrect = 2.5 * std::pow(2.0, evSet);
    const bool flashFires = scene.goal != ShootGoal::Video;

    // Figure umane della scena (un gruppo sono quattro persone affiancate).
    std::vector<Figure> figures;
    int variant = 0;
    for (const auto& e : scene.elements()) {
        if (e.kind != ElementKind::Person && e.kind != ElementKind::Group) continue;
        const double ang = e.angleDeg * kPi / 180;
        const int n = e.kind == ElementKind::Group ? 4 : 1;
        for (int k = 0; k < n; ++k) {
            const double off = n == 1 ? 0 : (k - 1.5) * 0.55;
            const double back = n == 1 ? 0 : (k % 2) * 0.12;  // leggermente sfalsati
            figures.push_back(makeFigure(e.x - std::sin(ang) * off - std::cos(ang) * back,
                                         e.y + std::cos(ang) * off - std::sin(ang) * back, ang, variant++));
        }
    }

    std::vector<float> lin(static_cast<size_t>(W) * H * 3);
    std::vector<float> depth(static_cast<size_t>(W) * H);
    std::vector<uint8_t> subjectMask(static_cast<size_t>(W) * H);
    auto renderRows = [&](int yStart, int yStep) {
        for (int py = yStart; py < H; py += yStep) {
            for (int px = 0; px < W; ++px) {
              // Sovracampionamento ss x ss per pixel (bordi senza scalettature).
              V3 acc{0, 0, 0};
              double distC = 0;
              Layer layerC = Layer::Background;
              for (int sy = 0; sy < ss; ++sy)
              for (int sx = 0; sx < ss; ++sx) {
                const double u = (2.0 * (px + (sx + 0.5) / ss) / W - 1) * halfW;
                const double v = (1 - 2.0 * (py + (sy + 0.5) / ss) / H) * halfH;
                const V3 d = norm(fwd + right * u + up * v);
                Hit h;
                // Pavimento.
                if (d.z < -1e-4) {
                    const double t = -origin.z / d.z;
                    if (t < h.t) {
                        h.t = t;
                        h.n = {0, 0, 1};
                        h.albedo = floorAlb;
                    }
                }
                for (const auto& g : geo) hitGeo(origin, d, g, h);
                for (const auto& fg : figures) hitFigure(fg, origin, d, h);
                V3 color;
                double dist;
                if (h.t >= 1e29) {
                    // Cielo o parete di fondo.
                    dist = 60;
                    if (outdoor) {
                        const double k = std::clamp(d.z * 2, 0.0, 1.0);
                        const double sky = ambLux * (0.9 + 0.6 * k);
                        color = V3{ambC[0] * (0.75 - 0.2 * k), ambC[1] * (0.85 - 0.1 * k), ambC[2] * (1.1 + 0.2 * k)} * sky;
                    } else {
                        color = V3{ambC[0], ambC[1], ambC[2]} * (ambLux * 0.35);
                        dist = 8;
                    }
                } else {
                    dist = h.t;
                    const V3 p = origin + d * h.t;
                    // Occlusione di contatto: pavimento e fondali più scuri vicino alle figure.
                    double ao = h.ao;
                    if (!h.figure)
                        for (const auto& fg : figures)
                            if (std::hypot(p.x - fg.cx, p.y - fg.cy) < fg.radius + 0.3 && p.z < fg.top + 0.3)
                                ao = std::min(ao, 0.45 + 0.55 * std::clamp(figureDist(fg, p, nullptr) / 0.3, 0.0, 1.0));
                    // Luce ambiente: più dall'alto che dal basso.
                    const double ambK = ambLux * (0.55 + 0.45 * std::max(0.0, h.n.z)) * (outdoor ? 1.0 : 0.8) * ao;
                    V3 light{ambC[0] * ambK, ambC[1] * ambK, ambC[2] * ambK};
                    for (const auto& l : lights) {
                        if (l.flash && !flashFires) continue;
                        V3 L = l.pos - p;
                        const double dl = std::max(0.3, len(L));
                        L = L * (1.0 / dl);
                        const double ndl = std::max(0.0, (dot(h.n, L) + h.wrap) / (1 + h.wrap));
                        if (ndl <= 0) continue;
                        const V3 ldir{std::cos(l.angle), std::sin(l.angle), 0};
                        const double f = -dot(L, ldir);
                        const double dir = l.omni ? 1.0 : f > 0 ? 0.25 + 0.75 * f : 0.03;
                        double lux = l.lux1m * dir * ndl / (dl * dl);
                        // Ombre portate dalle figure (anche su sé stesse), morbide per le sorgenti grandi.
                        const V3 ps = p + h.n * 0.01;
                        for (const auto& fg : figures) {
                            lux *= figureShadow(fg, ps, L, dl, l.soft);
                            if (lux <= 0) break;
                        }
                        if (h.figure) lux *= 0.6 + 0.4 * h.ao;
                        if (l.flash) lux *= (1.0 / 125) / st.shutterS;  // il flash non dipende dal tempo
                        light = light + l.color * lux;
                    }
                    color = {h.albedo.x * light.x + h.emission.x, h.albedo.y * light.y + h.emission.y,
                             h.albedo.z * light.z + h.emission.z};
                }
                acc = acc + color;
                if (sx == ss / 2 && sy == ss / 2) {
                    distC = dist;
                    layerC = h.layer;
                }
              }
                const size_t i = static_cast<size_t>(py) * W + px;
                // Lineare del sensore: 0.18 = grigio medio correttamente esposto.
                const double inv = 1.0 / (ss * ss * luxCorrect);
                lin[i * 3 + 0] = static_cast<float>(acc.x * inv);
                lin[i * 3 + 1] = static_cast<float>(acc.y * inv);
                lin[i * 3 + 2] = static_cast<float>(acc.z * inv);
                depth[i] = static_cast<float>(distC);
                subjectMask[i] = layerC == Layer::Subject ? 1 : 0;
            }
        }
    };
    // Sulla GPU se è selezionata (o in automatico con una scheda video); altrimenti, o se fallisce, sulla CPU.
    ComputeBackend& backend = ComputeBackend::instance();
    bool onGpu = false;
    if (backend.wantsGpuForShot()) {
        ComputeBackend::ShotJob job;
        auto put = [](std::vector<float>& v, std::initializer_list<double> vals) {
            for (double x : vals) v.push_back(static_cast<float>(x));
        };
        put(job.params, {origin.x, origin.y, origin.z, fwd.x, fwd.y, fwd.z, right.x, right.y, right.z, up.x, up.y, up.z, halfW,
                         halfH, floorAlb.x, floorAlb.y, floorAlb.z, outdoor ? 1.0 : 0.0, ambLux, ambC[0], ambC[1], ambC[2],
                         luxCorrect, flashFires ? 1.0 : 0.0, st.shutterS});
        for (const auto& g : geo) {
            const size_t base = job.geo.size();
            job.geo.resize(base + 20, 0.0f);
            float* o = &job.geo[base];
            o[0] = static_cast<float>(g.type);
            o[1] = static_cast<float>(static_cast<int>(g.layer));
            o[2] = g.twoSided ? 1.0f : 0.0f;
            const double* q = g.p;
            if (g.type == GeoPanel || g.type == GeoBox) {
                // L'angolo diventa direzione (cos, sin): il kernel non calcola trigonometria.
                o[3] = static_cast<float>(q[0]);
                o[4] = static_cast<float>(q[1]);
                o[5] = static_cast<float>(std::cos(q[2]));
                o[6] = static_cast<float>(std::sin(q[2]));
                for (int k = 3; k < 7; ++k) o[4 + k] = static_cast<float>(q[k]);
            } else {
                for (int k = 0; k < 8; ++k) o[3 + k] = static_cast<float>(q[k]);
            }
            o[11] = static_cast<float>(g.albedo.x), o[12] = static_cast<float>(g.albedo.y), o[13] = static_cast<float>(g.albedo.z);
            o[14] = static_cast<float>(g.emission.x), o[15] = static_cast<float>(g.emission.y), o[16] = static_cast<float>(g.emission.z);
        }
        for (const auto& fg : figures) {
            const size_t start = job.figurePrims.size() / 18;
            for (const auto& pr : fg.prims)
                put(job.figurePrims, {pr.ellipsoid ? 1.0 : 0.0, pr.a.x, pr.a.y, pr.a.z, pr.b.x, pr.b.y, pr.b.z, pr.ra, pr.rb, pr.r.x,
                                      pr.r.y, pr.r.z, static_cast<double>(pr.mat), pr.bc.x, pr.bc.y, pr.bc.z, pr.br, 0.0});
            put(job.figures, {fg.cx, fg.cy, fg.f.x, fg.f.y, fg.sd.x, fg.sd.y, fg.radius, fg.top, static_cast<double>(start),
                              static_cast<double>(fg.prims.size())});
            for (int m = 0; m < MatCount; ++m) put(job.figures, {fg.color[m].x, fg.color[m].y, fg.color[m].z});
            put(job.figures, {0.0});
        }
        for (const auto& l : lights)
            put(job.lights, {l.pos.x, l.pos.y, l.pos.z, std::cos(l.angle), std::sin(l.angle), l.lux1m, l.flash ? 1.0 : 0.0,
                             l.omni ? 1.0 : 0.0, l.color.x, l.color.y, l.color.z, l.soft});
        job.geoCount = static_cast<int>(geo.size());
        job.figureCount = static_cast<int>(figures.size());
        job.lightCount = static_cast<int>(lights.size());
        job.width = W;
        job.height = H;
        job.supersample = ss;
        onGpu = backend.renderShot(job, lin, depth, subjectMask);
    }
    if (onGpu) {
        out.backend = backend.lastBackendUsed();
    } else {
        const unsigned threads = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
        std::vector<std::thread> pool;
        for (unsigned t = 0; t < threads; ++t) pool.emplace_back(renderRows, static_cast<int>(t), static_cast<int>(threads));
        for (auto& th : pool) th.join();
        out.backend = "CPU (" + std::to_string(threads) + " thread)";
    }

    // Profondità di campo: diametro del circolo di confusione in pixel.
    const double fMm = focal, s = focusDist * 1000;
    std::vector<float> radius(depth.size());
    double maxR = 0;
    for (size_t i = 0; i < depth.size(); ++i) {
        const double dmm = depth[i] * 1000.0;
        const double cocMm = (fMm * fMm / (st.aperture * (s - fMm))) * std::fabs(dmm - s) / dmm;
        const double r = std::min(W / 30.0, cocMm / cam.sensorWidthMm * W / 2);
        radius[i] = static_cast<float>(r);
        maxR = std::max(maxR, r);
    }
    if (maxR > 0.6) variableBlur(lin, W, H, radius);

    // Mosso del soggetto e della fotocamera (lunghezza in proporzione alla risoluzione).
    const double pxScale = W / 600.0;
    const bool flashUsed = flashFires && std::any_of(lights.begin(), lights.end(), [](const LightSrc& l) { return l.flash; });
    if (subject && subject->motion != Motion::Still && !flashUsed) {
        const double limit = subject->motion == Motion::Slow ? 1.0 / 250 : subject->motion == Motion::Fast ? 1.0 / 500 : 1.0 / 1000;
        if (st.shutterS > limit) {
            const int r = static_cast<int>(std::min(30.0, 2 * st.shutterS / limit) * pxScale);
            motionBlur(lin, W, H, subjectMask, r);
            out.notes.push_back("Soggetto mosso: il tempo è più lungo di " + SettingsEngine::formatShutter(limit) + ".");
        }
    }
    if (!sp->tripod) {
        double stab = cam.ibis ? cam.ibisStops : 0;
        if (lens.stabilized) stab = std::max(stab, lens.isStops);
        const double handheld = (1.0 / (focal * cam.cropFactor())) * std::pow(2.0, std::min(stab, 4.0));
        if (st.shutterS > handheld * 1.5) {
            std::vector<uint8_t> all(subjectMask.size(), 1);
            motionBlur(lin, W, H, all, static_cast<int>(std::min(20.0, st.shutterS / handheld) * pxScale));
            out.notes.push_back("Foto mossa: tempo troppo lungo a mano libera.");
        }
    }

    // Rumore del sensore (dipende dagli ISO rispetto alla soglia pulita della fotocamera).
    // A blocchi di righe, ognuno con il suo generatore: in parallelo ma sempre uguale a sé stesso.
    const double gain = st.iso / static_cast<double>(cam.baseIso);
    const double readNoise = 0.0015 * gain * std::sqrt(1600.0 / std::max(400, cam.usableIso));
    std::vector<float> noise(lin.size());
    const int blockRows = 32, blocks = (H + blockRows - 1) / blockRows;
    auto noiseBlocks = [&](int first, int step) {
        for (int b = first; b < blocks; b += step) {
            std::mt19937 rng(12345u + static_cast<unsigned>(b) * 7919u);
            std::normal_distribution<double> gauss(0.0, 1.0);
            const size_t i0 = static_cast<size_t>(b) * blockRows * W * 3;
            const size_t i1 = std::min(lin.size(), static_cast<size_t>(b + 1) * blockRows * W * 3);
            for (size_t i = i0; i < i1; ++i) {
                const double shot = std::sqrt(std::max(0.0, static_cast<double>(lin[i])) * 0.0004 * gain);
                noise[i] = static_cast<float>(gauss(rng) * (readNoise + shot));
            }
        }
    };
    {
        const int nt = static_cast<int>(std::max(1u, std::min(8u, std::thread::hardware_concurrency())));
        std::vector<std::thread> pool;
        for (int t = 1; t < nt; ++t) pool.emplace_back(noiseBlocks, t, nt);
        noiseBlocks(0, nt);
        for (auto& th : pool) th.join();
    }
    out.lin = std::move(lin);
    out.noise = std::move(noise);
    return out;
}

RenderedShot develop(const LinearShot& ls, const ShotSettings& st) {
    RenderedShot out;
    out.width = ls.width;
    out.height = ls.height;
    out.notes = ls.notes;
    const int W = ls.width, H = ls.height;
    const std::vector<float>& lin = ls.lin;
    const std::vector<float>& noise = ls.noise;
    if (lin.empty() || W <= 0 || H <= 0) return out;

    // Bilanciamento del bianco: si divide per il colore della sorgente scelta.
    auto wbGains = [](int k, double g[3]) {
        double c[3];
        kelvinToRgb(k, c);
        for (int i = 0; i < 3; ++i) g[i] = 1.0 / c[i];
    };
    double wbJ[3], wbR[3];
    wbGains(st.whiteBalanceK, wbJ);
    wbGains(st.rawWhiteBalanceK > 0 ? st.rawWhiteBalanceK : st.whiteBalanceK, wbR);
    const double rawGain = std::pow(2.0, st.rawExposureEv);

    out.raw.resize(lin.size());
    out.jpeg.resize(lin.size());
    size_t clipJ = 0, clipR = 0;
    // JPEG: riduzione rumore (media 3x3) prima della curva.
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const size_t i = (static_cast<size_t>(y) * W + x) * 3;
            double nr[3] = {0, 0, 0};
            int n = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int xx = std::clamp(x + dx, 0, W - 1), yy = std::clamp(y + dy, 0, H - 1);
                    const size_t j = (static_cast<size_t>(yy) * W + xx) * 3;
                    for (int c = 0; c < 3; ++c) nr[c] += noise[j + c];
                    ++n;
                }
            double jl[3], rl[3];
            bool jc = false, rc = false;
            for (int c = 0; c < 3; ++c) {
                // Il sensore satura a 2.0 (circa 1 stop sopra il bianco del JPEG).
                const double sensor = std::min(2.0, std::max(0.0, lin[i + c] + noise[i + c] * 0.4));
                const double sensorNr = std::min(2.0, std::max(0.0, lin[i + c] + nr[c] / n * 0.4));
                jl[c] = sensorNr * wbJ[c];
                rl[c] = sensor * wbR[c] * rawGain;
                if (jl[c] > 1.0) jc = true;
                if (lin[i + c] >= 2.0) rc = true;
            }
            clipJ += jc;
            clipR += rc;
            // JPEG: saturazione +15%, curva a S, gamma sRGB, taglio a 1.
            const double lumJ = 0.2126 * jl[0] + 0.7152 * jl[1] + 0.0722 * jl[2];
            for (int c = 0; c < 3; ++c) {
                const double sat = lumJ + (jl[c] - lumJ) * 1.15;
                out.jpeg[i + c] = static_cast<uint8_t>(std::lround(sCurve(srgbEncode(sat)) * 255));
                // RAW: curva logaritmica piatta che mostra anche le alte luci fino alla saturazione.
                // Sviluppo neutro: gamma sRGB senza curva a S, con una spalla morbida che comprime
                // in 0.7..1 le alte luci fino alla saturazione del sensore (circa +1 stop).
                const double x = std::max(0.0, rl[c]);
                const double shoulder = x < 0.7 ? x : 0.7 + 0.3 * (1 - std::exp(-(x - 0.7) / 0.45));
                out.raw[i + c] = static_cast<uint8_t>(std::lround(std::clamp(srgbEncode(shoulder), 0.0, 1.0) * 255));
            }
        }
    out.clippedJpegPct = 100.0 * clipJ / (static_cast<double>(W) * H);
    out.clippedRawPct = 100.0 * clipR / (static_cast<double>(W) * H);
    if (out.clippedJpegPct > 1 && out.clippedRawPct < out.clippedJpegPct * 0.5)
        out.notes.push_back("Il JPEG ha alte luci bruciate che nel RAW sono ancora recuperabili.");
    if (out.clippedRawPct > 1) out.notes.push_back("Alte luci bruciate anche nel RAW: riduci l'esposizione o la potenza delle luci.");

    // Nitidezza del JPEG (maschera di contrasto leggera).
    std::vector<uint8_t> sharp = out.jpeg;
    for (int y = 1; y < H - 1; ++y)
        for (int x = 1; x < W - 1; ++x)
            for (int c = 0; c < 3; ++c) {
                const size_t i = (static_cast<size_t>(y) * W + x) * 3 + c;
                const int blur = (out.jpeg[i - 3] + out.jpeg[i + 3] + out.jpeg[i - static_cast<size_t>(W) * 3] +
                                  out.jpeg[i + static_cast<size_t>(W) * 3]) / 4;
                sharp[i] = static_cast<uint8_t>(std::clamp(out.jpeg[i] + (out.jpeg[i] - blur) * 6 / 10, 0, 255));
            }
    out.jpeg.swap(sharp);
    return out;
}

RenderedShot renderShot(const Scene& scene, const ShotSettings& st, int W, int H, int supersample) {
    return develop(renderLinear(scene, st, W, H, supersample), st);
}

}  // namespace ph
