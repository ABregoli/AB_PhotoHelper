// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "EquipmentCatalog.h"

#include "Icons.h"
#include "ImageCache.h"
#include "Theme.h"
#include "ai/SettingsEngine.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include "LibraryEditor.h"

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
                const int idx = items_[i];
                if (Fl::event_clicks() && onEdit)
                    onEdit(idx);
                else if (onPick)
                    onPick(idx);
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
        theme::softShadow(cx, cy, kCardW, kCardH, 10);
        theme::roundedRect(cx, cy, kCardW, kCardH, 10, FL_WHITE);
        const Fl_Color border = sel ? theme::accent() : hot ? fl_rgb_color(140, 170, 220) : fl_rgb_color(210, 214, 222);
        theme::roundedFrame(cx, cy, kCardW, kCardH, 10, border);
        if (sel) theme::roundedFrame(cx + 1, cy + 1, kCardW - 2, kCardH - 2, 9, border);

        std::string title, line1, line2, price;
        if (mode_ == Mode::Cameras) {
            const Camera& c = db.cameras()[idx];
            const auto lenses = db.lensesForCamera(idx);
            const int kit = lenses.empty() ? 0 : lenses.front();
            if (auto* img = images::cameraImage(idx, kit, db.lenses()[kit].focalMin, kCardW - 20, 100, FL_WHITE))
                img->draw(cx + 10, cy + 8);
            title = c.displayName() + (c.custom ? "  \xE2\x98\x85" : c.modified ? "  (modificata)" : "");
            std::snprintf(buf, sizeof buf, "%s %.0f MP \xC2\xB7 %s", c.sensorFormat.c_str(), c.megapixels, mountName(c.mount));
            line1 = buf;
            std::snprintf(buf, sizeof buf, "ISO pulito %d \xC2\xB7 %s%s", c.usableIso, c.video.c_str(), c.ibis ? " \xC2\xB7 IBIS" : "");
            line2 = buf;
            price = "~" + std::to_string(c.priceEur) + " \xE2\x82\xAC";
        } else {
            const Lens& l = db.lenses()[idx];
            const Camera& c = db.cameras()[cameraIndex_];
            if (auto* img = images::lensImage(idx, cameraIndex_, kCardW - 20, 100, FL_WHITE)) img->draw(cx + 10, cy + 8);
            title = l.name + (l.custom ? "  \xE2\x98\x85" : l.modified ? "  (modificato)" : "");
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

namespace {
enum Tool { ToolNew, ToolEdit, ToolDuplicate, ToolDelete, ToolRestore };
struct ToolData {
    EquipmentCatalog* self;
    bool lenses;
    int what;
};
}  // namespace

EquipmentCatalog::EquipmentCatalog() : Fl_Double_Window(820, 680, "Catalogo attrezzatura") {
    size_range(480, 360);
    color(theme::panelBg());
    tabs_ = new Fl_Tabs(0, 0, w(), h());
    static const char* labels[] = {"Nuova", "Modifica", "Duplica", "Elimina", "Ripristina originale"};
    static const char* tips[] = {"Aggiungi una voce con la scheda dei parametri", "Modifica parametri e foto (anche doppio clic)",
                                 "Crea una copia personalizzata", "Elimina una voce personalizzata",
                                 "Annulla le modifiche a una voce di serie"};
    static const int widths[] = {80, 90, 80, 80, 150};
    for (int t = 0; t < 2; ++t) {
        auto* tab = new Fl_Group(0, 25, w(), h() - 25, t == 0 ? "Fotocamere" : "Obiettivi");
        int bx = 8;
        Fl_Widget* restore = nullptr;
        for (int i = 0; i < 5; ++i) {
            auto* b = new Fl_Button(bx, 32, widths[i], 28, labels[i]);
            b->tooltip(tips[i]);
            b->labelsize(12);
            b->callback(toolbarCb, new ToolData{this, t == 1, i});
            if (i == ToolNew) {
                b->color(theme::accent());
                b->labelcolor(FL_WHITE);
            }
            if (i == ToolRestore) restore = b;
            bx += widths[i] + 6;
        }
        auto* hint = new Fl_Box(bx + 4, 32, w() - bx - 12, 28, "Clic: monta sul punto di scatto  \xC2\xB7  doppio clic: modifica");
        hint->labelsize(11);
        hint->labelcolor(theme::mutedText());
        hint->align(FL_ALIGN_INSIDE | FL_ALIGN_RIGHT);
        auto* scroll = new Fl_Scroll(0, 66, w(), h() - 66);
        scroll->type(Fl_Scroll::VERTICAL);
        scroll->box(FL_FLAT_BOX);
        scroll->color(theme::panelBg());
        auto* grid = new CatalogGrid(0, 66, w() - Fl::scrollbar_size(), t == 0 ? CatalogGrid::Mode::Cameras : CatalogGrid::Mode::Lenses);
        scroll->end();
        tab->end();
        tab->resizable(scroll);
        if (t == 0) {
            camTab_ = tab;
            camScroll_ = scroll;
            cameras_ = grid;
            camRestore_ = restore;
        } else {
            lensTab_ = tab;
            lensScroll_ = scroll;
            lenses_ = grid;
            lensRestore_ = restore;
        }
    }
    lensTab_->hide();
    tabs_->end();
    end();
    resizable(tabs_);

    cameras_->onPick = [this](int i) {
        cameraIndex_ = i;
        if (onCameraPicked) onCameraPicked(i);
    };
    lenses_->onPick = [this](int i) {
        lensIndex_ = i;
        if (onLensPicked) onLensPicked(i);
    };
    cameras_->onEdit = [this](int) { Fl::add_timeout(0, [](void* d) { static_cast<EquipmentCatalog*>(d)->action(false, ToolEdit); }, this); };
    lenses_->onEdit = [this](int) { Fl::add_timeout(0, [](void* d) { static_cast<EquipmentCatalog*>(d)->action(true, ToolEdit); }, this); };
}

void EquipmentCatalog::toolbarCb(Fl_Widget*, void* data) {
    auto* td = static_cast<ToolData*>(data);
    td->self->action(td->lenses, td->what);
}

void EquipmentCatalog::action(bool lensesTab, int what) {
    auto& db = EquipmentDatabase::edit();
    const int sel = lensesTab ? lenses_->selected() : cameras_->selected();
    if (!onModify) return;
    if (!lensesTab) {
        const bool valid = sel >= 0 && sel < static_cast<int>(db.cameras().size());
        switch (what) {
            case ToolNew:
            case ToolDuplicate: {
                Camera c = valid ? db.cameras()[sel] : db.cameras()[0];
                if (what == ToolNew) {
                    c.brand = "";
                    c.model = "";
                    c.photoPath.clear();
                    c.priceEur = 0;
                } else {
                    c.model += " (copia)";
                }
                if (editCameraDialog(c, what == ToolNew ? "Nuova fotocamera" : "Duplica fotocamera"))
                    onModify([&db, c, this] { cameraIndex_ = db.addCamera(c); });
                break;
            }
            case ToolEdit: {
                if (!valid) return;
                Camera c = db.cameras()[sel];
                if (editCameraDialog(c, "Modifica fotocamera")) onModify([&db, c, sel] { db.updateCamera(sel, c); });
                break;
            }
            case ToolDelete:
                if (!valid) return;
                if (!db.cameras()[sel].custom) {
                    fl_alert("Le fotocamere di serie non si eliminano: puoi modificarle o ripristinarle.");
                    return;
                }
                if (fl_choice("Eliminare \"%s\" dalla libreria?", "Annulla", "Elimina", nullptr,
                              db.cameras()[sel].displayName().c_str()) == 1)
                    onModify([&db, sel] { db.removeCamera(sel); });
                break;
            case ToolRestore:
                if (valid && db.cameras()[sel].modified) onModify([&db, sel] { db.restoreCamera(sel); });
                break;
        }
    } else {
        const bool valid = sel >= 0 && sel < static_cast<int>(db.lenses().size());
        switch (what) {
            case ToolNew:
            case ToolDuplicate: {
                Lens l = valid ? db.lenses()[sel] : db.lenses()[db.lensesForCamera(cameraIndex_).front()];
                if (what == ToolNew) {
                    l.name = "";
                    l.photoPath.clear();
                    l.priceEur = 0;
                    l.mount = db.cameras()[cameraIndex_].mount;
                } else {
                    l.name += " (copia)";
                }
                if (editLensDialog(l, what == ToolNew ? "Nuovo obiettivo" : "Duplica obiettivo"))
                    onModify([&db, l] { db.addLens(l); });
                break;
            }
            case ToolEdit: {
                if (!valid) return;
                Lens l = db.lenses()[sel];
                if (editLensDialog(l, "Modifica obiettivo")) onModify([&db, l, sel] { db.updateLens(sel, l); });
                break;
            }
            case ToolDelete:
                if (!valid) return;
                if (!db.lenses()[sel].custom) {
                    fl_alert("Gli obiettivi di serie non si eliminano: puoi modificarli o ripristinarli.");
                    return;
                }
                if (fl_choice("Eliminare \"%s\" dalla libreria?", "Annulla", "Elimina", nullptr, db.lenses()[sel].name.c_str()) == 1)
                    onModify([&db, sel] { db.removeLens(sel); });
                break;
            case ToolRestore:
                if (valid && db.lenses()[sel].modified) onModify([&db, sel] { db.restoreLens(sel); });
                break;
        }
    }
}

void EquipmentCatalog::open(int cameraIndex, int lensIndex) {
    cameraIndex_ = cameraIndex;
    lensIndex_ = lensIndex;
    refresh();
    show();
}

void EquipmentCatalog::refresh() {
    const auto& db = EquipmentDatabase::instance();
    cameraIndex_ = std::clamp(cameraIndex_, 0, static_cast<int>(db.cameras().size()) - 1);
    std::vector<int> all(db.cameras().size());
    for (size_t i = 0; i < all.size(); ++i) all[i] = static_cast<int>(i);
    cameras_->setItems(all, cameraIndex_);
    lenses_->setCameraForLenses(cameraIndex_);
    lenses_->setItems(db.lensesForCamera(cameraIndex_), lensIndex_);
    char label[96];
    std::snprintf(label, sizeof label, "Obiettivi per %s", db.cameras()[cameraIndex_].displayName().c_str());
    lensTab_->copy_label(label);
    tabs_->redraw();
    redraw();
}

void EquipmentCatalog::resize(int X, int Y, int W, int H) {
    Fl_Double_Window::resize(X, Y, W, H);
    cameras_->relayout(camScroll_->w() - Fl::scrollbar_size());
    lenses_->relayout(lensScroll_->w() - Fl::scrollbar_size());
}

}  // namespace ph
