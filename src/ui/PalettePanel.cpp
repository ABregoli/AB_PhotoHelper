#include "PalettePanel.h"

#include "SceneCanvas.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <cctype>
#include <cstdlib>
#include <string>

namespace ph {

namespace {
Fl_Color swatch(ElementKind k) {
    switch (kindInfo(k).category) {
        case ElementCategory::Light: return fl_rgb_color(245, 196, 60);
        case ElementCategory::Screen: return fl_rgb_color(150, 160, 175);
        case ElementCategory::Backdrop: return k == ElementKind::GreenScreen ? fl_rgb_color(60, 190, 80) : fl_rgb_color(120, 150, 200);
        case ElementCategory::Subject: return fl_rgb_color(110, 190, 130);
        case ElementCategory::Camera: return fl_rgb_color(70, 80, 100);
    }
    return FL_GRAY;
}
}  // namespace

PaletteList::PaletteList(int X, int Y, int W) : Fl_Widget(X, Y, W, 10) {
    const ElementCategory cats[] = {ElementCategory::Camera, ElementCategory::Subject, ElementCategory::Light,
                                    ElementCategory::Screen, ElementCategory::Backdrop};
    for (auto c : cats) {
        rows_.push_back({true, c, ElementKind::Count});
        for (int k = 0; k < static_cast<int>(ElementKind::Count); ++k) {
            const auto& info = kindInfo(static_cast<ElementKind>(k));
            if (info.category == c) rows_.push_back({false, c, info.kind});
        }
    }
    size(W, rowY(static_cast<int>(rows_.size())) - Y + 4);
    tooltip("Trascina un elemento sul piano (oppure doppio clic per aggiungerlo al centro)");
}

int PaletteList::rowY(int i) const {
    int yy = y();
    for (int k = 0; k < i && k < static_cast<int>(rows_.size()); ++k) yy += rows_[k].header ? kHeaderH : kRowH;
    return yy;
}

int PaletteList::rowAt(int py) const {
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        const int top = rowY(i);
        const int hgt = rows_[i].header ? kHeaderH : kRowH;
        if (py >= top && py < top + hgt) return rows_[i].header ? -1 : i;
    }
    return -1;
}

int PaletteList::handle(int event) {
    switch (event) {
        case FL_ENTER:
            return 1;
        case FL_MOVE: {
            const int r = rowAt(Fl::event_y());
            if (r != hover_) {
                hover_ = r;
                redraw();
            }
            return 1;
        }
        case FL_LEAVE:
            hover_ = -1;
            redraw();
            return 1;
        case FL_PUSH:
            pressed_ = rowAt(Fl::event_y());
            pressX_ = Fl::event_x();
            pressY_ = Fl::event_y();
            if (pressed_ >= 0 && Fl::event_clicks() && onActivate) {
                onActivate(rows_[pressed_].kind);
                pressed_ = -1;
            }
            redraw();
            return 1;
        case FL_DRAG:
            if (pressed_ >= 0 && (std::abs(Fl::event_x() - pressX_) + std::abs(Fl::event_y() - pressY_) > 6)) {
                const std::string payload = std::string(SceneCanvas::kDndPrefix) + kindInfo(rows_[pressed_].kind).id;
                pressed_ = -1;
                redraw();
                Fl::copy(payload.c_str(), static_cast<int>(payload.size()), 0);
                Fl::dnd();
            }
            return 1;
        case FL_RELEASE:
            pressed_ = -1;
            redraw();
            return 1;
        default:
            return Fl_Widget::handle(event);
    }
}

void PaletteList::draw() {
    fl_push_clip(x(), y(), w(), h());
    fl_color(fl_rgb_color(236, 238, 242));
    fl_rectf(x(), y(), w(), h());
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        const Row& r = rows_[i];
        const int top = rowY(i);
        if (r.header) {
            fl_color(fl_rgb_color(90, 100, 120));
            fl_font(FL_HELVETICA_BOLD, 11);
            std::string label = categoryLabel(r.category);
            for (auto& ch : label) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            fl_draw(label.c_str(), x() + 8, top + kHeaderH - 7);
            continue;
        }
        const auto& info = kindInfo(r.kind);
        const bool hot = i == hover_ || i == pressed_;
        fl_color(hot ? fl_rgb_color(214, 228, 248) : FL_WHITE);
        fl_rectf(x() + 4, top + 2, w() - 8, kRowH - 4);
        fl_color(fl_rgb_color(205, 210, 220));
        fl_rect(x() + 4, top + 2, w() - 8, kRowH - 4);
        fl_color(swatch(r.kind));
        fl_rectf(x() + 10, top + 9, 16, 16);
        fl_color(fl_rgb_color(30, 35, 45));
        fl_font(FL_HELVETICA, 13);
        fl_draw(info.label, x() + 34, top + 16);
        fl_color(fl_rgb_color(120, 125, 135));
        fl_font(FL_HELVETICA, 10);
        fl_draw(info.description, x() + 34, top + 28);
    }
    fl_pop_clip();
}

PalettePanel::PalettePanel(int X, int Y, int W, int H) : Fl_Group(X, Y, W, H) {
    scroll_ = new Fl_Scroll(X, Y, W, H);
    scroll_->type(Fl_Scroll::VERTICAL);
    scroll_->box(FL_NO_BOX);
    list_ = new PaletteList(X, Y, W - Fl::scrollbar_size());
    scroll_->end();
    end();
    resizable(scroll_);
}

void PalettePanel::resize(int X, int Y, int W, int H) {
    Fl_Group::resize(X, Y, W, H);
    list_->size(W - Fl::scrollbar_size(), list_->h());
}

}  // namespace ph
