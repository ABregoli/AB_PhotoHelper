// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "SceneCanvas.h"

#include "ai/ComputeBackend.h"
#include "ai/SettingsEngine.h"
#include "Theme.h"
#include "core/Equipment.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <vector>

namespace ph {

namespace {
constexpr double kPi = 3.14159265358979323846;

// Colore approssimato di una temperatura colore, per disegnare il fascio di luce.
Fl_Color colorForKelvin(int k) {
    if (k <= 3500) return fl_rgb_color(255, 200, 120);
    if (k <= 4800) return fl_rgb_color(255, 225, 170);
    if (k <= 6000) return fl_rgb_color(255, 245, 210);
    return fl_rgb_color(210, 228, 255);
}
// Apertura (semi-angolo in radianti) e portata in metri del fascio disegnato per una luce.
double beamSpread(const SceneElement& e) {
    if (e.info().omnidirectional) return kPi;  // lampadina nuda: tutto intorno
    switch (e.kind) {
        case ElementKind::Flash: return 0.55;
        case ElementKind::LedPanel: return 0.5;
        case ElementKind::Monitor: return 0.7;
        case ElementKind::Window: return 1.1;
        case ElementKind::FluorescentTube: return 1.4;
        case ElementKind::LedStrip: return 1.2;
        default: return 0.9;
    }
}
double beamReachM(const SceneElement& e) {
    // Le luci commerciali sono molto più deboli di quelle fotografiche.
    return (1.2 + 2.6 * e.powerPct / 100.0) * (e.info().commercial ? 0.55 : 1.0);
}

struct LabelBox {
    int x, y, w, h;
    bool overlaps(const LabelBox& o) const {
        return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h;
    }
    int overlapArea(const LabelBox& o) const {
        const int ox = std::min(x + w, o.x + o.w) - std::max(x, o.x);
        const int oy = std::min(y + h, o.y + o.h) - std::max(y, o.y);
        return ox > 0 && oy > 0 ? ox * oy : 0;
    }
};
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
        const double r = std::max(0.22, std::max(e.widthM(), e.depthM()) / 2);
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
        case FL_MOVE: {
            const int ex = Fl::event_x(), ey = Fl::event_y();
            bool vertical = false;
            if (inTopRuler(ex, ey)) fl_cursor(FL_CURSOR_NS);
            else if (inLeftRuler(ex, ey)) fl_cursor(FL_CURSOR_WE);
            else if (!hitTest(ex, ey) && guideAt(ex, ey, vertical) >= 0) fl_cursor(vertical ? FL_CURSOR_WE : FL_CURSOR_NS);
            else fl_cursor(FL_CURSOR_DEFAULT);
            return 1;
        }
        case FL_LEAVE:
            fl_cursor(FL_CURSOR_DEFAULT);
            return 1;
        case FL_FOCUS:
        case FL_UNFOCUS:
            return 1;
        case FL_PUSH: {
            take_focus();
            const int ex = Fl::event_x(), ey = Fl::event_y();
            if (Fl::event_button() == FL_LEFT_MOUSE && (inTopRuler(ex, ey) || inLeftRuler(ex, ey))) {
                // Nuova guida trascinata fuori dal righello: dal righello in alto una orizzontale.
                dragGuideVertical_ = inLeftRuler(ex, ey);
                auto& list = dragGuideVertical_ ? scene_.guidesX : scene_.guidesY;
                list.push_back(dragGuideVertical_ ? toSceneX(ex) : toSceneY(ey));
                dragGuide_ = static_cast<int>(list.size()) - 1;
                redraw();
                return 1;
            }
            if (Fl::event_button() == FL_RIGHT_MOUSE) {
                // Metro: dal punto premuto al punto rilasciato, agganciato ai centri degli elementi.
                measuring_ = hasMeasure_ = true;
                measX0_ = measX1_ = toSceneX(ex);
                measY0_ = measY1_ = toSceneY(ey);
                if (const SceneElement* e = scene_.find(hitTest(ex, ey))) measX0_ = measX1_ = e->x, measY0_ = measY1_ = e->y;
                redraw();
                return 1;
            }
            if (Fl::event_button() == FL_LEFT_MOUSE) {
                if (hasMeasure_) {
                    hasMeasure_ = false;
                    redraw();
                }
                bool vertical = false;
                const int g = hitTest(ex, ey) ? -1 : guideAt(ex, ey, vertical);
                if (g >= 0) {
                    dragGuide_ = g;
                    dragGuideVertical_ = vertical;
                    return 1;
                }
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
            if (dragGuide_ >= 0) {
                auto& list = dragGuideVertical_ ? scene_.guidesX : scene_.guidesY;
                double v = dragGuideVertical_ ? toSceneX(Fl::event_x()) : toSceneY(Fl::event_y());
                if (Fl::event_state(FL_SHIFT)) v = std::round(v * 4) / 4;
                list[dragGuide_] = v;
                redraw();
                return 1;
            }
            if (measuring_) {
                measX1_ = toSceneX(Fl::event_x());
                measY1_ = toSceneY(Fl::event_y());
                if (const SceneElement* e = scene_.find(hitTest(Fl::event_x(), Fl::event_y()))) measX1_ = e->x, measY1_ = e->y;
                else if (Fl::event_state(FL_SHIFT)) {
                    // Maiuscolo: solo orizzontale o verticale.
                    if (std::fabs(measX1_ - measX0_) > std::fabs(measY1_ - measY0_)) measY1_ = measY0_;
                    else measX1_ = measX0_;
                }
                redraw();
                return 1;
            }
            if (dragging_) {
                if (SceneElement* e = scene_.find(selectedId_)) {
                    e->x = toSceneX(Fl::event_x() - dragDx_);
                    e->y = toSceneY(Fl::event_y() - dragDy_);
                    if (Fl::event_state(FL_SHIFT)) {  // aggancio alla griglia di 25 cm
                        e->x = std::round(e->x * 4) / 4;
                        e->y = std::round(e->y * 4) / 4;
                    }
                    snapToGuides(*e);
                    changed();
                }
            } else if (panning_) {
                originX_ = panOrigX_ + Fl::event_x() - panStartX_;
                originY_ = panOrigY_ + Fl::event_y() - panStartY_;
                redraw();
            }
            return 1;
        case FL_RELEASE:
            if (dragGuide_ >= 0) {
                // Guida riportata sul righello (o fuori dal piano): eliminata.
                const int ex = Fl::event_x(), ey = Fl::event_y();
                const bool outside = ex < x() || ey < y() || ex >= x() + w() || ey >= y() + h();
                if (outside || (dragGuideVertical_ ? ex < x() + kRuler : ey < y() + kRuler)) {
                    auto& list = dragGuideVertical_ ? scene_.guidesX : scene_.guidesY;
                    list.erase(list.begin() + dragGuide_);
                }
                dragGuide_ = -1;
                changed();  // le guide fanno parte della scena salvata
            }
            measuring_ = false;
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
            } else if (Fl::event_state(FL_ALT) && adjustPower(dy < 0 ? 5.0 : -5.0)) {
                // Alt+rotellina: potenza della luce selezionata.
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
            // + e - (anche del tastierino): potenza della luce selezionata.
            if (selectedId_ && !Fl::event_state(FL_CTRL)) {
                const int k = Fl::event_key();
                const char* t = Fl::event_text();
                const bool plus = k == FL_KP + '+' || (t && t[0] == '+');
                const bool minus = k == FL_KP + '-' || (t && t[0] == '-');
                if ((plus || minus) && adjustPower(plus ? 5.0 : -5.0)) return 1;
            }
            if (Fl::event_key() == FL_Escape && hasMeasure_) {
                hasMeasure_ = false;
                redraw();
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

// Sfondo "studio": sfumatura verticale con una zona più luminosa al centro e bordi più scuri.
void SceneCanvas::drawBackground() {
    const Fl_Color top = fl_rgb_color(232, 236, 243), mid = fl_rgb_color(252, 252, 253), bottom = fl_rgb_color(226, 230, 238);
    const int half = h() / 2;
    theme::verticalGradient(x(), y(), w(), half, top, mid);
    theme::verticalGradient(x(), y() + half, w(), h() - half, mid, bottom);
}

void SceneCanvas::drawGrid() {
    const double step = scale_ < 30 ? 1.0 : 0.5;
    const double x0 = std::floor(toSceneX(x()) / step) * step;
    const double y0 = std::floor(toSceneY(y()) / step) * step;
    for (double gx = x0; toPxX(gx) <= x() + w(); gx += step) {
        const bool major = std::fabs(std::fmod(std::fabs(gx), 1.0)) < 1e-6;
        fl_color(major ? fl_rgb_color(208, 214, 224) : fl_rgb_color(230, 233, 239));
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
        fl_color(major ? fl_rgb_color(208, 214, 224) : fl_rgb_color(230, 233, 239));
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

namespace {
// Trasformazione locale -> schermo per un elemento ruotato (coordinate locali in metri).
struct Local {
    int cx, cy;
    double ca, sa, scale;
    void pt(double fx, double fy, int& px, int& py) const {
        px = cx + static_cast<int>(std::lround((fx * ca - fy * sa) * scale));
        py = cy + static_cast<int>(std::lround((fx * sa + fy * ca) * scale));
    }
    void vertex(double fx, double fy) const {
        int px, py;
        pt(fx, fy, px, py);
        fl_vertex(px, py);
    }
    // Rettangolo ruotato pieno, con offset in pixel (per le ombre).
    void rect(double x0, double y0, double x1, double y1, Fl_Color c, int off = 0) const {
        fl_color(c);
        fl_push_matrix();
        fl_translate(off, off);
        fl_begin_polygon();
        vertex(x0, y0);
        vertex(x1, y0);
        vertex(x1, y1);
        vertex(x0, y1);
        fl_end_polygon();
        fl_pop_matrix();
    }
    void outline(double x0, double y0, double x1, double y1, Fl_Color c) const {
        fl_color(c);
        fl_begin_loop();
        vertex(x0, y0);
        vertex(x1, y0);
        vertex(x1, y1);
        vertex(x0, y1);
        fl_end_loop();
    }
    // Ellisse ruotata (semiassi a lungo x, b lungo y).
    void ellipse(double ox, double oy, double a, double b, Fl_Color c, int off = 0) const {
        fl_color(c);
        fl_push_matrix();
        fl_translate(off, off);
        fl_begin_polygon();
        for (int i = 0; i < 28; ++i) {
            const double t = i * 2 * kPi / 28;
            vertex(ox + a * std::cos(t), oy + b * std::sin(t));
        }
        fl_end_polygon();
        fl_pop_matrix();
    }
};

Fl_Color shade(Fl_Color c, double amount) {  // amount > 0 schiarisce, < 0 scurisce
    return amount >= 0 ? fl_color_average(FL_WHITE, c, static_cast<float>(amount))
                       : fl_color_average(FL_BLACK, c, static_cast<float>(-amount));
}
const Fl_Color kShadow = fl_rgb_color(196, 201, 212);
}  // namespace

// Fascio di luce con caduta graduale: settori concentrici dal più esterno (tenue) al più interno.
void SceneCanvas::drawBeam(const SceneElement& e) {
    // Versione vettoriale, usata sopra la mappa della luce (dove i fasci restano solo un'indicazione).
    const double a = e.angleDeg * kPi / 180.0;
    const int cx = toPxX(e.x), cy = toPxY(e.y);
    const double spread = beamSpread(e);
    const double reach = beamReachM(e) * scale_;
    const Fl_Color beam = colorForKelvin(e.colorTempK);
    const Fl_Color bg = fl_rgb_color(248, 249, 251);
    constexpr int kSteps = 7;
    for (int s = kSteps; s >= 1; --s) {
        const double r = reach * s / kSteps;
        const float strength = 0.15f + 0.6f * (1.0f - float(s) / kSteps);
        fl_color(fl_color_average(beam, bg, strength));
        fl_begin_complex_polygon();
        fl_vertex(cx, cy);
        for (int i = 0; i <= 16; ++i) {
            const double t = a - spread + 2 * spread * i / 16.0;
            fl_vertex(cx + std::cos(t) * r, cy + std::sin(t) * r);
        }
        fl_end_complex_polygon();
    }
}

void SceneCanvas::drawLightLayer() {
    const int W = w(), H = h();
    if (W <= 0 || H <= 0) return;
    struct Beam {
        double cx, cy, dx, dy, reach, cosOuter, cosInner;
        bool omni;
        float tint[3];
    };
    struct Cone {
        double cx, cy, dx, dy, reach, cosHalf;
    };
    std::vector<Beam> beams;
    std::vector<Cone> cones;
    std::vector<double> key{double(W), double(H), scale_, double(originX_), double(originY_)};
    const auto& db = EquipmentDatabase::instance();
    for (const auto& e : scene_.elements()) {
        const double a = e.angleDeg * kPi / 180.0;
        if (e.kind == ElementKind::ShootPoint) {
            if (e.cameraIndex < 0 || e.cameraIndex >= static_cast<int>(db.cameras().size())) continue;
            const double fov = SettingsEngine::horizontalFov(e.focalMm, db.cameras()[e.cameraIndex].sensorWidthMm) * kPi / 180.0;
            cones.push_back({(e.x * scale_ + originX_), (e.y * scale_ + originY_), std::cos(a), std::sin(a), 8.0 * scale_,
                             std::cos(fov / 2)});
            key.insert(key.end(), {1.0, e.x, e.y, a, fov});
        } else if (e.info().emitsLight) {
            const double spread = beamSpread(e);
            Beam b;
            b.cx = e.x * scale_ + originX_;
            b.cy = e.y * scale_ + originY_;
            b.dx = std::cos(a);
            b.dy = std::sin(a);
            b.reach = beamReachM(e) * scale_;
            b.omni = spread >= kPi - 1e-6;
            b.cosOuter = std::cos(std::min(spread, kPi));
            b.cosInner = std::cos(std::min(spread, kPi) * 0.7);
            uchar r, g, bl;
            Fl::get_color(colorForKelvin(e.colorTempK), r, g, bl);
            // Tinta rispetto al bianco: i fasci si sommano come luce, non si coprono.
            b.tint[0] = (255.f - r) / 255.f;
            b.tint[1] = (255.f - g) / 255.f;
            b.tint[2] = (255.f - bl) / 255.f;
            beams.push_back(b);
            key.insert(key.end(), {2.0, e.x, e.y, a, e.powerPct, double(e.colorTempK), double(e.kind)});
        }
    }
    if (key != layerKey_ || layer_.size() != static_cast<size_t>(W) * H * 3) {
        layerKey_ = key;
        // Calcolo a metà risoluzione e ingrandimento bilineare: i fasci sono sfumati.
        const int hw = (W + 1) / 2 + 1, hh = (H + 1) / 2 + 1;
        std::vector<float> half(static_cast<size_t>(hw) * hh * 3);
        const float top[3] = {232, 236, 243}, mid[3] = {252, 252, 253}, bot[3] = {226, 230, 238};
        const float blue[3] = {90, 140, 220};
        for (int j = 0; j < hh; ++j) {
            const double py = j * 2.0;
            const float t = static_cast<float>(std::clamp(py / std::max(1, H), 0.0, 1.0));
            float bg[3];
            for (int c = 0; c < 3; ++c)
                bg[c] = t < 0.5f ? top[c] + (mid[c] - top[c]) * (t * 2) : mid[c] + (bot[c] - mid[c]) * ((t - 0.5f) * 2);
            for (int i = 0; i < hw; ++i) {
                const double px = i * 2.0;
                float light = 0, dim[3] = {0, 0, 0};
                for (const auto& b : beams) {
                    const double vx = px - b.cx, vy = py - b.cy;
                    const double r2 = vx * vx + vy * vy;
                    if (r2 >= b.reach * b.reach) continue;
                    const double r = std::sqrt(r2);
                    double ang = 1;
                    if (!b.omni && r > 1e-6) {
                        const double c = (vx * b.dx + vy * b.dy) / r;
                        if (c <= b.cosOuter) continue;
                        ang = c >= b.cosInner ? 1.0 : (c - b.cosOuter) / (b.cosInner - b.cosOuter);
                        ang = ang * ang * (3 - 2 * ang);
                    }
                    const double f = 1 - r / b.reach;
                    const float k = static_cast<float>(ang * (0.12 + 0.63 * f * f));
                    light += k;
                    for (int c = 0; c < 3; ++c) dim[c] += k * b.tint[c];
                }
                float* o = &half[(static_cast<size_t>(j) * hw + i) * 3];
                for (int c = 0; c < 3; ++c) {
                    // Il colore della luce schiarisce lo sfondo verso il bianco e lo tinge.
                    const float l = std::min(light, 1.0f);
                    const float tint = light > 0 ? dim[c] / light : 0.f;
                    const float lit = 255.f * (1.f - std::min(1.f, tint * 1.5f));
                    o[c] = bg[c] + (lit - bg[c]) * l * 0.85f;
                }
                for (const auto& cn : cones) {
                    const double vx = px - cn.cx, vy = py - cn.cy;
                    const double r = std::sqrt(vx * vx + vy * vy);
                    if (r < 1e-6 || r > cn.reach) continue;
                    if ((vx * cn.dx + vy * cn.dy) / r < cn.cosHalf) continue;
                    for (int c = 0; c < 3; ++c) o[c] = o[c] * 0.88f + blue[c] * 0.12f;
                }
            }
        }
        layer_.resize(static_cast<size_t>(W) * H * 3);
        for (int y2 = 0; y2 < H; ++y2) {
            const float fy = y2 * 0.5f;
            const int j0 = std::min(hh - 2, static_cast<int>(fy));
            const float ty = fy - j0;
            for (int x2 = 0; x2 < W; ++x2) {
                const float fx = x2 * 0.5f;
                const int i0 = std::min(hw - 2, static_cast<int>(fx));
                const float tx = fx - i0;
                const float* a00 = &half[(static_cast<size_t>(j0) * hw + i0) * 3];
                const float* a10 = a00 + 3;
                const float* a01 = a00 + static_cast<size_t>(hw) * 3;
                const float* a11 = a01 + 3;
                unsigned char* d = &layer_[(static_cast<size_t>(y2) * W + x2) * 3];
                for (int c = 0; c < 3; ++c) {
                    const float v = (a00[c] * (1 - tx) + a10[c] * tx) * (1 - ty) + (a01[c] * (1 - tx) + a11[c] * tx) * ty;
                    d[c] = static_cast<unsigned char>(std::clamp(v, 0.f, 255.f));
                }
            }
        }
    }
    fl_draw_image(layer_.data(), x(), y(), W, H, 3);
    // Bordi del campo inquadrato.
    for (const auto& e : scene_.elements())
        if (e.kind == ElementKind::ShootPoint) {
            if (e.cameraIndex < 0 || e.cameraIndex >= static_cast<int>(db.cameras().size())) continue;
            const double fov = SettingsEngine::horizontalFov(e.focalMm, db.cameras()[e.cameraIndex].sensorWidthMm) * kPi / 180.0;
            const double a = e.angleDeg * kPi / 180.0, reach = 8.0 * scale_;
            const int cx = toPxX(e.x), cy = toPxY(e.y);
            fl_color(fl_rgb_color(90, 140, 220));
            fl_line_style(FL_DASH, 1);
            fl_line(cx, cy, cx + static_cast<int>(std::cos(a - fov / 2) * reach), cy + static_cast<int>(std::sin(a - fov / 2) * reach));
            fl_line(cx, cy, cx + static_cast<int>(std::cos(a + fov / 2) * reach), cy + static_cast<int>(std::sin(a + fov / 2) * reach));
            fl_line_style(0);
        }
}

void SceneCanvas::drawLabels() {
    // Ingombri degli elementi (come rettangoli) e posizione preferita dell'etichetta: sotto.
    struct Item {
        const SceneElement* e;
        int cx, cy, radius, tw;
        std::string text;
    };
    std::vector<Item> items;
    std::vector<LabelBox> bodies;
    fl_font(FL_HELVETICA_BOLD, 11);
    for (const auto& e : scene_.elements()) {
        Item it;
        it.e = &e;
        it.cx = toPxX(e.x);
        it.cy = toPxY(e.y);
        it.radius = std::max(16, static_cast<int>(std::max(e.widthM(), e.depthM()) / 2 * scale_) + 8);
        it.text = e.name;
        if (e.info().emitsLight) {
            char p[24];
            std::snprintf(p, sizeof p, "  %.0f%%", e.powerPct);
            it.text += p;
        }
        it.tw = static_cast<int>(fl_width(it.text.c_str())) + 14;
        items.push_back(it);
        const int br = std::max(10, it.radius - 6);
        bodies.push_back({it.cx - br, it.cy - br, 2 * br, 2 * br});
    }
    // Prima l'elemento selezionato, poi gli altri nell'ordine della scena.
    std::stable_sort(items.begin(), items.end(), [&](const Item& a, const Item& b) {
        return (a.e->id == selectedId_) > (b.e->id == selectedId_);
    });
    std::vector<LabelBox> placed;
    for (const auto& it : items) {
        const int lh = 18;
        const LabelBox cands[] = {
            {it.cx - it.tw / 2, it.cy + it.radius + 4, it.tw, lh},           // sotto
            {it.cx - it.tw / 2, it.cy - it.radius - 4 - lh, it.tw, lh},      // sopra
            {it.cx + it.radius + 4, it.cy - lh / 2, it.tw, lh},              // a destra
            {it.cx - it.radius - 4 - it.tw, it.cy - lh / 2, it.tw, lh},      // a sinistra
            {it.cx - it.tw / 2, it.cy + it.radius + 4 + lh + 2, it.tw, lh},  // più in basso
            {it.cx - it.tw / 2, it.cy - it.radius - 6 - 2 * lh, it.tw, lh},  // più in alto
            {it.cx + it.radius + 4, it.cy + lh / 2 + 2, it.tw, lh},          // in basso a destra
            {it.cx - it.radius - 4 - it.tw, it.cy + lh / 2 + 2, it.tw, lh},  // in basso a sinistra
        };
        int best = 0, bestCost = -1;
        for (int c = 0; c < static_cast<int>(sizeof cands / sizeof cands[0]); ++c) {
            int cost = 0;
            for (const auto& p : placed) cost += 4 * cands[c].overlapArea(p);
            for (size_t k = 0; k < bodies.size(); ++k)
                if (&scene_.elements()[k] != it.e) cost += cands[c].overlapArea(bodies[k]);
            cost += c * 2;  // a parità, la posizione più vicina a quella abituale
            if (bestCost < 0 || cost < bestCost) best = c, bestCost = cost;
            if (cost == c * 2 && c == 0) break;
        }
        const LabelBox& b = cands[best];
        placed.push_back(b);
        const bool sel = it.e->id == selectedId_;
        theme::roundedRect(b.x, b.y + 1, b.w, b.h, 9, fl_rgb_color(205, 208, 215));
        theme::roundedRect(b.x, b.y, b.w, b.h, 9, sel ? theme::accent() : FL_WHITE);
        theme::roundedFrame(b.x, b.y, b.w, b.h, 9, sel ? theme::accent() : fl_rgb_color(205, 210, 220));
        fl_color(sel ? FL_WHITE : theme::text());
        fl_draw(it.text.c_str(), b.x, b.y, b.w, b.h, FL_ALIGN_CENTER);
    }
}

bool SceneCanvas::adjustPower(double delta) {
    SceneElement* e = scene_.find(selectedId_);
    if (!e || !e->info().emitsLight) return false;
    e->powerPct = std::clamp(std::round((e->powerPct + delta) / 5.0) * 5.0, 1.0, 100.0);
    changed();
    return true;
}

void SceneCanvas::drawShootPoint(const SceneElement& e, bool sel) {
    const auto& db = EquipmentDatabase::instance();
    const Lens& lens = db.lenses()[e.lensIndex];
    const double a = e.angleDeg * kPi / 180.0;
    const Local L{toPxX(e.x), toPxY(e.y), std::cos(a), std::sin(a), scale_};
    // Treppiede.
    if (e.tripod) {
        for (int k = 0; k < 3; ++k) {
            const double ta = kPi + (k - 1) * 2.1;
            int px, py;
            L.pt(std::cos(ta) * 0.38, std::sin(ta) * 0.38, px, py);
            fl_color(fl_rgb_color(110, 115, 125));
            fl_line_style(FL_SOLID | FL_CAP_ROUND, 3);
            fl_line(L.cx, L.cy, px, py);
            fl_line_style(0);
        }
    }
    // Obiettivo: lunghezza e diametro dai dati reali.
    const double len = 0.06 + 0.05 * std::log2(std::max(10.0, e.focalMm) / 10.0) + (lens.focalMax > 150 ? 0.06 : 0);
    const double rad = std::clamp(0.035 + 0.06 / lens.apertureWide, 0.04, 0.08);
    L.rect(-0.12, -0.16, 0.08, 0.16, kShadow, 3);
    L.rect(0.08, -rad, 0.08 + len, rad, kShadow, 3);
    const Fl_Color body = sel ? theme::accent() : fl_rgb_color(48, 52, 62);
    L.rect(-0.12, -0.16, 0.08, 0.16, body);
    L.rect(-0.12, -0.16, -0.04, 0.16, shade(body, -0.25));  // impugnatura
    L.rect(-0.02, -0.07, 0.06, 0.07, shade(body, 0.18));    // mirino
    L.rect(0.08, -rad, 0.08 + len, rad, fl_rgb_color(28, 29, 33));
    L.rect(0.08 + len * 0.35, -rad, 0.08 + len * 0.55, rad, fl_rgb_color(70, 72, 80));  // ghiera
    L.rect(0.08 + len - 0.012, -rad * 0.8, 0.08 + len, rad * 0.8, fl_rgb_color(90, 130, 190));  // lente
    L.outline(-0.12, -0.16, 0.08, 0.16, shade(body, -0.4));
    int bx, by;
    L.pt(-0.07, -0.12, bx, by);  // pulsante di scatto
    fl_color(fl_rgb_color(200, 50, 50));
    fl_pie(bx - 3, by - 3, 6, 6, 0, 360);
}

void SceneCanvas::drawElement(const SceneElement& e, bool sel) {
    if (e.kind == ElementKind::ShootPoint) {
        drawShootPoint(e, sel);
    } else {
        const double a = e.angleDeg * kPi / 180.0;
        const Local L{toPxX(e.x), toPxY(e.y), std::cos(a), std::sin(a), scale_};
        const double hw = e.widthM() / 2, hd = std::max(0.05, e.depthM() / 2);
        const Fl_Color glow = colorForKelvin(e.colorTempK);
        const Fl_Color housing = sel ? theme::accent() : fl_rgb_color(52, 56, 66);
        switch (e.kind) {
            case ElementKind::LedPanel: {
                L.rect(-hd, -hw, hd, hw, kShadow, 3);
                L.rect(-hd, -hw, hd, hw, housing);
                L.rect(hd * 0.2, -hw * 0.9, hd, hw * 0.9, glow);
                for (int i = -3; i <= 3; ++i) {
                    int px, py;
                    L.pt(hd * 0.6, hw * 0.25 * i, px, py);
                    fl_color(FL_WHITE);
                    fl_pie(px - 2, py - 2, 4, 4, 0, 360);
                }
                break;
            }
            case ElementKind::Softbox:
            case ElementKind::Umbrella: {
                fl_color(kShadow);
                fl_push_matrix();
                fl_translate(3, 3);
                fl_begin_polygon();
                L.vertex(-hd, -hw * 0.3);
                L.vertex(hd, -hw);
                L.vertex(hd, hw);
                L.vertex(-hd, hw * 0.3);
                fl_end_polygon();
                fl_pop_matrix();
                fl_color(housing);
                fl_begin_polygon();
                L.vertex(-hd, -hw * 0.3);
                L.vertex(hd, -hw);
                L.vertex(hd, hw);
                L.vertex(-hd, hw * 0.3);
                fl_end_polygon();
                // Tela diffusore frontale luminosa.
                L.rect(hd * 0.75, -hw * 0.95, hd * 1.05, hw * 0.95, e.kind == ElementKind::Umbrella ? FL_WHITE : glow);
                if (e.kind == ElementKind::Umbrella) {
                    fl_color(fl_rgb_color(150, 155, 165));
                    for (int i = -2; i <= 2; ++i) {
                        int x1, y1, x2, y2;
                        L.pt(-hd, 0, x1, y1);
                        L.pt(hd, hw * 0.45 * i, x2, y2);
                        fl_line(x1, y1, x2, y2);
                    }
                }
                break;
            }
            case ElementKind::Flash: {
                L.rect(-0.08, -0.06, 0.08, 0.06, kShadow, 3);
                L.rect(-0.08, -0.05, 0.03, 0.05, housing);
                L.rect(0.03, -0.08, 0.1, 0.08, shade(housing, 0.15));
                L.rect(0.085, -0.07, 0.1, 0.07, fl_rgb_color(255, 250, 225));
                break;
            }
            case ElementKind::RingLight: {
                const int r = std::max(8, static_cast<int>(hw * scale_));
                fl_color(kShadow);
                fl_pie(L.cx - r + 3, L.cy - r + 3, 2 * r, 2 * r, 0, 360);
                fl_color(housing);
                fl_pie(L.cx - r, L.cy - r, 2 * r, 2 * r, 0, 360);
                fl_color(glow);
                fl_pie(L.cx - r * 4 / 5, L.cy - r * 4 / 5, r * 8 / 5, r * 8 / 5, 0, 360);
                fl_color(fl_rgb_color(248, 249, 251));
                fl_pie(L.cx - r / 2, L.cy - r / 2, r, r, 0, 360);
                break;
            }
            case ElementKind::Window: {
                L.rect(-hd, -hw, hd, hw, kShadow, 3);
                L.rect(-hd, -hw, hd, hw, fl_rgb_color(150, 112, 74));
                L.rect(-hd * 0.5, -hw * 0.92, hd, hw * 0.92, fl_rgb_color(185, 218, 250));
                L.rect(-hd * 0.5, -0.02, hd, 0.02, fl_rgb_color(150, 112, 74));
                break;
            }
            case ElementKind::Monitor: {
                L.rect(-hd, -hw, hd, hw, kShadow, 3);
                L.rect(-hd, -hw, hd, hw, fl_rgb_color(30, 32, 38));
                L.rect(0, -hw * 0.94, hd, hw * 0.94, fl_rgb_color(80, 140, 220));
                L.rect(-hd * 2.2, -0.08, -hd, 0.08, fl_rgb_color(90, 95, 105));  // piede
                break;
            }
            case ElementKind::Diffuser:
            case ElementKind::Reflector:
            case ElementKind::BlackFlag: {
                Fl_Color face = e.kind == ElementKind::Diffuser   ? fl_rgb_color(250, 250, 253)
                                : e.kind == ElementKind::Reflector ? fl_rgb_color(214, 218, 226)
                                                                   : fl_rgb_color(28, 28, 30);
                if (sel) face = fl_color_average(theme::accent(), face, 0.4f);
                L.rect(-hd, -hw, hd, hw, kShadow, 3);
                L.rect(-hd, -hw, hd, hw, face);
                if (e.kind == ElementKind::Reflector) L.rect(0, -hw, hd, hw, fl_rgb_color(240, 242, 246));  // lato argento
                L.outline(-hd, -hw, hd, hw, fl_rgb_color(120, 126, 138));
                break;
            }
            case ElementKind::Backdrop:
            case ElementKind::GreenScreen: {
                const Fl_Color c = e.kind == ElementKind::GreenScreen ? fl_rgb_color(60, 185, 85) : fl_rgb_color(118, 146, 196);
                L.rect(-hd, -hw, hd, hw, kShadow, 3);
                // Curva del fondale (sweep) verso il set.
                for (int i = 0; i < 6; ++i) {
                    const double f = i / 6.0;
                    L.rect(-hd - f * 0.5, -hw, -hd - (f - 1.0 / 6) * 0.5, hw, fl_color_average(c, FL_WHITE, 0.9f - 0.5f * f));
                }
                L.rect(-hd, -hw, hd, hw, sel ? theme::accent() : shade(c, -0.15));
                for (double s : {-hw - 0.05, hw + 0.05}) {  // stativi
                    int px, py;
                    L.pt(0, s, px, py);
                    fl_color(fl_rgb_color(80, 84, 92));
                    fl_pie(px - 4, py - 4, 8, 8, 0, 360);
                }
                break;
            }
            case ElementKind::Person:
            case ElementKind::Group: {
                const Fl_Color skin = fl_rgb_color(236, 196, 160), shirt = sel ? theme::accent() : fl_rgb_color(92, 170, 120);
                const int count = e.kind == ElementKind::Group ? 4 : 1;
                for (int k = 0; k < count; ++k) {
                    const double oy = count == 1 ? 0 : (k - 1.5) * 0.5;
                    const double ox = count == 1 ? 0 : (k % 2) * 0.12;
                    L.ellipse(ox, oy, 0.12, 0.24, kShadow, 3);
                    L.ellipse(ox, oy, 0.12, 0.24, shirt);       // spalle
                    L.ellipse(ox + 0.01, oy, 0.1, 0.09, skin);  // testa
                    L.ellipse(ox - 0.02, oy, 0.07, 0.085, fl_rgb_color(90, 62, 40));  // capelli (nuca)
                    int px, py;
                    L.pt(ox + 0.11, oy, px, py);  // naso: direzione dello sguardo
                    fl_color(skin);
                    fl_pie(px - 3, py - 3, 6, 6, 0, 360);
                }
                break;
            }
            case ElementKind::Product: {
                L.rect(-hd, -hw, hd, hw, kShadow, 3);
                L.rect(-hd, -hw, hd, hw, sel ? theme::accent() : fl_rgb_color(92, 170, 120));
                L.rect(-hd, -hw, hd, -hw * 0.4, fl_rgb_color(150, 215, 165));
                L.outline(-hd, -hw, hd, hw, fl_rgb_color(60, 120, 80));
                break;
            }
            case ElementKind::FluorescentTube:
            case ElementKind::LedStrip: {
                // Plafoniera/profilo visto dall'alto: corpo lungo e sottile con la parte luminosa.
                const double t = std::max(hd, 0.035);
                L.rect(-t, -hw, t, hw, kShadow, 3);
                L.rect(-t, -hw, t, hw, housing);
                L.rect(-t * 0.55, -hw * 0.97, t * 0.55, hw * 0.97, e.kind == ElementKind::FluorescentTube
                                                                         ? fl_color_average(glow, fl_rgb_color(220, 255, 225), 0.6f)
                                                                         : glow);
                if (e.kind == ElementKind::LedStrip) {
                    for (double yy = -hw * 0.9; yy <= hw * 0.9; yy += 0.06) {
                        int px, py;
                        L.pt(0, yy, px, py);
                        fl_color(FL_WHITE);
                        fl_pie(px - 1, py - 1, 3, 3, 0, 360);
                    }
                }
                break;
            }
            case ElementKind::IncandescentBulb:
            case ElementKind::LedBulb: {
                // Lampadina nuda: alone che irradia in tutte le direzioni.
                const int r = std::max(7, static_cast<int>(0.07 * scale_));
                for (int i = 4; i >= 1; --i) {
                    fl_color(fl_color_average(glow, fl_rgb_color(250, 250, 252), 0.12f * (5 - i)));
                    const int rr = r + i * r / 2;
                    fl_pie(L.cx - rr, L.cy - rr, 2 * rr, 2 * rr, 0, 360);
                }
                fl_color(sel ? theme::accent() : fl_rgb_color(120, 110, 90));
                fl_pie(L.cx - r - 2, L.cy - r - 2, 2 * r + 4, 2 * r + 4, 0, 360);
                fl_color(e.kind == ElementKind::IncandescentBulb ? fl_rgb_color(255, 214, 140) : fl_rgb_color(250, 246, 235));
                fl_pie(L.cx - r, L.cy - r, 2 * r, 2 * r, 0, 360);
                if (e.kind == ElementKind::IncandescentBulb) {  // filamento
                    fl_color(fl_rgb_color(255, 150, 40));
                    fl_line(L.cx - r / 2, L.cy, L.cx + r / 2, L.cy);
                } else {
                    fl_color(fl_rgb_color(200, 200, 205));
                    fl_pie(L.cx - r / 3, L.cy - r / 3, 2 * (r / 3), 2 * (r / 3), 0, 360);
                }
                break;
            }
            case ElementKind::MusicStand: {
                // Tre piedi, asta e leggio inclinato rivolto verso chi suona (lato -x).
                fl_color(fl_rgb_color(70, 72, 80));
                for (int k = 0; k < 3; ++k) {
                    const double la = k * 2.0944 + 0.5236;
                    int x1, y1, x2, y2;
                    L.pt(0, 0, x1, y1);
                    L.pt(0.22 * std::cos(la), 0.22 * std::sin(la), x2, y2);
                    fl_line_style(FL_SOLID | FL_CAP_ROUND, 2);
                    fl_line(x1, y1, x2, y2);
                    fl_line_style(0);
                }
                L.rect(-hd * 0.35, -hw, hd * 0.35, hw, kShadow, 3);
                L.rect(-hd * 0.35, -hw, hd * 0.35, hw, sel ? theme::accent() : fl_rgb_color(38, 40, 46));
                L.rect(-hd * 0.3, -hw * 0.8, hd * 0.05, -0.02, fl_rgb_color(248, 246, 238));  // spartito
                L.rect(-hd * 0.3, 0.02, hd * 0.05, hw * 0.8, fl_rgb_color(248, 246, 238));
                for (int i = 1; i <= 3; ++i) {  // righe del pentagramma
                    const double fx = -hd * 0.3 + i * hd * 0.08;
                    int x1, y1, x2, y2;
                    L.pt(fx, -hw * 0.75, x1, y1);
                    L.pt(fx, hw * 0.75, x2, y2);
                    fl_color(fl_rgb_color(160, 160, 165));
                    fl_line(x1, y1, x2, y2);
                }
                break;
            }
            case ElementKind::CustomObject: {
                const Fl_Color c = fl_rgb_color(static_cast<uchar>((e.objColor >> 16) & 255),
                                                static_cast<uchar>((e.objColor >> 8) & 255),
                                                static_cast<uchar>(e.objColor & 255));
                if (e.shape == 1) {
                    L.ellipse(0, 0, hd, hw, kShadow, 3);
                    L.ellipse(0, 0, hd, hw, sel ? fl_color_average(theme::accent(), c, 0.4f) : c);
                    L.ellipse(-hd * 0.2, -hw * 0.2, hd * 0.45, hw * 0.45, shade(c, 0.18));
                } else {
                    L.rect(-hd, -hw, hd, hw, kShadow, 3);
                    L.rect(-hd, -hw, hd, hw, sel ? fl_color_average(theme::accent(), c, 0.4f) : c);
                    L.rect(-hd, -hw, hd, -hw * 0.55, shade(c, 0.18));
                    L.outline(-hd, -hw, hd, hw, shade(c, -0.35));
                }
                break;
            }
            default: break;
        }
    }
    // Selezione ed etichetta a "pillola".
    const int cx = toPxX(e.x), cy = toPxY(e.y);
    const int radius = std::max(16, static_cast<int>(std::max(e.widthM(), e.depthM()) / 2 * scale_) + 8);
    if (sel) {
        fl_color(theme::accent());
        fl_line_style(FL_DASH, 2);
        fl_arc(cx - radius, cy - radius, 2 * radius, 2 * radius, 0, 360);
        fl_line_style(0);
    }
    // L'etichetta si disegna dopo tutti gli elementi (drawLabels).
}

// Mappa della luce sul piano (calcolata da ComputeBackend su GPU o CPU), sovrapposta allo sfondo.
void SceneCanvas::drawLightMap() {
    std::vector<double> lights;
    for (const auto& e : scene_.elements()) {
        const auto& info = e.info();
        if (!info.emitsLight) continue;
        const double p = std::clamp(e.powerPct, 1.0, 100.0) / 100.0;
        // Flash: illuminamento equivalente a 1/125 s.
        const double lux1m = info.isFlash ? e.guideNumber * e.guideNumber * p * 2.5 * 125.0 : e.outputLux1m * p;
        lights.insert(lights.end(), {e.x, e.y, e.angleDeg * kPi / 180.0, lux1m, info.omnidirectional ? 1.0 : 0.0});
    }
    const int step = 2;  // risoluzione: 1 campione ogni 2 pixel
    const int mw = (w() + step - 1) / step, mh = (h() + step - 1) / step;
    std::vector<float> ev;
    ComputeBackend::instance().lightMap(lights, scene_.ambientLuxValue(), toSceneX(x()), toSceneY(y()),
                                        step / scale_, mw, mh, ev);
    lastMapBackend_ = ComputeBackend::instance().lastBackendUsed();
    // Scala colori da EV 2 (blu scuro) a EV 14 (bianco caldo), fusa con lo sfondo.
    static const unsigned char ramp[][3] = {{30, 40, 110}, {40, 110, 190}, {40, 180, 170}, {150, 210, 80},
                                            {250, 210, 60}, {255, 140, 50}, {255, 245, 225}};
    std::vector<unsigned char> rgb(static_cast<size_t>(w()) * h() * 3);
    for (int py = 0; py < h(); ++py) {
        for (int px = 0; px < w(); ++px) {
            const float v = ev[static_cast<size_t>(py / step) * mw + px / step];
            const float t = std::clamp((v - 2.0f) / 12.0f, 0.0f, 1.0f) * 6.0f;
            const int i0 = std::min(5, static_cast<int>(t));
            const float f = t - i0;
            unsigned char* o = &rgb[(static_cast<size_t>(py) * w() + px) * 3];
            for (int c = 0; c < 3; ++c) {
                const float col = ramp[i0][c] * (1 - f) + ramp[i0 + 1][c] * f;
                o[c] = static_cast<unsigned char>(col * 0.55f + 248 * 0.45f);
            }
        }
    }
    fl_draw_image(rgb.data(), x(), y(), w(), h(), 3);
    // Legenda.
    const int lx = x() + w() - 190, ly = y() + 12 + (showRulers_ ? kRuler : 0);
    theme::softShadow(lx, ly, 176, 58, 8);
    theme::roundedRect(lx, ly, 176, 58, 8, FL_WHITE);
    for (int i = 0; i < 156; ++i) {
        const float t = i / 155.0f * 6.0f;
        const int i0 = std::min(5, static_cast<int>(t));
        const float f = t - i0;
        fl_color(static_cast<uchar>(ramp[i0][0] * (1 - f) + ramp[i0 + 1][0] * f),
                 static_cast<uchar>(ramp[i0][1] * (1 - f) + ramp[i0 + 1][1] * f),
                 static_cast<uchar>(ramp[i0][2] * (1 - f) + ramp[i0 + 1][2] * f));
        fl_yxline(lx + 10 + i, ly + 8, ly + 20);
    }
    fl_color(theme::text());
    fl_font(FL_HELVETICA, 10);
    fl_draw("EV 2", lx + 10, ly + 34);
    fl_draw("EV 14", lx + 136, ly + 34);
    fl_font(FL_HELVETICA, 9);
    fl_color(theme::mutedText());
    const std::string where = "Calcolato su " + lastMapBackend_;
    fl_draw(where.c_str(), lx + 10, ly + 40, 156, 12, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
}

void SceneCanvas::clearGuides() {
    scene_.guidesX.clear();
    scene_.guidesY.clear();
    changed();
}

double SceneCanvas::rulerStep() const {
    // Tacche principali ad almeno 70 pixel l'una dall'altra.
    static const double kSteps[] = {0.1, 0.2, 0.25, 0.5, 1, 2, 5, 10, 20};
    for (double s : kSteps)
        if (s * scale_ >= 70) return s;
    return 50;
}

int SceneCanvas::guideAt(int px, int py, bool& vertical) const {
    if (px < x() || py < y()) return -1;
    for (size_t i = 0; i < scene_.guidesX.size(); ++i)
        if (std::abs(toPxX(scene_.guidesX[i]) - px) <= 4) {
            vertical = true;
            return static_cast<int>(i);
        }
    for (size_t i = 0; i < scene_.guidesY.size(); ++i)
        if (std::abs(toPxY(scene_.guidesY[i]) - py) <= 4) {
            vertical = false;
            return static_cast<int>(i);
        }
    return -1;
}

void SceneCanvas::snapToGuides(SceneElement& e) const {
    // Aggancio magnetico entro 8 pixel.
    const double tol = 8.0 / scale_;
    for (double g : scene_.guidesX)
        if (std::fabs(e.x - g) < tol) e.x = g;
    for (double g : scene_.guidesY)
        if (std::fabs(e.y - g) < tol) e.y = g;
}

namespace {
std::string meters(double v, double step) {
    char buf[32];
    if (step >= 1) std::snprintf(buf, sizeof buf, "%.0f", v);
    else if (step >= 0.25 && std::fabs(v * 2 - std::round(v * 2)) < 1e-6) std::snprintf(buf, sizeof buf, "%.1f", v);
    else std::snprintf(buf, sizeof buf, "%.2f", v);
    std::string s = buf;
    if (s == "-0" || s == "-0.0" || s == "-0.00") s = "0";
    return s;
}
}  // namespace

void SceneCanvas::drawGuides() {
    const Fl_Color c = fl_rgb_color(0, 160, 200);
    fl_font(FL_HELVETICA_BOLD, 10);
    char buf[32];
    for (size_t i = 0; i < scene_.guidesX.size(); ++i) {
        const int px = toPxX(scene_.guidesX[i]);
        const bool active = dragGuide_ == static_cast<int>(i) && dragGuideVertical_;
        fl_color(c);
        fl_line_style(active ? FL_SOLID : FL_DASH, active ? 2 : 1);
        fl_yxline(px, y(), y() + h());
        fl_line_style(0);
        std::snprintf(buf, sizeof buf, "x %.2f m", scene_.guidesX[i]);
        const int tw = static_cast<int>(fl_width(buf)) + 10;
        const int ty = y() + (showRulers_ ? kRuler : 0) + 4;
        theme::roundedRect(px + 3, ty, tw, 16, 8, c);
        fl_color(FL_WHITE);
        fl_draw(buf, px + 8, ty + 12);
    }
    for (size_t i = 0; i < scene_.guidesY.size(); ++i) {
        const int py = toPxY(scene_.guidesY[i]);
        const bool active = dragGuide_ == static_cast<int>(i) && !dragGuideVertical_;
        fl_color(c);
        fl_line_style(active ? FL_SOLID : FL_DASH, active ? 2 : 1);
        fl_xyline(x(), py, x() + w());
        fl_line_style(0);
        std::snprintf(buf, sizeof buf, "y %.2f m", scene_.guidesY[i]);
        const int tw = static_cast<int>(fl_width(buf)) + 10;
        const int tx = x() + (showRulers_ ? kRuler : 0) + 4;
        theme::roundedRect(tx, py - 19, tw, 16, 8, c);
        fl_color(FL_WHITE);
        fl_draw(buf, tx + 5, py - 7);
    }
}

void SceneCanvas::drawMeasure() {
    if (!hasMeasure_) return;
    const int x0 = toPxX(measX0_), y0 = toPxY(measY0_), x1 = toPxX(measX1_), y1 = toPxY(measY1_);
    const Fl_Color c = fl_rgb_color(230, 90, 30);
    fl_color(c);
    fl_line_style(FL_SOLID, 2);
    fl_line(x0, y0, x1, y1);
    fl_line_style(0);
    // Estremi a "T" perpendicolari al metro.
    const double len = std::hypot(x1 - x0, y1 - y0);
    if (len > 1) {
        const double nx = -(y1 - y0) / len * 7, ny = (x1 - x0) / len * 7;
        fl_line_style(FL_SOLID, 2);
        fl_line(static_cast<int>(x0 - nx), static_cast<int>(y0 - ny), static_cast<int>(x0 + nx), static_cast<int>(y0 + ny));
        fl_line(static_cast<int>(x1 - nx), static_cast<int>(y1 - ny), static_cast<int>(x1 + nx), static_cast<int>(y1 + ny));
        fl_line_style(0);
    }
    const double d = std::hypot(measX1_ - measX0_, measY1_ - measY0_);
    char buf[64];
    double deg = std::atan2(-(measY1_ - measY0_), measX1_ - measX0_) * 180 / kPi;
    if (std::fabs(deg) < 0.5) deg = 0;  // niente "-0°"
    std::snprintf(buf, sizeof buf, "%.2f m  \xC2\xB7  %.0f\xC2\xB0", d, deg);
    fl_font(FL_HELVETICA_BOLD, 12);
    const int tw = static_cast<int>(fl_width(buf)) + 16;
    const int mx = (x0 + x1) / 2 - tw / 2, my = (y0 + y1) / 2 - 26;
    theme::softShadow(mx, my, tw, 20, 10);
    theme::roundedRect(mx, my, tw, 20, 10, c);
    fl_color(FL_WHITE);
    fl_draw(buf, mx + 8, my + 14);
}

void SceneCanvas::drawRulers() {
    const int R = kRuler;
    const Fl_Color bg1 = fl_rgb_color(250, 251, 253), bg2 = fl_rgb_color(232, 236, 242);
    const Fl_Color tick = fl_rgb_color(110, 116, 128), border = fl_rgb_color(196, 202, 212);
    theme::verticalGradient(x(), y(), w(), R, bg1, bg2);
    fl_color(bg2);
    fl_rectf(x(), y() + R, R, h() - R);
    fl_color(border);
    fl_xyline(x(), y() + R - 1, x() + w());
    fl_yxline(x() + R - 1, y(), y() + h());

    const double major = rulerStep();
    const int sub = (major == 0.25 || major == 2 || major == 0.2 || major == 20) ? 4 : (major == 1 || major == 10 || major == 0.1) ? 10 : 5;
    const double minor = major / sub;
    fl_font(FL_HELVETICA, 10);
    // Righello in alto: x.
    fl_push_clip(x() + R, y(), w() - R, R);
    for (double v = std::floor(toSceneX(x() + R) / minor) * minor; toPxX(v) <= x() + w(); v += minor) {
        const long k = std::lround(v / minor);
        const int px = toPxX(v);
        const bool isMajor = k % sub == 0, isHalf = sub % 2 == 0 && k % (sub / 2) == 0;
        fl_color(tick);
        fl_yxline(px, y() + R - (isMajor ? 14 : isHalf ? 9 : 5), y() + R - 1);
        if (isMajor) {
            fl_color(theme::text());
            fl_draw(meters(k * minor, major).c_str(), px + 3, y() + 11);
        }
    }
    fl_pop_clip();
    // Righello a sinistra: y, con le etichette ruotate.
    fl_push_clip(x(), y() + R, R, h() - R);
    for (double v = std::floor(toSceneY(y() + R) / minor) * minor; toPxY(v) <= y() + h(); v += minor) {
        const long k = std::lround(v / minor);
        const int py = toPxY(v);
        const bool isMajor = k % sub == 0, isHalf = sub % 2 == 0 && k % (sub / 2) == 0;
        fl_color(tick);
        fl_xyline(x() + R - (isMajor ? 14 : isHalf ? 9 : 5), py, x() + R - 1);
        if (isMajor) {
            fl_color(theme::text());
            fl_draw(90, meters(k * minor, major).c_str(), x() + 11, py - 3);
        }
    }
    fl_pop_clip();
    // Guide segnate sui righelli.
    fl_color(fl_rgb_color(0, 160, 200));
    for (double g : scene_.guidesX) {
        const int px = toPxX(g);
        if (px > x() + R) fl_polygon(px - 5, y() + R - 7, px + 5, y() + R - 7, px, y() + R - 1);
    }
    for (double g : scene_.guidesY) {
        const int py = toPxY(g);
        if (py > y() + R) fl_polygon(x() + R - 7, py - 5, x() + R - 7, py + 5, x() + R - 1, py);
    }
    // Angolo: unità di misura.
    theme::verticalGradient(x(), y(), R, R, bg1, bg2);
    fl_color(border);
    fl_xyline(x(), y() + R - 1, x() + R - 1);
    fl_yxline(x() + R - 1, y(), y() + R - 1);
    fl_color(theme::mutedText());
    fl_font(FL_HELVETICA_BOLD, 10);
    fl_draw("m", x(), y(), R, R, FL_ALIGN_CENTER);
}

void SceneCanvas::draw() {
    if (!viewInitialized_) resetView();
    fl_push_clip(x(), y(), w(), h());
    if (showLightMap_) {
        drawLightMap();
        drawGrid();
        // Sopra la mappa della luce: campo inquadrato e fasci come semplice indicazione.
        for (const auto& e : scene_.elements()) {
            if (e.kind == ElementKind::ShootPoint) drawCone(e);
            else if (e.info().emitsLight) drawBeam(e);
        }
    } else {
        // Sfondo, fasci e campo inquadrato sommati in un'unica immagine, sotto a tutti gli elementi.
        drawLightLayer();
        drawGrid();
    }

    // Prima fondali, poi luci/schermi, poi soggetti e fotocamera in primo piano.
    const ElementCategory order[] = {ElementCategory::Backdrop, ElementCategory::Screen, ElementCategory::Light,
                                     ElementCategory::Prop, ElementCategory::Subject, ElementCategory::Camera};
    for (auto cat : order)
        for (const auto& e : scene_.elements())
            if (e.info().category == cat) drawElement(e, e.id == selectedId_);
    drawLabels();

    if (scene_.elements().empty()) {
        fl_color(fl_rgb_color(140, 145, 155));
        fl_font(FL_HELVETICA, 15);
        const char* msg = "Trascina qui luci, schermi, soggetti e il punto di scatto dall'elenco a sinistra";
        fl_draw(msg, x(), y() + h() / 2 - 20, w(), 20, FL_ALIGN_CENTER);
        fl_font(FL_HELVETICA, 12);
        fl_draw("Clic per selezionare  \xC2\xB7  trascina per spostare  \xC2\xB7  rotellina per ruotare  \xC2\xB7  Alt+rotellina o +/- per la potenza delle luci  \xC2\xB7  Ctrl+rotellina per lo zoom  \xC2\xB7  tasto destro: metro  \xC2\xB7  trascina dai righelli per una guida",
                x(), y() + h() / 2 + 6, w(), 20, FL_ALIGN_CENTER);
    }
    if (dropX_ >= 0) {
        fl_color(fl_rgb_color(40, 110, 220));
        fl_line_style(FL_DASH, 2);
        fl_arc(dropX_ - 20, dropY_ - 20, 40, 40, 0, 360);
        fl_line_style(0);
    }
    drawGuides();
    drawMeasure();
    if (!overlay_.empty()) {
        fl_font(FL_HELVETICA_BOLD, 13);
        int tw = 0, th = 0;
        fl_measure(overlay_.c_str(), tw, th);
        const int off = showRulers_ ? kRuler : 0;
        const int bx = x() + 12 + off, by = y() + 12 + off;
        theme::softShadow(bx, by, tw + 24, th + 14, 9);
        theme::verticalGradient(bx, by, tw + 24, th + 14, theme::headerTop(), theme::headerBottom(), 9);
        fl_color(FL_WHITE);
        fl_draw(overlay_.c_str(), bx + 12, by + 7, tw, th, FL_ALIGN_LEFT | FL_ALIGN_TOP);
    }
    if (showRulers_) drawRulers();
    fl_pop_clip();
    if (onDrawn) onDrawn();
}

}  // namespace ph
