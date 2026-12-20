#include "SceneCanvas.h"

#include "ai/SettingsEngine.h"
#include "core/Equipment.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace ph {

namespace {
constexpr double kPi = 3.14159265358979323846;

Fl_Color colorForCategory(ElementCategory c) {
    switch (c) {
        case ElementCategory::Light: return fl_rgb_color(245, 196, 60);
        case ElementCategory::Screen: return fl_rgb_color(150, 160, 175);
        case ElementCategory::Backdrop: return fl_rgb_color(120, 150, 200);
        case ElementCategory::Subject: return fl_rgb_color(110, 190, 130);
        case ElementCategory::Camera: return fl_rgb_color(70, 80, 100);
    }
    return FL_GRAY;
}

// Colore approssimato di una temperatura colore, per disegnare il fascio di luce.
Fl_Color colorForKelvin(int k) {
    if (k <= 3500) return fl_rgb_color(255, 200, 120);
    if (k <= 4800) return fl_rgb_color(255, 225, 170);
    if (k <= 6000) return fl_rgb_color(255, 245, 210);
    return fl_rgb_color(210, 228, 255);
}
}  // namespace

SceneCanvas::SceneCanvas(int X, int Y, int W, int H, Scene& scene) : Fl_Widget(X, Y, W, H), scene_(scene) {
    box(FL_FLAT_BOX);
    color(fl_rgb_color(250, 250, 248));
}

void SceneCanvas::resetView() {
    scale_ = 70.0;
    originX_ = w() / 2 - static_cast<int>(3.0 * scale_);
    originY_ = h() / 2;
    viewInitialized_ = true;
    redraw();
}

void SceneCanvas::select(int id) {
    if (selectedId_ == id) return;
    selectedId_ = id;
    redraw();
    if (onSelectionChanged) onSelectionChanged(id);
}

void SceneCanvas::changed() {
    redraw();
    if (onSceneChanged) onSceneChanged();
}

void SceneCanvas::addAtCenter(ElementKind kind) {
    double cx = toSceneX(x() + w() / 2), cy = toSceneY(y() + h() / 2);
    // Sfalsa leggermente per non sovrapporre elementi aggiunti in sequenza.
    cx += 0.3 * (scene_.elements().size() % 5);
    SceneElement& e = scene_.add(kind, cx, cy);
    const int id = e.id;
    changed();
    select(id);
}

void SceneCanvas::addFromDrop(const char* text, int px, int py) {
    if (!text) return;
    const size_t n = std::strlen(kDndPrefix);
    if (std::strncmp(text, kDndPrefix, n) != 0) return;
    const ElementKindInfo* info = kindInfoById(text + n);
    if (!info) return;
    // Un solo punto di scatto: se esiste già lo si sposta.
    if (info->kind == ElementKind::ShootPoint) {
        for (auto& e : scene_.elements()) {
            if (e.kind == ElementKind::ShootPoint) {
                e.x = toSceneX(px);
                e.y = toSceneY(py);
                changed();
                select(e.id);
                return;
            }
        }
    }
    SceneElement& e = scene_.add(info->kind, toSceneX(px), toSceneY(py));
    // Orienta automaticamente luci e fotocamera verso il soggetto più vicino.
    if (info->kind != ElementKind::Person && info->kind != ElementKind::Group && info->kind != ElementKind::Product) {
        double best = 1e9;
        for (const auto& o : scene_.elements()) {
            if (o.info().category != ElementCategory::Subject) continue;
            const double d = std::hypot(o.x - e.x, o.y - e.y);
            if (d < best && d > 1e-3) {
                best = d;
                e.angleDeg = std::atan2(o.y - e.y, o.x - e.x) * 180.0 / kPi;
            }
        }
    }
    const int id = e.id;
    changed();
    select(id);
}

int SceneCanvas::hitTest(int px, int py) const {
    const double sx = toSceneX(px), sy = toSceneY(py);
    int hit = 0;
    double bestD = 1e9;
    for (const auto& e : scene_.elements()) {
        const double r = std::max(0.22, std::max(e.info().widthM, e.info().depthM) / 2);
        const double d = std::hypot(sx - e.x, sy - e.y);
        if (d <= r && d < bestD) {
            bestD = d;
            hit = e.id;
        }
    }
    return hit;
}

