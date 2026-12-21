#include "EquipmentCatalog.h"

#include "Icons.h"
#include "ai/SettingsEngine.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>
#include <string>

namespace ph {

CatalogGrid::CatalogGrid(int X, int Y, int W, Mode mode) : Fl_Widget(X, Y, W, 10), mode_(mode) {}

void CatalogGrid::setItems(std::vector<int> items, int selected) {
    items_ = std::move(items);
    selected_ = selected;
    relayout(w());
}

void CatalogGrid::relayout(int width) {
    cols_ = std::max(1, (width - kGap) / (kCardW + kGap));
    const int rows = (static_cast<int>(items_.size()) + cols_ - 1) / cols_;
    size(width, kGap + rows * (kCardH + kGap));
    redraw();
}

int CatalogGrid::itemAt(int px, int py) const {
    const int cx = (px - x() - kGap) / (kCardW + kGap);
    const int cy = (py - y() - kGap) / (kCardH + kGap);
    if (cx < 0 || cy < 0 || cx >= cols_) return -1;
    const int ix = px - x() - kGap - cx * (kCardW + kGap), iy = py - y() - kGap - cy * (kCardH + kGap);
    if (ix > kCardW || iy > kCardH) return -1;
    const int i = cy * cols_ + cx;
    return i < static_cast<int>(items_.size()) ? i : -1;
}

int CatalogGrid::handle(int event) {
    switch (event) {
        case FL_ENTER: return 1;
        case FL_MOVE: {
            const int i = itemAt(Fl::event_x(), Fl::event_y());
            if (i != hover_) {
                hover_ = i;
                redraw();
            }
            return 1;
        }
        case FL_LEAVE:
            hover_ = -1;
            redraw();
            return 1;
        case FL_PUSH: {
            const int i = itemAt(Fl::event_x(), Fl::event_y());
            if (i >= 0) {
                selected_ = items_[i];
                redraw();
                if (onPick) onPick(items_[i]);
            }
            return 1;
        }
        default: return Fl_Widget::handle(event);
    }
}

void CatalogGrid::draw() {
    const auto& db = EquipmentDatabase::instance();
    fl_push_clip(x(), y(), w(), h());
    fl_color(fl_rgb_color(236, 238, 242));
    fl_rectf(x(), y(), w(), h());
    char buf[160];
    for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
        const int cx = x() + kGap + (i % cols_) * (kCardW + kGap);
        const int cy = y() + kGap + (i / cols_) * (kCardH + kGap);
        const int idx = items_[i];
        const bool sel = idx == selected_, hot = i == hover_;
        fl_color(FL_WHITE);
        fl_rectf(cx, cy, kCardW, kCardH);
        fl_color(sel ? fl_rgb_color(40, 110, 220) : hot ? fl_rgb_color(140, 170, 220) : fl_rgb_color(205, 210, 220));
        fl_rect(cx, cy, kCardW, kCardH);
        if (sel) fl_rect(cx + 1, cy + 1, kCardW - 2, kCardH - 2);

        std::string title, line1, line2, price;
        if (mode_ == Mode::Cameras) {
            const Camera& c = db.cameras()[idx];
            const auto lenses = db.lensesForCamera(idx);
            const Lens& kit = db.lenses()[lenses.front()];
            drawCameraWithLens(c, kit, kit.focalMin, cx + 10, cy + 8, kCardW - 20, 100);
            title = c.displayName();
            std::snprintf(buf, sizeof buf, "%s %.0f MP \xC2\xB7 %s", c.sensorFormat.c_str(), c.megapixels, mountName(c.mount));
            line1 = buf;
            std::snprintf(buf, sizeof buf, "ISO pulito %d \xC2\xB7 %s%s", c.usableIso, c.video.c_str(), c.ibis ? " \xC2\xB7 IBIS" : "");
            line2 = buf;
            price = "~" + std::to_string(c.priceEur) + " \xE2\x82\xAC";
        } else {
            const Lens& l = db.lenses()[idx];
            const Camera& c = db.cameras()[cameraIndex_];
            drawCameraWithLens(c, l, l.focalMin, cx + 10, cy + 8, kCardW - 20, 100);
            title = l.name;
            if (l.isPrime())
                std::snprintf(buf, sizeof buf, "%.0f mm (%.0f mm equiv.) \xC2\xB7 %s", l.focalMin, l.focalMin * c.cropFactor(),
                              SettingsEngine::formatAperture(l.apertureWide).c_str());
            else
                std::snprintf(buf, sizeof buf, "%.0f-%.0f mm \xC2\xB7 %s-%.1f", l.focalMin, l.focalMax,
                              SettingsEngine::formatAperture(l.apertureWide).c_str(), l.apertureTele);
            line1 = buf;
            std::snprintf(buf, sizeof buf, "Fuoco minimo %.2f m%s", l.minFocusM, l.stabilized ? " \xC2\xB7 stabilizzato" : "");
            line2 = buf;
            price = "~" + std::to_string(l.priceEur) + " \xE2\x82\xAC";
        }
        fl_color(fl_rgb_color(30, 35, 45));
        fl_font(FL_HELVETICA_BOLD, 12);
        fl_draw(title.c_str(), cx + 8, cy + 114, kCardW - 16, 30, FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
        fl_color(fl_rgb_color(100, 105, 115));
        fl_font(FL_HELVETICA, 11);
        fl_draw(line1.c_str(), cx + 8, cy + 146, kCardW - 16, 14, FL_ALIGN_LEFT | FL_ALIGN_CLIP);
        fl_draw(line2.c_str(), cx + 8, cy + 161, kCardW - 16, 14, FL_ALIGN_LEFT | FL_ALIGN_CLIP);
        fl_color(fl_rgb_color(40, 110, 60));
        fl_font(FL_HELVETICA_BOLD, 12);
        fl_draw(price.c_str(), cx + 8, cy + 178, kCardW - 16, 16, FL_ALIGN_LEFT);
        if (sel) {
            fl_color(fl_rgb_color(40, 110, 220));
            fl_font(FL_HELVETICA_BOLD, 11);
            fl_draw("IN USO", cx + 8, cy + 178, kCardW - 16, 16, FL_ALIGN_RIGHT);
        }
    }
    fl_pop_clip();
}

EquipmentCatalog::EquipmentCatalog() : Fl_Double_Window(800, 640, "Catalogo attrezzatura") {
    size_range(400, 300);
    tabs_ = new Fl_Tabs(0, 0, w(), h());
    camScroll_ = new Fl_Scroll(0, 25, w(), h() - 25, "Fotocamere");
    camScroll_->type(Fl_Scroll::VERTICAL);
    cameras_ = new CatalogGrid(0, 25, w() - Fl::scrollbar_size(), CatalogGrid::Mode::Cameras);
    camScroll_->end();
    lensScroll_ = new Fl_Scroll(0, 25, w(), h() - 25, "Obiettivi compatibili");
    lensScroll_->type(Fl_Scroll::VERTICAL);
    lenses_ = new CatalogGrid(0, 25, w() - Fl::scrollbar_size(), CatalogGrid::Mode::Lenses);
    lensScroll_->end();
    lensScroll_->hide();
    tabs_->end();
    end();
    resizable(tabs_);

    cameras_->onPick = [this](int i) {
        cameraIndex_ = i;
        if (onCameraPicked) onCameraPicked(i);
        // L'obiettivo potrebbe essere cambiato per compatibilità: lo legge il chiamante con open().
    };
    lenses_->onPick = [this](int i) {
        lensIndex_ = i;
        if (onLensPicked) onLensPicked(i);
    };
}

void EquipmentCatalog::open(int cameraIndex, int lensIndex) {
    cameraIndex_ = cameraIndex;
    lensIndex_ = lensIndex;
    refresh();
    show();
}

void EquipmentCatalog::refresh() {
    const auto& db = EquipmentDatabase::instance();
    std::vector<int> all(db.cameras().size());
    for (size_t i = 0; i < all.size(); ++i) all[i] = static_cast<int>(i);
    cameras_->setItems(all, cameraIndex_);
    lenses_->setCameraForLenses(cameraIndex_);
    lenses_->setItems(db.lensesForCamera(cameraIndex_), lensIndex_);
    char label[96];
    std::snprintf(label, sizeof label, "Obiettivi per %s", db.cameras()[cameraIndex_].displayName().c_str());
    lensScroll_->copy_label(label);
    tabs_->redraw();
}

void EquipmentCatalog::resize(int X, int Y, int W, int H) {
    Fl_Double_Window::resize(X, Y, W, H);
    cameras_->relayout(camScroll_->w() - Fl::scrollbar_size());
    lenses_->relayout(lensScroll_->w() - Fl::scrollbar_size());
}

}  // namespace ph
