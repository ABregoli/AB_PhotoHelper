// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Icons.h"

#include "ImageCache.h"
#include "Theme.h"

#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>
#include <string>

namespace ph {

namespace {

// Mappa coordinate normalizzate (0..1) nel riquadro quadrato centrato.
struct Box {
    int x, y, s;
    Box(int bx, int by, int bw, int bh) {
        s = std::min(bw, bh);
        x = bx + (bw - s) / 2;
        y = by + (bh - s) / 2;
    }
    int X(double f) const { return x + static_cast<int>(std::lround(f * s)); }
    int Y(double f) const { return y + static_cast<int>(std::lround(f * s)); }
    int L(double f) const { return std::max(1, static_cast<int>(std::lround(f * s))); }
};

void rectF(const Box& b, double x, double y, double w, double h, Fl_Color c) {
    fl_color(c);
    fl_rectf(b.X(x), b.Y(y), b.L(w), b.L(h));
}
void rectO(const Box& b, double x, double y, double w, double h, Fl_Color c) {
    fl_color(c);
    fl_rect(b.X(x), b.Y(y), b.L(w), b.L(h));
}
void circleF(const Box& b, double cx, double cy, double r, Fl_Color c) {
    fl_color(c);
    fl_pie(b.X(cx - r), b.Y(cy - r), b.L(2 * r), b.L(2 * r), 0, 360);
}
void circleO(const Box& b, double cx, double cy, double r, Fl_Color c) {
    fl_color(c);
    fl_arc(b.X(cx - r), b.Y(cy - r), b.L(2 * r), b.L(2 * r), 0, 360);
}
void line(const Box& b, double x1, double y1, double x2, double y2, Fl_Color c, int width = 1) {
    fl_color(c);
    fl_line_style(FL_SOLID | FL_CAP_ROUND, width * images::superSample());
    fl_line(b.X(x1), b.Y(y1), b.X(x2), b.Y(y2));
    fl_line_style(0);
}
void poly(const Box& b, std::initializer_list<double> pts, Fl_Color c) {
    fl_color(c);
    fl_begin_polygon();
    for (auto it = pts.begin(); it != pts.end(); it += 2) fl_vertex(b.X(*it), b.Y(*(it + 1)));
    fl_end_polygon();
}

const Fl_Color kDark = fl_rgb_color(45, 50, 60);
const Fl_Color kMid = fl_rgb_color(110, 118, 130);
const Fl_Color kLight = fl_rgb_color(225, 228, 234);
const Fl_Color kWarm = fl_rgb_color(255, 214, 102);
const Fl_Color kGlow = fl_rgb_color(255, 244, 200);

void stand(const Box& b, double cx, double top) {
    line(b, cx, top, cx, 0.88, kMid, 2);
    line(b, cx, 0.88, cx - 0.16, 0.97, kMid, 2);
    line(b, cx, 0.88, cx + 0.16, 0.97, kMid, 2);
}

}  // namespace

void drawKindIcon(ElementKind kind, int x, int y, int w, int h) {
    const Box b(x, y, w, h);
    fl_push_clip(x, y, w, h);
    switch (kind) {
        case ElementKind::LedPanel:
            stand(b, 0.5, 0.55);
            rectF(b, 0.18, 0.12, 0.64, 0.44, kDark);
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 5; ++c) circleF(b, 0.26 + c * 0.12, 0.22 + r * 0.12, 0.04, kGlow);
            break;
        case ElementKind::Softbox:
            stand(b, 0.5, 0.6);
            poly(b, {0.12, 0.08, 0.88, 0.08, 0.72, 0.6, 0.28, 0.6}, kDark);
            poly(b, {0.18, 0.12, 0.82, 0.12, 0.68, 0.55, 0.32, 0.55}, kGlow);
            break;
        case ElementKind::Umbrella:
            stand(b, 0.5, 0.45);
            fl_color(kLight);
            fl_pie(b.X(0.08), b.Y(0.1), b.L(0.84), b.L(0.7), 0, 180);
            fl_color(kDark);
            fl_arc(b.X(0.08), b.Y(0.1), b.L(0.84), b.L(0.7), 0, 180);
            line(b, 0.08, 0.45, 0.92, 0.45, kDark);
            line(b, 0.5, 0.1, 0.5, 0.6, kDark);
            circleF(b, 0.5, 0.52, 0.06, kWarm);
            break;
        case ElementKind::Flash:
            rectF(b, 0.32, 0.12, 0.36, 0.2, kDark);
            rectF(b, 0.36, 0.15, 0.28, 0.14, kGlow);
            rectF(b, 0.38, 0.32, 0.24, 0.4, kDark);
            rectF(b, 0.42, 0.72, 0.16, 0.1, kMid);
            poly(b, {0.78, 0.2, 0.92, 0.2, 0.84, 0.36, 0.94, 0.36, 0.74, 0.62, 0.8, 0.42, 0.72, 0.42}, kWarm);
            break;
        case ElementKind::RingLight:
            stand(b, 0.5, 0.78);
            circleF(b, 0.5, 0.42, 0.36, kDark);
            circleF(b, 0.5, 0.42, 0.31, kGlow);
            circleF(b, 0.5, 0.42, 0.22, FL_WHITE);
            circleF(b, 0.5, 0.42, 0.05, kDark);
            break;
        case ElementKind::Window:
            rectF(b, 0.12, 0.08, 0.76, 0.84, fl_rgb_color(150, 110, 70));
            rectF(b, 0.18, 0.14, 0.64, 0.72, fl_rgb_color(190, 220, 250));
            line(b, 0.5, 0.14, 0.5, 0.86, fl_rgb_color(150, 110, 70), 2);
            line(b, 0.18, 0.48, 0.82, 0.48, fl_rgb_color(150, 110, 70), 2);
            circleF(b, 0.68, 0.3, 0.07, kWarm);
            break;
        case ElementKind::Monitor:
            rectF(b, 0.08, 0.14, 0.84, 0.54, kDark);
            rectF(b, 0.12, 0.18, 0.76, 0.46, fl_rgb_color(90, 150, 230));
            poly(b, {0.12, 0.64, 0.4, 0.36, 0.6, 0.52, 0.88, 0.3, 0.88, 0.64}, fl_rgb_color(60, 110, 190));
            rectF(b, 0.45, 0.68, 0.1, 0.14, kMid);
            rectF(b, 0.3, 0.82, 0.4, 0.06, kDark);
            break;
        case ElementKind::Diffuser:
            stand(b, 0.5, 0.82);
            rectF(b, 0.14, 0.08, 0.72, 0.74, fl_rgb_color(245, 245, 250));
            rectO(b, 0.14, 0.08, 0.72, 0.74, kMid);
            for (int i = 0; i < 4; ++i) line(b, 0.22 + i * 0.16, 0.14, 0.22 + i * 0.16, 0.76, kLight);
            break;
        case ElementKind::Reflector:
            circleF(b, 0.5, 0.5, 0.42, fl_rgb_color(200, 204, 212));
            circleF(b, 0.5, 0.5, 0.36, fl_rgb_color(235, 237, 242));
            poly(b, {0.3, 0.26, 0.5, 0.2, 0.38, 0.48}, FL_WHITE);
            circleO(b, 0.5, 0.5, 0.42, kMid);
            break;
        case ElementKind::BlackFlag:
            stand(b, 0.5, 0.7);
            line(b, 0.5, 0.7, 0.5, 0.42, kMid, 2);
            rectF(b, 0.16, 0.1, 0.68, 0.36, fl_rgb_color(30, 30, 32));
            break;
        case ElementKind::Backdrop:
            line(b, 0.12, 0.08, 0.12, 0.95, kMid, 2);
            line(b, 0.88, 0.08, 0.88, 0.95, kMid, 2);
            line(b, 0.08, 0.1, 0.92, 0.1, kDark, 3);
            poly(b, {0.16, 0.12, 0.84, 0.12, 0.84, 0.72, 0.95, 0.92, 0.05, 0.92, 0.16, 0.72}, fl_rgb_color(120, 150, 200));
            break;
        case ElementKind::GreenScreen:
            line(b, 0.12, 0.08, 0.12, 0.95, kMid, 2);
            line(b, 0.88, 0.08, 0.88, 0.95, kMid, 2);
            line(b, 0.08, 0.1, 0.92, 0.1, kDark, 3);
            poly(b, {0.16, 0.12, 0.84, 0.12, 0.84, 0.72, 0.95, 0.92, 0.05, 0.92, 0.16, 0.72}, fl_rgb_color(60, 190, 80));
            break;
        case ElementKind::Person:
            circleF(b, 0.5, 0.24, 0.15, fl_rgb_color(110, 190, 130));
            fl_color(fl_rgb_color(110, 190, 130));
            fl_pie(b.X(0.2), b.Y(0.44), b.L(0.6), b.L(0.7), 0, 180);
            break;
        case ElementKind::Group:
            for (int i = 0; i < 3; ++i) {
                const double cx = 0.22 + i * 0.28, s = i == 1 ? 1.0 : 0.85, top = i == 1 ? 0.12 : 0.22;
                const Fl_Color c = i == 1 ? fl_rgb_color(110, 190, 130) : fl_rgb_color(80, 160, 105);
                circleF(b, cx, top + 0.11 * s, 0.11 * s, c);
                fl_color(c);
                fl_pie(b.X(cx - 0.2 * s), b.Y(top + 0.26 * s), b.L(0.4 * s), b.L(0.5 * s), 0, 180);
            }
            break;
        case ElementKind::Product:
            poly(b, {0.5, 0.12, 0.86, 0.3, 0.5, 0.48, 0.14, 0.3}, fl_rgb_color(150, 215, 165));
            poly(b, {0.14, 0.3, 0.5, 0.48, 0.5, 0.9, 0.14, 0.72}, fl_rgb_color(110, 190, 130));
            poly(b, {0.86, 0.3, 0.5, 0.48, 0.5, 0.9, 0.86, 0.72}, fl_rgb_color(80, 160, 105));
            break;
        case ElementKind::FluorescentTube:
            rectF(b, 0.06, 0.3, 0.88, 0.2, kDark);
            rectF(b, 0.1, 0.35, 0.8, 0.1, fl_rgb_color(230, 255, 236));
            rectF(b, 0.06, 0.33, 0.04, 0.14, kMid);
            rectF(b, 0.9, 0.33, 0.04, 0.14, kMid);
            line(b, 0.2, 0.1, 0.2, 0.3, kMid);
            line(b, 0.8, 0.1, 0.8, 0.3, kMid);
            for (int i = 0; i < 5; ++i) line(b, 0.18 + i * 0.16, 0.58, 0.14 + i * 0.18, 0.78, fl_rgb_color(190, 235, 200));
            break;
        case ElementKind::IncandescentBulb:
        case ElementKind::LedBulb: {
            const bool inc = kind == ElementKind::IncandescentBulb;
            line(b, 0.5, 0.0, 0.5, 0.12, kDark, 2);
            circleF(b, 0.5, 0.5, 0.3, inc ? fl_rgb_color(255, 236, 170) : fl_rgb_color(250, 250, 246));
            circleO(b, 0.5, 0.5, 0.3, kMid);
            rectF(b, 0.4, 0.12, 0.2, 0.14, fl_rgb_color(170, 170, 160));
            for (int i = 0; i < 3; ++i) line(b, 0.4, 0.15 + i * 0.04, 0.6, 0.17 + i * 0.04, kMid);
            if (inc) {
                line(b, 0.44, 0.28, 0.44, 0.48, kMid);
                line(b, 0.56, 0.28, 0.56, 0.48, kMid);
                poly(b, {0.42, 0.48, 0.47, 0.54, 0.5, 0.48, 0.53, 0.54, 0.58, 0.48, 0.58, 0.5, 0.53, 0.57, 0.5, 0.51, 0.47, 0.57, 0.42, 0.5},
                     fl_rgb_color(255, 140, 30));
            } else {
                rectF(b, 0.42, 0.44, 0.16, 0.14, kLight);
                for (int i = 0; i < 3; ++i) circleF(b, 0.45 + i * 0.05, 0.51, 0.018, kWarm);
            }
            break;
        }
        case ElementKind::LedStrip:
            poly(b, {0.06, 0.62, 0.7, 0.2, 0.94, 0.36, 0.3, 0.78}, fl_rgb_color(235, 235, 238));
            for (int i = 0; i < 7; ++i) {
                const double t = (i + 0.5) / 7.0;
                circleF(b, 0.18 + t * 0.64, 0.7 - t * 0.42, 0.035, kWarm);
            }
            break;
        case ElementKind::MusicStand:
            line(b, 0.5, 0.5, 0.5, 0.86, kDark, 2);
            line(b, 0.5, 0.86, 0.3, 0.97, kDark, 2);
            line(b, 0.5, 0.86, 0.7, 0.97, kDark, 2);
            line(b, 0.5, 0.86, 0.5, 0.97, kDark, 2);
            poly(b, {0.14, 0.08, 0.86, 0.08, 0.9, 0.52, 0.1, 0.52}, kDark);
            poly(b, {0.2, 0.12, 0.48, 0.12, 0.49, 0.48, 0.17, 0.48}, FL_WHITE);
            poly(b, {0.52, 0.12, 0.8, 0.12, 0.83, 0.48, 0.51, 0.48}, FL_WHITE);
            for (int i = 0; i < 4; ++i) {
                line(b, 0.22, 0.18 + i * 0.07, 0.46, 0.18 + i * 0.07, kMid);
                line(b, 0.54, 0.18 + i * 0.07, 0.79, 0.18 + i * 0.07, kMid);
            }
            circleF(b, 0.3, 0.25, 0.025, kDark);
            circleF(b, 0.62, 0.32, 0.025, kDark);
            break;
        case ElementKind::CustomObject:
            poly(b, {0.5, 0.14, 0.86, 0.3, 0.5, 0.46, 0.14, 0.3}, fl_rgb_color(196, 176, 156));
            poly(b, {0.14, 0.3, 0.5, 0.46, 0.5, 0.88, 0.14, 0.72}, fl_rgb_color(160, 140, 120));
            poly(b, {0.86, 0.3, 0.5, 0.46, 0.5, 0.88, 0.86, 0.72}, fl_rgb_color(128, 110, 94));
            circleF(b, 0.8, 0.8, 0.13, theme::accent());
            line(b, 0.8, 0.72, 0.8, 0.88, FL_WHITE, 2);
            line(b, 0.72, 0.8, 0.88, 0.8, FL_WHITE, 2);
            break;
        case ElementKind::ShootPoint: {
            const auto& db = EquipmentDatabase::instance();
            drawCameraWithLens(db.cameras()[0], db.lenses()[db.lensesForCamera(0).front()], 18, x, y, w, h);
            break;
        }
        case ElementKind::Count: break;
    }
    fl_pop_clip();
}