int SceneCanvas::handle(int event) {
    switch (event) {
        case FL_DND_ENTER:
        case FL_DND_DRAG:
            dropX_ = Fl::event_x();
            dropY_ = Fl::event_y();
            redraw();
            return 1;
        case FL_DND_LEAVE:
            dropX_ = dropY_ = -1;
            redraw();
            return 1;
        case FL_DND_RELEASE:
            dropX_ = Fl::event_x();
            dropY_ = Fl::event_y();
            return 1;
        case FL_PASTE: {
            int px = dropX_ >= 0 ? dropX_ : Fl::event_x();
            int py = dropY_ >= 0 ? dropY_ : Fl::event_y();
            dropX_ = dropY_ = -1;
            addFromDrop(Fl::event_text(), px, py);
            return 1;
        }
        case FL_ENTER:
        case FL_MOVE:
            return 1;
        case FL_FOCUS:
        case FL_UNFOCUS:
            return 1;
        case FL_PUSH: {
            take_focus();
            if (Fl::event_button() == FL_LEFT_MOUSE) {
                const int id = hitTest(Fl::event_x(), Fl::event_y());
                select(id);
                if (id) {
                    const SceneElement* e = scene_.find(id);
                    dragging_ = true;
                    dragDx_ = Fl::event_x() - toPxX(e->x);
                    dragDy_ = Fl::event_y() - toPxY(e->y);
                    return 1;
                }
            }
            // Clic su area vuota (o tasto centrale/destro): sposta la vista.
            panning_ = true;
            panStartX_ = Fl::event_x();
            panStartY_ = Fl::event_y();
            panOrigX_ = originX_;
            panOrigY_ = originY_;
            return 1;
        }
        case FL_DRAG:
            if (dragging_) {
                if (SceneElement* e = scene_.find(selectedId_)) {
                    e->x = toSceneX(Fl::event_x() - dragDx_);
                    e->y = toSceneY(Fl::event_y() - dragDy_);
                    if (Fl::event_state(FL_SHIFT)) {  // aggancio alla griglia di 25 cm
                        e->x = std::round(e->x * 4) / 4;
                        e->y = std::round(e->y * 4) / 4;
                    }
                    changed();
                }
            } else if (panning_) {
                originX_ = panOrigX_ + Fl::event_x() - panStartX_;
                originY_ = panOrigY_ + Fl::event_y() - panStartY_;
                redraw();
            }
            return 1;
        case FL_RELEASE:
            dragging_ = panning_ = false;
            return 1;
        case FL_MOUSEWHEEL: {
            const int dy = Fl::event_dy();
            if (Fl::event_state(FL_CTRL) || !selectedId_) {
                // Zoom attorno al puntatore.
                const double mx = toSceneX(Fl::event_x()), my = toSceneY(Fl::event_y());
                scale_ = std::clamp(scale_ * (dy < 0 ? 1.15 : 1 / 1.15), 15.0, 400.0);
                originX_ = Fl::event_x() - x() - static_cast<int>(mx * scale_);
                originY_ = Fl::event_y() - y() - static_cast<int>(my * scale_);
                redraw();
            } else if (SceneElement* e = scene_.find(selectedId_)) {
                const double step = Fl::event_state(FL_SHIFT) ? 1.0 : 15.0;
                e->angleDeg = std::fmod(e->angleDeg + dy * step + 360.0, 360.0);
                changed();
            }
            return 1;
        }
        case FL_KEYBOARD:
            if ((Fl::event_key() == FL_Delete || Fl::event_key() == FL_BackSpace) && selectedId_) {
                scene_.remove(selectedId_);
                select(0);
                changed();
                return 1;
            }
            if (Fl::event_key() == FL_Escape && selectedId_) {
                select(0);
                return 1;
            }
            return 0;
        default:
            return Fl_Widget::handle(event);
    }
}

