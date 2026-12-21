#include "Icons.h"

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
    fl_line_style(FL_SOLID | FL_CAP_ROUND, width);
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

    // Dimensioni in unità arbitrarie: corpo 1.0 di larghezza, obiettivo proporzionale.
    const double bodyW = reflex ? 1.0 : 0.95;
    const double bodyH = reflex ? 0.72 : (fullFrame ? 0.66 : 0.58);
    const double zoomExt = lens.isPrime() ? 0 : (focalMm - lens.focalMin) / std::max(1.0, lens.focalMax - lens.focalMin);
    const double lensLen = 0.18 + 0.38 * std::log10(std::max(10.0, lens.focalMin)) / 2.5 * (1 + 0.4 * zoomExt) +
                           (lens.focalMax > 150 ? 0.3 : 0.0);
    const double lensDia = std::clamp(0.34 + 0.55 / lens.apertureWide, 0.4, 0.72);
    const double totalW = bodyW + lensLen + 0.05;
    const double totalH = bodyH + (reflex || retro ? 0.18 : 0.06);
    const double scale = std::min((w - 8) / totalW, (h - 8) / totalH);
    const int ox = x + static_cast<int>((w - totalW * scale) / 2);
    const int oy = y + static_cast<int>((h - totalH * scale) / 2 + (reflex || retro ? 0.18 : 0.06) * scale);
    auto X = [&](double u) { return ox + static_cast<int>(std::lround(u * scale)); };
    auto Y = [&](double v) { return oy + static_cast<int>(std::lround(v * scale)); };
    auto L = [&](double v) { return std::max(1, static_cast<int>(std::lround(v * scale))); };

    const Fl_Color body = retro ? fl_rgb_color(205, 205, 200) : fl_rgb_color(38, 40, 46);
    const Fl_Color bodyDark = fl_rgb_color(25, 26, 30);
    const Fl_Color leather = retro ? fl_rgb_color(60, 58, 55) : fl_rgb_color(50, 52, 58);

    // Impugnatura e corpo.
    fl_color(body);
    fl_rectf(X(0), Y(0), L(bodyW), L(bodyH));
    fl_color(bodyDark);
    fl_rectf(X(0), Y(0.08), L(0.24), L(bodyH - 0.08));  // impugnatura
    if (retro) {
        fl_color(leather);
        fl_rectf(X(0.24), Y(0.2), L(bodyW - 0.24), L(bodyH - 0.32));
    }
    // Pentaprisma o mirino.
    if (reflex) {
        fl_color(body);
        fl_begin_polygon();
        fl_vertex(X(0.36), Y(0));
        fl_vertex(X(0.46), Y(-0.18));
        fl_vertex(X(0.7), Y(-0.18));
        fl_vertex(X(0.8), Y(0));
        fl_end_polygon();
    } else if (retro) {
        fl_color(body);
        fl_rectf(X(0.4), Y(-0.16), L(0.34), L(0.17));
        fl_color(bodyDark);
        fl_rectf(X(0.08), Y(-0.06), L(0.12), L(0.07));  // ghiera
    } else {
        fl_color(body);
        fl_rectf(X(0.5), Y(-0.06), L(0.3), L(0.07));
    }
    // Pulsante di scatto e marchio.
    fl_color(fl_rgb_color(170, 30, 30));
    fl_rectf(X(0.05), Y(-0.03), L(0.12), L(0.04));
    fl_color(retro ? bodyDark : fl_rgb_color(200, 200, 205));
    fl_font(FL_HELVETICA_BOLD, std::max(7, L(0.075)));
    fl_draw(cam.brand.c_str(), X(0.3), Y(0.04), L(0.6), L(0.1), FL_ALIGN_CENTER);

    // Obiettivo.
    const double lx = bodyW, cy = bodyH * 0.55;
    const double mountDia = lensDia * 0.9;
    fl_color(fl_rgb_color(150, 150, 155));
    fl_rectf(X(lx), Y(cy - mountDia / 2), L(0.04), L(mountDia));
    fl_color(fl_rgb_color(30, 31, 35));
    fl_rectf(X(lx + 0.04), Y(cy - lensDia / 2), L(lensLen), L(lensDia));
    // Ghiere.
    fl_color(fl_rgb_color(70, 72, 78));
    for (double r = 0.22; r < 0.85; r += 0.3) fl_rectf(X(lx + 0.04 + lensLen * r), Y(cy - lensDia / 2), L(lensLen * 0.14), L(lensDia));
    if (lens.stabilized) {
        fl_color(fl_rgb_color(200, 200, 205));
        fl_font(FL_HELVETICA_BOLD, std::max(6, L(0.06)));
        fl_draw("IS", X(lx + 0.06), Y(cy - lensDia / 2 + 0.02), L(0.12), L(0.08), FL_ALIGN_LEFT);
    }
    // Lente frontale.
    fl_color(fl_rgb_color(90, 120, 170));
    fl_rectf(X(lx + 0.04 + lensLen) - 2, Y(cy - lensDia * 0.42), 3, L(lensDia * 0.84));
    fl_pop_clip();
}

void EquipmentPreview::draw() {
    fl_push_clip(x(), y(), w(), h());
    fl_color(FL_WHITE);
    fl_rectf(x(), y(), w(), h());
    fl_color(fl_rgb_color(205, 210, 220));
    fl_rect(x(), y(), w(), h());
    if (kind_ == ElementKind::ShootPoint) {
        const auto& db = EquipmentDatabase::instance();
        const Camera& cam = db.cameras()[cameraIndex_];
        const Lens& lens = db.lenses()[lensIndex_];
        drawCameraWithLens(cam, lens, focal_, x() + 6, y() + 4, w() - 12, h() - 26);
        fl_color(fl_rgb_color(60, 65, 75));
        fl_font(FL_HELVETICA, 11);
        const std::string caption = cam.displayName() + "  +  " + lens.name;
        fl_draw(caption.c_str(), x() + 4, y() + h() - 20, w() - 8, 18, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
    } else {
        drawKindIcon(kind_, x() + 10, y() + 8, w() - 20, h() - 16);
    }
    fl_pop_clip();
}

}  // namespace ph