void drawCameraWithLens(const Camera& cam, const Lens& lens, double focalMm, int x, int y, int w, int h) {
    fl_push_clip(x, y, w, h);
    const bool reflex = cam.mount == Mount::CanonEF || cam.mount == Mount::NikonF;
    const bool retro = cam.mount == Mount::FujiX || cam.model.find("Z fc") != std::string::npos ||
                       cam.brand == "OM System";
    const bool fullFrame = cam.sensorFormat == "Full Frame";

    // Dimensioni in unità del corpo (larghezza 1.0); obiettivo proporzionale a focale e apertura.
    const double bodyW = reflex ? 1.0 : 0.95;
    const double bodyH = reflex ? 0.72 : (fullFrame ? 0.66 : 0.58);
    const double zoomExt = lens.isPrime() ? 0 : (focalMm - lens.focalMin) / std::max(1.0, lens.focalMax - lens.focalMin);
    const double lensLen = 0.18 + 0.38 * std::log10(std::max(10.0, lens.focalMin)) / 2.5 * (1 + 0.4 * zoomExt) +
                           (lens.focalMax > 150 ? 0.3 : 0.0);
    const double lensDia = std::clamp(0.34 + 0.55 / lens.apertureWide, 0.4, 0.72);
    const double topExtra = reflex || retro ? 0.2 : 0.08;
    const double totalW = bodyW + lensLen + 0.06;
    const double totalH = bodyH + topExtra + 0.04;
    const double scale = std::min((w * 0.94) / totalW, (h * 0.94) / totalH);
    const int ox = x + static_cast<int>((w - totalW * scale) / 2);
    const int oy = y + static_cast<int>((h - totalH * scale) / 2 + topExtra * scale);
    auto X = [&](double u) { return ox + static_cast<int>(std::lround(u * scale)); };
    auto Y = [&](double v) { return oy + static_cast<int>(std::lround(v * scale)); };
    auto L = [&](double v) { return std::max(1, static_cast<int>(std::lround(v * scale))); };
    auto mix = [](Fl_Color a, Fl_Color b, double t) { return fl_color_average(b, a, static_cast<float>(t)); };

    const Fl_Color bodyTop = retro ? fl_rgb_color(226, 226, 222) : fl_rgb_color(72, 76, 86);
    const Fl_Color bodyBot = retro ? fl_rgb_color(170, 170, 166) : fl_rgb_color(26, 27, 31);
    const Fl_Color gripC = fl_rgb_color(22, 23, 26);
    const int rr = L(0.06);

    // Ombra a terra.
    fl_color(fl_rgb_color(205, 208, 214));
    fl_pie(X(0.02), Y(bodyH - 0.02), L(totalW - 0.06), L(0.08), 0, 360);

    // Pentaprisma / mirino (dietro al corpo).
    if (reflex) {
        for (int i = 0; i <= L(0.2); ++i) {
            const double t = double(i) / std::max(1, L(0.2));
            fl_color(mix(bodyTop, bodyBot, 0.15 + 0.3 * t));
            const double v = -0.2 + 0.2 * t;
            const double half = 0.13 + 0.09 * t;
            fl_xyline(X(0.58 - half), Y(v), X(0.58 + half));
        }
    } else if (retro) {
        theme::verticalGradient(X(0.42), Y(-0.17), L(0.32), L(0.19), mix(bodyTop, FL_WHITE, 0.3), bodyTop, rr / 2);
        fl_color(fl_rgb_color(40, 40, 44));
        fl_pie(X(0.1), Y(-0.1), L(0.16), L(0.1), 0, 360);  // ghiera tempi
        fl_pie(X(0.8), Y(-0.08), L(0.12), L(0.08), 0, 360);
    } else {
        theme::verticalGradient(X(0.5), Y(-0.08), L(0.3), L(0.1), bodyTop, mix(bodyTop, bodyBot, 0.4), rr / 2);
    }
    // Ghiera dei modi e pulsante di scatto.
    fl_color(fl_rgb_color(55, 57, 63));
    fl_rectf(X(0.08), Y(-0.05), L(0.14), L(0.06));
    fl_color(fl_rgb_color(185, 40, 40));
    fl_pie(X(0.03), Y(-0.04), L(0.08), L(0.04), 0, 360);

    // Corpo con sfumatura e angoli arrotondati.
    theme::verticalGradient(X(0), Y(0), L(bodyW), L(bodyH), bodyTop, bodyBot, rr);
    // Riflesso superiore.
    fl_color(mix(bodyTop, FL_WHITE, retro ? 0.5 : 0.25));
    fl_xyline(X(0.05), Y(0.012), X(bodyW - 0.05));
    // Impugnatura in gomma con texture.
    theme::verticalGradient(X(0), Y(0.06), L(0.25), L(bodyH - 0.1), mix(gripC, FL_WHITE, 0.12), gripC, rr);
    fl_color(mix(gripC, FL_WHITE, 0.08));
    for (double v = 0.12; v < bodyH - 0.08; v += 0.035) fl_xyline(X(0.03), Y(v), X(0.22));
    if (retro) {
        // Rivestimento in pelle.
        theme::verticalGradient(X(0.26), Y(0.2), L(bodyW - 0.27), L(bodyH - 0.3), fl_rgb_color(70, 66, 62),
                                fl_rgb_color(45, 42, 40), rr / 2);
    }
    // Attacchi tracolla.
    fl_color(fl_rgb_color(150, 152, 158));
    fl_rectf(X(bodyW - 0.03), Y(0.08), L(0.03), L(0.05));
    // Marchio.
    fl_color(retro ? fl_rgb_color(40, 40, 44) : fl_rgb_color(225, 226, 230));
    fl_font(FL_HELVETICA_BOLD, std::max(7, L(0.08)));
    fl_draw(cam.brand.c_str(), X(0.3), Y(0.03), L(0.6), L(0.12), FL_ALIGN_CENTER);
    fl_font(FL_HELVETICA, std::max(6, L(0.05)));
    fl_color(retro ? fl_rgb_color(70, 70, 74) : fl_rgb_color(160, 162, 170));
    fl_draw(cam.model.c_str(), X(0.3), Y(bodyH - 0.12), L(0.6), L(0.08), FL_ALIGN_CENTER);

    // Obiettivo: cilindro con ombreggiatura (scuro - chiaro - scuro).
    const double lx = bodyW, cy = bodyH * 0.55;
    const double top = cy - lensDia / 2;
    const Fl_Color barrel = fl_rgb_color(30, 31, 35), barrelLight = fl_rgb_color(92, 95, 104);
    auto cylinder = [&](double u0, double len, double dia, Fl_Color dark, Fl_Color light) {
        const int x0 = X(u0), ww = L(len), y0 = Y(cy - dia / 2), hh = L(dia);
        for (int i = 0; i < hh; ++i) {
            const double t = double(i) / std::max(1, hh - 1);
            const double k = 1.0 - std::fabs(t - 0.35) / 0.65;  // riflesso spostato verso l'alto
            fl_color(mix(dark, light, std::clamp(k, 0.0, 1.0)));
            fl_xyline(x0, y0 + i, x0 + ww - 1);
        }
    };
    // Baionetta metallica.
    cylinder(lx, 0.045, lensDia * 0.92, fl_rgb_color(120, 122, 128), fl_rgb_color(225, 227, 232));
    cylinder(lx + 0.045, lensLen, lensDia, barrel, barrelLight);
    // Ghiere zigrinate.
    for (double r : {0.18, 0.58}) {
        const double u = lx + 0.045 + lensLen * r, len = lensLen * 0.22;
        cylinder(u, len, lensDia * 1.02, fl_rgb_color(18, 18, 21), fl_rgb_color(70, 72, 80));
        fl_color(fl_rgb_color(12, 12, 14));
        for (double k = 0.01; k < len; k += 0.018) fl_yxline(X(u + k), Y(top), Y(top + lensDia));
    }
    // Anello colorato / scritte.
    fl_color(cam.brand == "Canon" ? fl_rgb_color(200, 40, 40) : cam.brand == "Sony" ? fl_rgb_color(230, 120, 40)
                                                                                   : fl_rgb_color(200, 200, 205));
    fl_rectf(X(lx + 0.045 + lensLen * 0.86), Y(top), std::max(1, L(0.012)), L(lensDia));
    if (lens.stabilized) {
        fl_color(fl_rgb_color(215, 216, 220));
        fl_font(FL_HELVETICA_BOLD, std::max(6, L(0.055)));
        fl_draw("IS", X(lx + 0.06), Y(top + 0.02), L(0.1), L(0.07), FL_ALIGN_LEFT);
    }
    // Lente frontale con riflesso.
    const double fx = lx + 0.045 + lensLen;
    cylinder(fx - 0.02, 0.03, lensDia * 0.86, fl_rgb_color(40, 60, 110), fl_rgb_color(120, 170, 235));
    fl_color(fl_rgb_color(230, 240, 255));
    fl_rectf(X(fx - 0.012), Y(cy - lensDia * 0.3), std::max(1, L(0.008)), L(lensDia * 0.18));
    fl_pop_clip();
}

