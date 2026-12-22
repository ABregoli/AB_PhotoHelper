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
#include <FL/Fl_Choice.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include "LibraryEditor.h"
#include "core/Scene.h"
#include "core/Updater.h"

#include <cstdio>
#include <filesystem>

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
        // Solo le schede nella zona da ridisegnare: lo scorrimento resta fluido anche con molte voci.
        if (!fl_not_clipped(cx - 6, cy - 6, kCardW + 12, kCardH + 12)) continue;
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
        } else if (mode_ == Mode::Lights) {
            const LightFixture& f = db.lights()[idx];
            Fl_RGB_Image* img = f.photoPath.empty() ? nullptr : images::photo(f.photoPath, kCardW - 20, 100, FL_WHITE);
            if (img) {
                img->draw(cx + 10, cy + 8);
            } else {
                const ElementKindInfo* k = kindInfoById(f.kindId);
                drawKindIcon(k ? k->kind : ElementKind::LedPanel, cx + kCardW / 2 - 50, cy + 8, 100, 100);
            }
            title = f.displayName() + (f.custom ? "  \xE2\x98\x85" : f.modified ? "  (modificata)" : "");
            const ElementKindInfo* k = kindInfoById(f.kindId);
            if (f.isFlash())
                std::snprintf(buf, sizeof buf, "%s \xC2\xB7 %.0f W \xC2\xB7 NG %.0f", k ? k->label : "Flash", f.powerW, f.guideNumber);
            else
                std::snprintf(buf, sizeof buf, "%s \xC2\xB7 %.0f W \xC2\xB7 %.0f lux a 1 m", k ? k->label : "Luce", f.powerW,
                              f.outputLux1m);
            line1 = buf;
            if (f.kelvinMin > 0 && f.kelvinMax > f.kelvinMin)
                std::snprintf(buf, sizeof buf, "%d-%d K%s", f.kelvinMin, f.kelvinMax,
                              f.cri > 0 ? (" \xC2\xB7 CRI " + std::to_string(f.cri)).c_str() : "");
            else
                std::snprintf(buf, sizeof buf, "%d K%s", f.kelvin, f.cri > 0 ? (" \xC2\xB7 CRI " + std::to_string(f.cri)).c_str() : "");
            line2 = buf;
            price = "~" + std::to_string(f.priceEur) + " \xE2\x82\xAC";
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
            fl_draw(mode_ == Mode::Lights ? "SELEZIONATA" : "IN USO", cx + 8, cy + 178, kCardW - 16, 16, FL_ALIGN_RIGHT);
        }
    }
    fl_pop_clip();
}

// ------------------------------------------------------------------ scorrimento

void CatalogScroll::draw() {
    // Ridisegno completo: niente copia dei pixel già disegnati.
    clear_damage(FL_DAMAGE_ALL);
    Fl_Scroll::draw();
}

int CatalogScroll::handle(int event) {
    const int r = Fl_Scroll::handle(event);
    if (yposition() != lastY_) {
        lastY_ = yposition();
        // La scheda sotto il puntatore è cambiata: niente evidenziazione rimasta indietro.
        if (grid) grid->clearHover();
        redraw();
    }
    return r;
}

namespace {
enum Tool { ToolNew, ToolEdit, ToolDuplicate, ToolDelete, ToolRestore, ToolUpdate };
struct ToolData {
    EquipmentCatalog* self;
    int tab;
    int what;
};
}  // namespace