void SceneCanvas::drawGrid() {
    const double step = scale_ < 30 ? 1.0 : 0.5;
    const double x0 = std::floor(toSceneX(x()) / step) * step;
    const double y0 = std::floor(toSceneY(y()) / step) * step;
    for (double gx = x0; toPxX(gx) <= x() + w(); gx += step) {
        const bool major = std::fabs(std::fmod(std::fabs(gx), 1.0)) < 1e-6;
        fl_color(major ? fl_rgb_color(215, 218, 224) : fl_rgb_color(236, 238, 241));
        fl_yxline(toPxX(gx), y(), y() + h());
        if (major) {
            fl_color(fl_rgb_color(160, 165, 175));
            fl_font(FL_HELVETICA, 10);
            char buf[16];
            std::snprintf(buf, sizeof buf, "%.0f m", gx);
            fl_draw(buf, toPxX(gx) + 2, y() + h() - 4);
        }
    }
    for (double gy = y0; toPxY(gy) <= y() + h(); gy += step) {
        const bool major = std::fabs(std::fmod(std::fabs(gy), 1.0)) < 1e-6;
        fl_color(major ? fl_rgb_color(215, 218, 224) : fl_rgb_color(236, 238, 241));
        fl_xyline(x(), toPxY(gy), x() + w());
    }
}

void SceneCanvas::drawCone(const SceneElement& e) {
    const auto& db = EquipmentDatabase::instance();
    const Camera& cam = db.cameras()[e.cameraIndex];
    const double fov = SettingsEngine::horizontalFov(e.focalMm, cam.sensorWidthMm) * kPi / 180.0;
    const double a = e.angleDeg * kPi / 180.0;
    const int cx = toPxX(e.x), cy = toPxY(e.y);
    // Cono di inquadratura (8 m).
    const double reach = 8.0 * scale_;
    const int lx = cx + static_cast<int>(std::cos(a - fov / 2) * reach);
    const int ly = cy + static_cast<int>(std::sin(a - fov / 2) * reach);
    const int rx = cx + static_cast<int>(std::cos(a + fov / 2) * reach);
    const int ry = cy + static_cast<int>(std::sin(a + fov / 2) * reach);
    fl_color(fl_color_average(fl_rgb_color(90, 140, 220), color(), 0.12f));
    fl_begin_complex_polygon();
    fl_vertex(cx, cy);
    fl_vertex(lx, ly);
    fl_vertex(rx, ry);
    fl_end_complex_polygon();
    fl_color(fl_rgb_color(90, 140, 220));
    fl_line_style(FL_DASH, 1);
    fl_line(cx, cy, lx, ly);
    fl_line(cx, cy, rx, ry);
    fl_line_style(0);
}

void SceneCanvas::drawBeam(const SceneElement& e) {
    const double a = e.angleDeg * kPi / 180.0;
    const int cx = toPxX(e.x), cy = toPxY(e.y);
    const double spread = e.kind == ElementKind::Flash ? 0.6 : (e.kind == ElementKind::LedPanel ? 0.5 : 0.9);
    const double reach = (1.0 + 2.5 * e.powerPct / 100.0) * scale_;
    fl_color(fl_color_average(colorForKelvin(e.colorTempK), color(), 0.55f));
    fl_begin_complex_polygon();
    fl_vertex(cx, cy);
    for (int i = 0; i <= 12; ++i) {
        const double t = a - spread + 2 * spread * i / 12.0;
        fl_vertex(cx + std::cos(t) * reach, cy + std::sin(t) * reach);
    }
    fl_end_complex_polygon();
}