void EquipmentPreview::draw() {
    fl_push_clip(x(), y(), w(), h());
    theme::roundedRect(x(), y(), w(), h(), 10, FL_WHITE);
    theme::roundedFrame(x(), y(), w(), h(), 10, fl_rgb_color(205, 210, 220));
    if (kind_ == ElementKind::ShootPoint) {
        const auto& db = EquipmentDatabase::instance();
        if (cameraIndex_ < static_cast<int>(db.cameras().size()) && lensIndex_ < static_cast<int>(db.lenses().size())) {
            const Camera& cam = db.cameras()[cameraIndex_];
            const Lens& lens = db.lenses()[lensIndex_];
            const bool camPhoto = !cam.photoPath.empty(), lensPhoto = !lens.photoPath.empty();
            const int ih = h() - 30;
            if (lensPhoto) {
                // Foto della fotocamera (o illustrazione) e foto dell'obiettivo affiancate.
                const int half = (w() - 18) / 2;
                if (auto* a = images::cameraImage(cameraIndex_, lensIndex_, focal_, half, ih, FL_WHITE)) a->draw(x() + 6, y() + 6);
                if (auto* b = images::photo(lens.photoPath, half, ih, FL_WHITE)) b->draw(x() + 12 + half, y() + 6);
            } else if (auto* img = images::cameraImage(cameraIndex_, lensIndex_, focal_, w() - 12, ih, FL_WHITE)) {
                img->draw(x() + 6, y() + 6);
            } else {
                drawCameraWithLens(cam, lens, focal_, x() + 6, y() + 6, w() - 12, ih);
            }
            (void)camPhoto;
            fl_color(fl_rgb_color(60, 65, 75));
            fl_font(FL_HELVETICA, 11);
            const std::string caption = cam.displayName() + "  +  " + lens.name;
            fl_draw(caption.c_str(), x() + 4, y() + h() - 22, w() - 8, 18, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
        }
    } else if (auto* img = images::kindIcon(kind_, std::min(w(), h()) - 16, FL_WHITE)) {
        img->draw(x() + (w() - img->w()) / 2, y() + (h() - img->h()) / 2);
    } else {
        drawKindIcon(kind_, x() + 10, y() + 8, w() - 20, h() - 16);
    }
    fl_pop_clip();
}

}  // namespace ph