EquipmentCatalog::EquipmentCatalog() : Fl_Double_Window(820, 680, "Catalogo attrezzatura") {
    size_range(560, 360);
    color(theme::panelBg());
    tabs_ = new Fl_Tabs(0, 0, w(), h());
    static const char* labels[] = {"Nuova", "Modifica", "Duplica", "Elimina", "Ripristina originale"};
    static const char* tips[] = {"Aggiungi una voce con la scheda dei parametri", "Modifica parametri e foto (anche doppio clic)",
                                 "Crea una copia personalizzata", "Elimina una voce personalizzata",
                                 "Annulla le modifiche a una voce di serie"};
    static const int widths[] = {80, 90, 80, 80, 150};
    static const char* tabLabels[] = {"Fotocamere", "Obiettivi", "Luci e lampadine"};
    for (int t = 0; t < 3; ++t) {
        auto* tab = new Fl_Group(0, 25, w(), h() - 25, tabLabels[t]);
        int bx = 8;
        for (int i = 0; i < 5; ++i) {
            auto* b = new Fl_Button(bx, 32, widths[i], 28, labels[i]);
            b->tooltip(tips[i]);
            b->labelsize(12);
            b->callback(toolbarCb, new ToolData{this, t, i});
            if (i == ToolNew) {
                b->color(theme::accent());
                b->labelcolor(FL_WHITE);
            }
            bx += widths[i] + 6;
        }
        auto* upd = new Fl_Button(w() - 8 - 150, 32, 150, 28, "Aggiorna catalogo...");
        upd->labelsize(12);
        upd->tooltip("Scarica da Internet l'elenco aggiornato di fotocamere, obiettivi e luci\n"
                     "(le tue voci e le tue modifiche restano)");
        upd->callback(toolbarCb, new ToolData{this, t, ToolUpdate});
        auto* spacer = new Fl_Box(bx, 32, upd->x() - bx - 4, 28);
        int top = 66;
        if (t == TabLights) {
            auto* bl = new Fl_Box(8, 66, 80, 28, "Produttore");
            bl->labelsize(12);
            bl->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
            brand_ = new Fl_Choice(88, 66, 220, 28);
            brand_->textsize(12);
            brand_->callback([](Fl_Widget*, void* d) {
                auto* self = static_cast<EquipmentCatalog*>(d);
                const auto brands = EquipmentDatabase::instance().lightBrands();
                const int v = self->brand_->value();
                self->brandName_ = v > 0 && v <= static_cast<int>(brands.size()) ? brands[v - 1] : std::string();
                self->refresh();
            }, this);
            brandInfo_ = new Fl_Box(316, 66, w() - 324, 28);
            brandInfo_->labelsize(11);
            brandInfo_->labelcolor(theme::mutedText());
            brandInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
            top = 100;
        }
        auto* scroll = new CatalogScroll(0, top, w(), h() - top);
        scroll->type(Fl_Scroll::VERTICAL);
        scroll->box(FL_FLAT_BOX);
        scroll->color(theme::panelBg());
        scroll->scrollbar.linesize(60);
        auto* grid = new CatalogGrid(0, top, w() - Fl::scrollbar_size(),
                                     t == TabCameras ? CatalogGrid::Mode::Cameras
                                     : t == TabLenses ? CatalogGrid::Mode::Lenses
                                                      : CatalogGrid::Mode::Lights);
        scroll->grid = grid;
        scroll->end();
        tab->end();
        tab->resizable(scroll);
        (void)spacer;
        if (t == TabCameras) {
            camTab_ = tab;
            camScroll_ = scroll;
            cameras_ = grid;
        } else if (t == TabLenses) {
            lensTab_ = tab;
            lensScroll_ = scroll;
            lenses_ = grid;
        } else {
            lightTab_ = tab;
            lightScroll_ = scroll;
            lights_ = grid;
        }
    }
    lensTab_->hide();
    lightTab_->hide();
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
    lights_->onPick = [this](int i) {
        lightIndex_ = i;
        if (onLightPicked) onLightPicked(i);
    };
    cameras_->onEdit = [this](int) { Fl::add_timeout(0, [](void* d) { static_cast<EquipmentCatalog*>(d)->action(TabCameras, ToolEdit); }, this); };
    lenses_->onEdit = [this](int) { Fl::add_timeout(0, [](void* d) { static_cast<EquipmentCatalog*>(d)->action(TabLenses, ToolEdit); }, this); };
    lights_->onEdit = [this](int) { Fl::add_timeout(0, [](void* d) { static_cast<EquipmentCatalog*>(d)->action(TabLights, ToolEdit); }, this); };
}

void EquipmentCatalog::toolbarCb(Fl_Widget*, void* data) {
    auto* td = static_cast<ToolData*>(data);
    if (td->what == ToolUpdate) td->self->updateCatalog();
    else td->self->action(td->tab, td->what);
}

void EquipmentCatalog::showTab(Tab tab) {
    tabs_->value(tab == TabCameras ? camTab_ : tab == TabLenses ? lensTab_ : lightTab_);
    tabs_->redraw();
}

void EquipmentCatalog::setLightSelection(int index) {
    lightIndex_ = index;
    lights_->setSelected(index);
}

void EquipmentCatalog::lightAction(int what) {
    auto& db = EquipmentDatabase::edit();
    const int sel = lights_->selected();
    const bool valid = sel >= 0 && sel < static_cast<int>(db.lights().size());
    switch (what) {
        case ToolNew:
        case ToolDuplicate: {
            LightFixture f;
            if (valid) f = db.lights()[sel];
            else if (!db.lights().empty()) f = db.lights()[0];
            if (what == ToolNew) {
                // Produttore già scelto nel filtro, il resto da compilare.
                f.brand = brandName_;
                f.model = "";
                f.notes.clear();
                f.photoPath.clear();
                f.priceEur = 0;
            } else {
                f.model += " (copia)";
            }
            if (editLightDialog(f, what == ToolNew ? "Nuova fonte luminosa" : "Duplica fonte luminosa"))
                onModify([&db, f, this] { lightIndex_ = db.addLight(f); });
            break;
        }
        case ToolEdit: {
            if (!valid) return;
            LightFixture f = db.lights()[sel];
            if (editLightDialog(f, "Modifica fonte luminosa")) onModify([&db, f, sel] { db.updateLight(sel, f); });
            break;
        }
        case ToolDelete:
            if (!valid) return;
            if (!db.lights()[sel].custom) {
                fl_alert("Le luci di serie non si eliminano: puoi modificarle o ripristinarle.");
                return;
            }
            if (fl_choice("Eliminare \"%s\" dalla libreria?", "Annulla", "Elimina", nullptr,
                          db.lights()[sel].displayName().c_str()) == 1) {
                lightIndex_ = -1;
                onModify([&db, sel] { db.removeLight(sel); });
            }
            break;
        case ToolRestore:
            if (valid && db.lights()[sel].modified) onModify([&db, sel] { db.restoreLight(sel); });
            break;
    }
}