void SceneCanvas::drawShootPoint(const SceneElement& e, bool sel) {
    const double a = e.angleDeg * kPi / 180.0;
    const int cx = toPxX(e.x), cy = toPxY(e.y);
    // Corpo macchina ruotato.
    auto pt = [&](double fx, double fy, int& px, int& py) {
        px = cx + static_cast<int>((fx * std::cos(a) - fy * std::sin(a)) * scale_);
        py = cy + static_cast<int>((fx * std::sin(a) + fy * std::cos(a)) * scale_);
    };
    int p[8][2];
    pt(-0.12, -0.15, p[0][0], p[0][1]);
    pt(0.08, -0.15, p[1][0], p[1][1]);
    pt(0.08, 0.15, p[2][0], p[2][1]);
    pt(-0.12, 0.15, p[3][0], p[3][1]);
    pt(0.08, -0.07, p[4][0], p[4][1]);
    pt(0.22, -0.07, p[5][0], p[5][1]);
    pt(0.22, 0.07, p[6][0], p[6][1]);
    pt(0.08, 0.07, p[7][0], p[7][1]);
    fl_color(sel ? fl_rgb_color(40, 110, 220) : colorForCategory(ElementCategory::Camera));
    fl_begin_polygon();
    for (int i = 0; i < 4; ++i) fl_vertex(p[i][0], p[i][1]);
    fl_end_polygon();
    fl_color(fl_rgb_color(30, 30, 35));
    fl_begin_polygon();
    for (int i = 4; i < 8; ++i) fl_vertex(p[i][0], p[i][1]);
    fl_end_polygon();
    if (e.tripod) {
        fl_color(fl_rgb_color(120, 120, 120));
        for (int k = 0; k < 3; ++k) {
            const double ta = a + kPi + (k - 1) * 2.1;
            fl_line(cx, cy, cx + static_cast<int>(std::cos(ta) * 0.35 * scale_),
                    cy + static_cast<int>(std::sin(ta) * 0.35 * scale_));
        }
    }
}

void SceneCanvas::drawElement(const SceneElement& e, bool sel) {
    const auto& info = e.info();
    if (e.kind == ElementKind::ShootPoint) {
        drawShootPoint(e, sel);
    } else {
        const double a = e.angleDeg * kPi / 180.0;
        const int cx = toPxX(e.x), cy = toPxY(e.y);
        auto pt = [&](double fx, double fy, int& px, int& py) {
            px = cx + static_cast<int>((fx * std::cos(a) - fy * std::sin(a)) * scale_);
            py = cy + static_cast<int>((fx * std::sin(a) + fy * std::cos(a)) * scale_);
        };
        const double hw = info.widthM / 2, hd = std::max(0.05, info.depthM / 2);
        Fl_Color c = colorForCategory(info.category);
        if (e.kind == ElementKind::GreenScreen) c = fl_rgb_color(60, 190, 80);
        if (e.kind == ElementKind::BlackFlag) c = fl_rgb_color(40, 40, 40);
        if (e.kind == ElementKind::Reflector) c = fl_rgb_color(225, 225, 230);
        if (e.kind == ElementKind::Diffuser) c = fl_rgb_color(245, 245, 250);
        if (e.kind == ElementKind::Monitor) c = fl_rgb_color(70, 120, 190);
        fl_color(c);
        if (info.category == ElementCategory::Subject && e.kind != ElementKind::Product) {
            const int r = std::max(6, static_cast<int>(hd * scale_));
            if (e.kind == ElementKind::Group) {
                for (int k = -2; k <= 2; ++k) {
                    int px, py;
                    pt(0, k * 0.4, px, py);
                    fl_pie(px - r / 2, py - r / 2, r, r, 0, 360);
                }
            } else {
                int px, py;
                fl_pie(cx - r, cy - r, 2 * r, 2 * r, 0, 360);
                fl_color(fl_rgb_color(70, 140, 90));
                pt(hd * 0.9, 0, px, py);  // naso: direzione dello sguardo
                fl_pie(px - 3, py - 3, 6, 6, 0, 360);
            }
        } else if (e.kind == ElementKind::Flash || e.kind == ElementKind::RingLight) {
            const int r = std::max(7, static_cast<int>(hw * scale_));
            fl_pie(cx - r, cy - r, 2 * r, 2 * r, 0, 360);
            fl_color(FL_DARK3);
            fl_arc(cx - r, cy - r, 2 * r, 2 * r, 0, 360);
        } else {
            int p[4][2];
            pt(-hd, -hw, p[0][0], p[0][1]);
            pt(hd, -hw, p[1][0], p[1][1]);
            pt(hd, hw, p[2][0], p[2][1]);
            pt(-hd, hw, p[3][0], p[3][1]);
            fl_begin_polygon();
            for (auto& v : p) fl_vertex(v[0], v[1]);
            fl_end_polygon();
            fl_color(FL_DARK3);
            fl_begin_loop();
            for (auto& v : p) fl_vertex(v[0], v[1]);
            fl_end_loop();
        }
    }
    // Etichetta e selezione.
    const int cx = toPxX(e.x), cy = toPxY(e.y);
    if (sel) {
        const int r = std::max(14, static_cast<int>(std::max(info.widthM, info.depthM) / 2 * scale_) + 6);
        fl_color(fl_rgb_color(40, 110, 220));
        fl_line_style(FL_DASH, 2);
        fl_arc(cx - r, cy - r, 2 * r, 2 * r, 0, 360);
        fl_line_style(0);
    }
    fl_color(fl_rgb_color(40, 45, 55));
    fl_font(FL_HELVETICA, 11);
    const int tw = static_cast<int>(fl_width(e.name.c_str()));
    fl_draw(e.name.c_str(), cx - tw / 2, cy + std::max(16, static_cast<int>(info.widthM / 2 * scale_) + 14));
}

void SceneCanvas::draw() {
    if (!viewInitialized_) resetView();
    fl_push_clip(x(), y(), w(), h());
    fl_color(color());
    fl_rectf(x(), y(), w(), h());
    drawGrid();

    // Prima fondali, poi luci/schermi, poi soggetti e fotocamera in primo piano.
    const ElementCategory order[] = {ElementCategory::Backdrop, ElementCategory::Screen, ElementCategory::Light,
                                     ElementCategory::Subject, ElementCategory::Camera};
    // Primo passaggio: campo inquadrato e fasci di luce, sotto a tutti gli elementi.
    for (const auto& e : scene_.elements()) {
        if (e.kind == ElementKind::ShootPoint) drawCone(e);
        else if (e.info().emitsLight) drawBeam(e);
    }
    for (auto cat : order)
        for (const auto& e : scene_.elements())
            if (e.info().category == cat) drawElement(e, e.id == selectedId_);

    if (scene_.elements().empty()) {
        fl_color(fl_rgb_color(140, 145, 155));
        fl_font(FL_HELVETICA, 15);
        const char* msg = "Trascina qui luci, schermi, soggetti e il punto di scatto dall'elenco a sinistra";
        fl_draw(msg, x(), y() + h() / 2 - 20, w(), 20, FL_ALIGN_CENTER);
        fl_font(FL_HELVETICA, 12);
        fl_draw("Clic per selezionare  \xC2\xB7  trascina per spostare  \xC2\xB7  rotellina per ruotare  \xC2\xB7  Ctrl+rotellina per lo zoom  \xC2\xB7  Canc per eliminare",
                x(), y() + h() / 2 + 6, w(), 20, FL_ALIGN_CENTER);
    }
    if (dropX_ >= 0) {
        fl_color(fl_rgb_color(40, 110, 220));
        fl_line_style(FL_DASH, 2);
        fl_arc(dropX_ - 20, dropY_ - 20, 40, 40, 0, 360);
        fl_line_style(0);
    }
    if (!overlay_.empty()) {
        fl_font(FL_HELVETICA_BOLD, 13);
        int tw = 0, th = 0;
        fl_measure(overlay_.c_str(), tw, th);
        const int bx = x() + 10, by = y() + 10;
        fl_color(fl_rgb_color(30, 40, 60));
        fl_rectf(bx, by, tw + 20, th + 12);
        fl_color(FL_WHITE);
        fl_draw(overlay_.c_str(), bx + 10, by + 6, tw, th, FL_ALIGN_LEFT | FL_ALIGN_TOP);
    }
    fl_pop_clip();
}

}  // namespace ph