void EquipmentCatalog::action(int tab, int what) {
    if (!onModify) return;
    if (tab == TabLights) {
        lightAction(what);
        return;
    }
    const bool lensesTab = tab == TabLenses;
    auto& db = EquipmentDatabase::edit();
    const int sel = lensesTab ? lenses_->selected() : cameras_->selected();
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

void EquipmentCatalog::updateCatalog() {
    const std::string target = EquipmentDatabase::catalogPath();
    const std::string tmp = target + ".nuovo";
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(target).parent_path(), ec);
    std::string err;
    fl_cursor(FL_CURSOR_WAIT);
    Fl::flush();
    const bool ok = Updater::download(EquipmentDatabase::catalogUrl(), tmp, err);
    fl_cursor(FL_CURSOR_DEFAULT);
    int cams = 0, lenses = 0, lights = 0;
    if (!ok || !EquipmentDatabase::inspectCatalog(tmp, cams, lenses, lights)) {
        std::remove(tmp.c_str());
        fl_alert("Impossibile aggiornare il catalogo.\n%s", ok ? "Il file scaricato non è un catalogo valido." : err.c_str());
        return;
    }
    const auto& db = EquipmentDatabase::instance();
    // Voci nuove rispetto a quelle già presenti (le personalizzate non contano).
    auto builtinCount = [](const auto& v) {
        int n = 0;
        for (const auto& x : v) n += x.custom ? 0 : 1;
        return n;
    };
    const int newCams = cams - builtinCount(db.cameras()), newLenses = lenses - builtinCount(db.lenses()),
              newLights = lights - builtinCount(db.lights());
    std::filesystem::remove(target, ec);
    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        fl_alert("Impossibile salvare il catalogo in\n%s", target.c_str());
        return;
    }
    onModify([] { EquipmentDatabase::edit().reload(); });
    fl_message("Catalogo aggiornato: %d fotocamere, %d obiettivi, %d luci e lampadine (nuove: %d, %d, %d).\n"
               "Le tue voci personalizzate e le tue modifiche restano.",
               cams, lenses, lights, std::max(0, newCams), std::max(0, newLenses), std::max(0, newLights));
}

void EquipmentCatalog::open(int cameraIndex, int lensIndex) {
    cameraIndex_ = cameraIndex;
    lensIndex_ = lensIndex;
    refresh();
    show();
}

void EquipmentCatalog::fillBrands() {
    const auto& db = EquipmentDatabase::instance();
    brand_->clear();
    char buf[96];
    std::snprintf(buf, sizeof buf, "Tutti (%d)", static_cast<int>(db.lights().size()));
    brand_->add(buf);
    int keep = 0, i = 1;
    for (const auto& b : db.lightBrands()) {
        int n = 0;
        for (const auto& l : db.lights()) n += l.brand == b ? 1 : 0;
        std::string item = b;
        for (auto& c : item)
            if (c == '/' || c == '&' || c == '|' || c == '_' || c == '\\') c = ' ';
        brand_->add((item + " (" + std::to_string(n) + ")").c_str());
        if (b == brandName_) keep = i;
        ++i;
    }
    brand_->value(keep);
    if (keep == 0) brandName_.clear();
}

void EquipmentCatalog::refresh() {
    const auto& db = EquipmentDatabase::instance();
    cameraIndex_ = std::clamp(cameraIndex_, 0, static_cast<int>(db.cameras().size()) - 1);
    std::vector<int> all(db.cameras().size());
    for (size_t i = 0; i < all.size(); ++i) all[i] = static_cast<int>(i);
    cameras_->setItems(all, cameraIndex_);
    lenses_->setCameraForLenses(cameraIndex_);
    lenses_->setItems(db.lensesForCamera(cameraIndex_), lensIndex_);
    // Luci, filtrate per produttore.
    fillBrands();
    const auto brands = db.lightBrands();
    std::vector<int> lights;
    for (int i = 0; i < static_cast<int>(db.lights().size()); ++i)
        if (brandName_.empty() || db.lights()[i].brand == brandName_) lights.push_back(i);
    if (lightIndex_ >= static_cast<int>(db.lights().size())) lightIndex_ = -1;
    lights_->setItems(lights, lightIndex_);
    char info[200];
    std::snprintf(info, sizeof info,
                  "%d modelli  \xC2\xB7  %d produttori  \xC2\xB7  clic: applica alla luce selezionata (o aggiungila)  \xC2\xB7  "
                  "doppio clic: modifica",
                  static_cast<int>(lights.size()), static_cast<int>(brands.size()));
    brandInfo_->copy_label(info);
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
    lights_->relayout(lightScroll_->w() - Fl::scrollbar_size());
}

}  // namespace ph
