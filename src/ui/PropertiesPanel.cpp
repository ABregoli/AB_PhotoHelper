// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "PropertiesPanel.h"

#include "ai/SettingsEngine.h"
#include "Theme.h"
#include "core/Equipment.h"
#include "core/Locations.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Color_Chooser.H>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace ph {

std::string menuEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '/' || c == '_' || c == '\\') out += '\\';
        if (c == '&') out += '&';
        out += c;
    }
    return out;
}

namespace {
constexpr int kPad = 10;
constexpr int kFieldH = 24;
constexpr int kLabelH = 18;

template <class W>
W* field(int& yy, int x, int w, const char* label, int h = kFieldH) {
    yy += kLabelH;
    W* widget = new W(x, yy, w, h);
    widget->copy_label(label);
    widget->align(FL_ALIGN_TOP_LEFT);
    widget->labelsize(12);
    yy += h + 8;
    return widget;
}

std::string fmt(const char* f, double v) {
    char buf[96];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}
}  // namespace

PropertiesPanel::PropertiesPanel(int X, int Y, int W, int H, Scene& scene) : Fl_Group(X, Y, W, H), scene_(scene) {
    scroll_ = new Fl_Scroll(X, Y, W, H);
    scroll_->type(Fl_Scroll::VERTICAL);
    scroll_->box(FL_FLAT_BOX);
    scroll_->color(theme::panelBg());
    scroll_->end();
    end();
    resizable(scroll_);
    rebuild();
}

void PropertiesPanel::resize(int X, int Y, int W, int H) {
    const bool widthChanged = W != w();
    Fl_Group::resize(X, Y, W, H);
    if (widthChanged) rebuild();
}

void PropertiesPanel::showElement(int id) {
    elementId_ = id;
    rebuild();
}

// Ricostruisce dopo che il callback in corso è terminato (il widget chiamante viene distrutto).
void PropertiesPanel::rebuildLater() {
    Fl::remove_timeout(rebuildTimer, this);
    Fl::add_timeout(0, rebuildTimer, this);
}

void PropertiesPanel::rebuildTimer(void* self) { static_cast<PropertiesPanel*>(self)->rebuild(); }

void PropertiesPanel::changed() {
    if (onChanged) onChanged();
}

int PropertiesPanel::addSection(const char* title, int yy, int w) {
    auto* b = new Fl_Box(scroll_->x() + kPad, yy, w, 22);
    b->copy_label(title);
    b->labelfont(FL_HELVETICA_BOLD);
    b->labelsize(13);
    b->labelcolor(fl_rgb_color(40, 60, 100));
    b->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    b->box(FL_NO_BOX);
    // Linea d'accento sotto il titolo della sezione.
    auto* line = new Fl_Box(scroll_->x() + kPad, yy + 22, w, 2);
    line->box(FL_FLAT_BOX);
    line->color(fl_color_average(theme::accent(), FL_WHITE, 0.5f));
    return yy + 28;
}

void PropertiesPanel::rebuild() {
    scroll_->clear();
    name_ = nullptr;
    posX_ = posY_ = nullptr;
    angle_ = focal_ = nullptr;
    power_ = nullptr;
    lightPowers_.clear();
    allPower_ = nullptr;
    lens_ = nullptr;
    objW_ = objD_ = nullptr;
    colorBtn_ = nullptr;
    specs_ = list_ = nullptr;
    preview_ = nullptr;
    scroll_->begin();
    const int fw = scroll_->w() - 2 * kPad - Fl::scrollbar_size();
    // Ancora invisibile sul bordo sinistro: Fl_Scroll allinea il contenuto al figlio più a sinistra.
    new Fl_Box(scroll_->x(), scroll_->y(), 1, 1);
    int yy = scroll_->y() + kPad;
    SceneElement* e = scene_.find(elementId_);
    if (!e) elementId_ = 0;
    if (e)
        buildElement(*e, yy, fw);
    else
        buildScene(yy, fw);
    scroll_->end();
    scroll_->scroll_to(0, 0);
    scroll_->redraw();
}

void PropertiesPanel::buildScene(int& yy, int fw) {
    const int x0 = scroll_->x() + kPad;
    yy = addSection("Impostazioni della scena", yy, fw);
    auto* goal = field<Fl_Choice>(yy, x0, fw, "Tipo di scatto");
    for (int g = 0; g <= static_cast<int>(ShootGoal::Video); ++g) goal->add(menuEscape(goalLabel(static_cast<ShootGoal>(g))).c_str());
    goal->value(static_cast<int>(scene_.goal));
    goal->callback(cbGoal, this);

    auto* loc = field<Fl_Choice>(yy, x0, fw, "Ambiente");
    loc->add("Personalizzato (usa Luce ambiente)");
    loc->value(0);
    const auto& presets = locationPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        loc->add(menuEscape(presets[i].label).c_str());
        if (scene_.location == presets[i].id) loc->value(static_cast<int>(i) + 1);
    }
    loc->tooltip("Imposta luce ambiente e temperatura colore tipiche del luogo.\nPer caricare anche gli elementi: File > Nuova scena da ambiente.");
    loc->callback(cbLocation, this);
    if (!scene_.location.empty()) {
        char info[96];
        std::snprintf(info, sizeof info, "Luce ambiente: %.0f lux, %d K", scene_.ambientLuxValue(), scene_.ambientKelvin());
        auto* b = new Fl_Box(x0, yy - 6, fw, 18);
        b->copy_label(info);
        b->labelsize(11);
        b->labelcolor(theme::mutedText());
        b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        yy += 14;
    }

    auto* amb = field<Fl_Choice>(yy, x0, fw, "Luce ambiente");
    for (int a = 0; a <= static_cast<int>(Ambient::Sunny); ++a) amb->add(menuEscape(ambientLabel(static_cast<Ambient>(a))).c_str());
    amb->value(static_cast<int>(scene_.ambient));
    amb->callback(cbAmbient, this);

    auto* fps = field<Fl_Choice>(yy, x0, fw, "Frame rate video");
    fps->add("24 fps|25 fps|30 fps|50 fps|60 fps");
    const int fpsValues[] = {24, 25, 30, 50, 60};
    for (int i = 0; i < 5; ++i)
        if (fpsValues[i] == scene_.videoFps) fps->value(i);
    fps->callback(cbFps, this);

    // Potenza di tutte le luci, senza doverle selezionare una per una.
    bool anyLight = false;
    for (const auto& el : scene_.elements()) anyLight = anyLight || el.info().emitsLight;
    if (anyLight) {
        yy = addSection("Potenza delle luci", yy + 4, fw);
        allPower_ = field<Fl_Value_Slider>(yy, x0, fw, "Tutte le luci (% della potenza attuale)");
        allPower_->type(FL_HOR_NICE_SLIDER);
        allPower_->range(10, 200);
        allPower_->step(5);
        allPower_->value(100);
        allPowerLast_ = 100;
        allPower_->tooltip("Alza o abbassa insieme tutte le luci, mantenendo i rapporti tra loro");
        allPower_->callback(cbLightPower, this);
        for (const auto& el : scene_.elements()) {
            if (!el.info().emitsLight) continue;
            auto* sl = field<Fl_Value_Slider>(yy, x0, fw, "");
            sl->copy_label((el.name + " (%)").c_str());
            sl->type(FL_HOR_NICE_SLIDER);
            sl->range(1, 100);
            sl->step(1);
            sl->value(el.powerPct);
            sl->callback(cbLightPower, this);
            lightPowers_.emplace_back(sl, el.id);
        }
    }

    yy = addSection("Elementi sul piano", yy + 4, fw);
    list_ = new Fl_Browser(x0, yy, fw, 220);
    list_->type(FL_HOLD_BROWSER);
    list_->textsize(12);
    for (const auto& el : scene_.elements())
        list_->add((std::string(el.info().label) + " \xE2\x80\x94 " + el.name).c_str(), reinterpret_cast<void*>(static_cast<intptr_t>(el.id)));
    if (scene_.elements().empty()) list_->add("@i(nessun elemento)");
    list_->callback(cbList, this);
    yy += 230;

    auto* help = new Fl_Box(x0, yy, fw, 90,
                            "Seleziona un elemento sul piano per vederne e modificarne le caratteristiche. "
                            "Il punto di scatto contiene fotocamera e obiettivo.");
    help->align(FL_ALIGN_WRAP | FL_ALIGN_INSIDE | FL_ALIGN_TOP_LEFT);
    help->labelsize(12);
    help->labelcolor(fl_rgb_color(100, 105, 115));
}

void PropertiesPanel::buildElement(SceneElement& e, int& yy, int fw) {
    const int x0 = scroll_->x() + kPad;
    const auto& info = e.info();
    const auto& db = EquipmentDatabase::instance();
    yy = addSection(info.label, yy, fw);

    // Immagine dell'attrezzatura.
    preview_ = new EquipmentPreview(x0, yy, fw, e.kind == ElementKind::ShootPoint ? 150 : 96);
    preview_->setElement(e);
    yy += preview_->h() + 10;
    if (e.kind == ElementKind::ShootPoint) {
        auto* cat = new Fl_Button(x0, yy, fw, 28, "Sfoglia il catalogo illustrato...");
        cat->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<PropertiesPanel*>(d);
            if (self->onOpenCatalog) self->onOpenCatalog();
        }, this);
        yy += 36;
    }
    if (info.emitsLight && e.kind != ElementKind::Window && e.kind != ElementKind::Monitor) {
        auto* cat = new Fl_Button(x0, yy, fw, 28, "Scegli il modello dal catalogo luci...");
        cat->tooltip("Produttori e modelli di illuminatori, flash e lampadine (Ctrl+Maiusc+K)");
        cat->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<PropertiesPanel*>(d);
            if (self->onOpenLightCatalog) self->onOpenLightCatalog();
        }, this);
        yy += 36;
    }

    name_ = field<Fl_Input>(yy, x0, fw, "Nome");
    name_->value(e.name.c_str());
    name_->callback(cbName, this);
    name_->when(FL_WHEN_CHANGED);

    const int half = (fw - 8) / 2;
    int yRow = yy;
    posX_ = field<Fl_Value_Input>(yRow, x0, half, "Posizione X (m)");
    yRow = yy;
    posY_ = field<Fl_Value_Input>(yRow, x0 + half + 8, half, "Posizione Y (m)");
    yy = yRow;
    for (auto* v : {posX_, posY_}) {
        v->step(0.05);
        v->range(-100, 100);
        v->callback(cbPos, this);
    }
    angle_ = field<Fl_Value_Slider>(yy, x0, fw, "Direzione (\xC2\xB0)");
    angle_->type(FL_HOR_NICE_SLIDER);
    angle_->range(0, 359);
    angle_->step(1);
    angle_->callback(cbAngle, this);

    if (info.emitsLight) {
        yy = addSection("Luce", yy + 4, fw);
        auto* power = power_ = field<Fl_Value_Slider>(yy, x0, fw, "Potenza (%)");
        power->type(FL_HOR_NICE_SLIDER);
        power->range(1, 100);
        power->step(1);
        power->value(e.powerPct);
        power->callback(cbPower, this);
        power->tooltip("Anche sul piano: Alt+rotellina o i tasti + e - sulla luce selezionata");
        auto* k = field<Fl_Value_Slider>(yy, x0, fw, "Temperatura colore (K)");
        k->type(FL_HOR_NICE_SLIDER);
        k->range(2000, 8000);
        k->step(100);
        k->value(e.colorTempK);
        k->callback(cbKelvin, this);
        auto* out = field<Fl_Value_Input>(yy, x0, fw, info.isFlash ? "Numero guida (ISO 100, m)" : "Illuminamento a 1 m, piena potenza (lux)");
        out->value(info.isFlash ? e.guideNumber : e.outputLux1m);
        out->range(1, 100000);
        out->step(1);
        out->callback(cbOutput, this);
    }
    if (info.category == ElementCategory::Subject) {
        yy = addSection("Soggetto", yy + 4, fw);
        auto* depth = field<Fl_Value_Input>(yy, x0, fw, "Profondità da tenere a fuoco (m)");
        depth->range(0.01, 20);
        depth->step(0.05);
        depth->value(e.subjectDepthM);
        depth->callback(cbDepth, this);
        auto* motion = field<Fl_Choice>(yy, x0, fw, "Movimento");
        for (int m = 0; m <= static_cast<int>(Motion::VeryFast); ++m) motion->add(menuEscape(motionLabel(static_cast<Motion>(m))).c_str());
        motion->value(static_cast<int>(e.motion));
        motion->callback(cbMotion, this);
    }
    if (e.kind == ElementKind::ShootPoint) {
        yy = addSection("Fotocamera e obiettivo", yy + 4, fw);
        auto* cam = field<Fl_Choice>(yy, x0, fw, "Fotocamera");
        for (const auto& c : db.cameras()) {
            char price[32];
            std::snprintf(price, sizeof price, "  (~%d \xE2\x82\xAC)", c.priceEur);
            cam->add(menuEscape(c.displayName() + price).c_str());
        }
        cam->value(e.cameraIndex);
        cam->callback(cbCamera, this);
        lens_ = field<Fl_Choice>(yy, x0, fw, "Obiettivo (compatibile)");
        const auto compatible = db.lensesForCamera(e.cameraIndex);
        for (size_t i = 0; i < compatible.size(); ++i) {
            lens_->add(menuEscape(db.lenses()[compatible[i]].name).c_str());
            if (compatible[i] == e.lensIndex) lens_->value(static_cast<int>(i));
        }
        lens_->callback(cbLens, this);
        const Lens& lens = db.lenses()[e.lensIndex];
        focal_ = field<Fl_Value_Slider>(yy, x0, fw, lens.isPrime() ? "Focale (mm, ottica fissa)" : "Focale (mm)");
        focal_->type(FL_HOR_NICE_SLIDER);
        focal_->range(lens.focalMin, std::max(lens.focalMin + 0.1, lens.focalMax));
        focal_->step(1);
        focal_->value(e.focalMm);
        focal_->callback(cbFocal, this);
        if (lens.isPrime()) focal_->deactivate();
        auto* tripod = new Fl_Check_Button(x0, yy, fw, kFieldH, "Su treppiede");
        tripod->value(e.tripod ? 1 : 0);
        tripod->callback(cbTripod, this);
        yy += kFieldH + 8;
    }

    if (e.kind == ElementKind::MusicStand || e.kind == ElementKind::CustomObject) {
        const bool custom = e.kind == ElementKind::CustomObject;
        yy = addSection(custom ? "Oggetto personalizzato" : "Leggio", yy + 4, fw);
        if (custom) {
            auto* shape = field<Fl_Choice>(yy, x0, fw, "Forma");
            shape->add("Parallelepipedo");
            shape->add("Cilindro");
            shape->value(e.shape == 1 ? 1 : 0);
            shape->callback(cbShape, this);
            const char* labels[] = {"Larghezza (m)", "Profondit\xC3\xA0 (m)"};
            double* vals[] = {&e.objWidthM, &e.objDepthM};
            for (int i = 0; i < 2; ++i) {
                auto* v = field<Fl_Value_Input>(yy, x0, fw, labels[i]);
                v->range(0.02, 20);
                v->step(0.01);
                v->value(*vals[i]);
                v->callback(cbObjSize, this);
                (i == 0 ? objW_ : objD_) = v;
            }
        }
        auto* hgt = field<Fl_Value_Input>(yy, x0, fw, custom ? "Altezza (m)" : "Altezza del leggio (m)");
        hgt->range(custom ? 0.02 : 0.6, custom ? 10 : 1.6);
        hgt->step(0.01);
        hgt->value(e.objHeightM);
        hgt->callback(cbObjSize, this);
        if (custom) {
            colorBtn_ = new Fl_Button(x0, yy, fw, 26, "Colore dell'oggetto...");
            colorBtn_->color(fl_rgb_color(static_cast<uchar>((e.objColor >> 16) & 255), static_cast<uchar>((e.objColor >> 8) & 255),
                                          static_cast<uchar>(e.objColor & 255)));
            const unsigned lum = ((e.objColor >> 16) & 255) * 3 + ((e.objColor >> 8) & 255) * 6 + (e.objColor & 255);
            colorBtn_->labelcolor(lum > 1300 ? FL_BLACK : FL_WHITE);
            colorBtn_->callback(cbObjColor, this);
            yy += 34;
        }
    }

    yy = addSection("Caratteristiche", yy + 4, fw);
    specs_ = new Fl_Browser(x0, yy, fw, e.kind == ElementKind::ShootPoint ? 330 : 150);
    specs_->textsize(12);
    specs_->has_scrollbar(Fl_Browser_::VERTICAL);
    specs_->column_char('\t');
    static int widths[] = {0, 0};
    widths[0] = fw / 2;
    specs_->column_widths(widths);
    yy += specs_->h() + 10;
    fillCharacteristics(e);

    auto* del = new Fl_Button(x0, yy, fw, 28, "Elimina elemento");
    del->callback(cbDelete, this);
    del->color(fl_rgb_color(246, 214, 214));
    del->labelcolor(fl_rgb_color(150, 40, 40));
    yy += 40;
    refreshValues();
}

void PropertiesPanel::fillCharacteristics(const SceneElement& e) {
    if (!specs_) return;
    specs_->clear();
    const auto& info = e.info();
    auto row = [&](const std::string& k, const std::string& v) { specs_->add((k + "\t" + v).c_str()); };
    row("Categoria", categoryLabel(info.category));
    row("Descrizione", info.description);
    row("Ingombro", fmt("%.2f m", e.widthM()) + " x " + fmt("%.2f m", e.depthM()));
    if (e.kind == ElementKind::MusicStand || e.kind == ElementKind::CustomObject) {
        row("Altezza", fmt("%.2f m", e.objHeightM));
        if (e.kind == ElementKind::CustomObject) row("Forma", e.shape == 1 ? "Cilindro" : "Parallelepipedo");
    }
    if (info.emitsLight) {
        row("Modello", e.fixture.empty() ? std::string("generico") : e.fixture);
        if (const int fi = e.fixture.empty() ? -1 : EquipmentDatabase::instance().findLight(e.fixture); fi >= 0) {
            const LightFixture& f = EquipmentDatabase::instance().lights()[fi];
            if (f.cri > 0) row("CRI", std::to_string(f.cri));
            if (f.kelvinMin > 0 && f.kelvinMax > f.kelvinMin)
                row("Regolabile", std::to_string(f.kelvinMin) + "-" + std::to_string(f.kelvinMax) + " K");
        }
        row("Tipo di luce", info.isFlash ? "Flash (lampo)" : info.commercial ? "Luce commerciale (continua)" : "Continua");
        if (info.omnidirectional) row("Emissione", "In tutte le direzioni");
        if (info.isFlash)
            row("Numero guida", fmt("%.0f (ISO 100, m)", e.guideNumber));
        else
            row("Lux a 1 m", fmt("%.0f lux", e.outputLux1m));
        row("Potenza", fmt("%.0f %%", e.powerPct));
        row("Temperatura", fmt("%.0f K", e.colorTempK));
    }
    if (e.kind == ElementKind::ShootPoint) {
        const auto& db = EquipmentDatabase::instance();
        const Camera& c = db.cameras()[e.cameraIndex];
        const Lens& l = db.lenses()[e.lensIndex];
        specs_->add("@b@.FOTOCAMERA");
        row("Modello", c.displayName());
        row("Innesto", mountName(c.mount));
        row("Sensore", c.sensorFormat + fmt(" (%.1f", c.sensorWidthMm) + fmt(" x %.1f mm)", c.sensorHeightMm));
        row("Fattore di crop", fmt("%.2fx", c.cropFactor()));
        row("Risoluzione", fmt("%.1f MP", c.megapixels));
        row("Pixel pitch", fmt("%.2f \xC2\xB5m", c.pixelPitchUm()));
        row("ISO", std::to_string(c.baseIso) + " - " + std::to_string(c.maxIso));
        row("ISO pulito fino a", std::to_string(c.usableIso));
        row("Stabilizzazione", c.ibis ? fmt("IBIS %.1f stop", c.ibisStops) : "No");
        row("Tempo minimo", SettingsEngine::formatShutter(c.maxShutter));
        row("Sincro flash", SettingsEngine::formatShutter(c.flashSync));
        row("Video", c.video);
        row("Prezzo indicativo", std::to_string(c.priceEur) + " \xE2\x82\xAC");
        specs_->add("@b@.OBIETTIVO");
        row("Modello", l.name);
        row("Focale", l.isPrime() ? fmt("%.0f mm", l.focalMin) : fmt("%.0f", l.focalMin) + fmt("-%.0f mm", l.focalMax));
        row("Equivalente 35 mm", fmt("%.0f mm", e.focalMm * c.cropFactor()));
        row("Apertura massima", l.isPrime() ? SettingsEngine::formatAperture(l.apertureWide)
                                            : SettingsEngine::formatAperture(l.apertureWide) + " - " + SettingsEngine::formatAperture(l.apertureTele));
        row("Apertura minima", SettingsEngine::formatAperture(l.apertureMin));
        row("Stabilizzato", l.stabilized ? fmt("S\xC3\xAC, %.1f stop", l.isStops) : "No");
        row("Distanza minima", fmt("%.2f m", l.minFocusM));
        row("Campo visivo orizz.", fmt("%.1f\xC2\xB0", SettingsEngine::horizontalFov(e.focalMm, c.sensorWidthMm)));
        row("Prezzo indicativo", std::to_string(l.priceEur) + " \xE2\x82\xAC");
    }
    if (info.category == ElementCategory::Subject) {
        row("Profondità", fmt("%.2f m", e.subjectDepthM));
        row("Movimento", motionLabel(e.motion));
    }
}

void PropertiesPanel::refreshValues() {
    const SceneElement* e = scene_.find(elementId_);
    if (!e) return;
    if (posX_) posX_->value(std::round(e->x * 100) / 100);
    if (posY_) posY_->value(std::round(e->y * 100) / 100);
    if (angle_) angle_->value(std::fmod(e->angleDeg + 360.0, 360.0));
    if (power_) power_->value(e->powerPct);
}

// ------------------------------------------------------------------ callback

#define SELF static_cast<PropertiesPanel*>(data)
#define ELEM SELF->scene_.find(SELF->elementId_)

void PropertiesPanel::cbName(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) e->name = static_cast<Fl_Input*>(w)->value();
    SELF->changed();
}
void PropertiesPanel::cbPos(Fl_Widget*, void* data) {
    if (auto* e = ELEM) {
        e->x = SELF->posX_->value();
        e->y = SELF->posY_->value();
    }
    SELF->changed();
}
void PropertiesPanel::cbAngle(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) e->angleDeg = static_cast<Fl_Valuator*>(w)->value();
    SELF->changed();
}
void PropertiesPanel::cbPower(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) e->powerPct = static_cast<Fl_Valuator*>(w)->value();
    SELF->fillCharacteristics(*ELEM);
    SELF->changed();
}
void PropertiesPanel::cbLightPower(Fl_Widget* w, void* data) {
    auto* self = SELF;
    if (w == self->allPower_) {
        // Scala relativa all'ultima posizione del cursore, così si può muovere avanti e indietro.
        const double now = self->allPower_->value();
        const double f = now / std::max(1.0, self->allPowerLast_);
        self->allPowerLast_ = now;
        for (auto& [sl, id] : self->lightPowers_)
            if (SceneElement* e = self->scene_.find(id)) {
                e->powerPct = std::clamp(e->powerPct * f, 1.0, 100.0);
                sl->value(std::round(e->powerPct));
            }
    } else {
        for (auto& [sl, id] : self->lightPowers_)
            if (sl == w)
                if (SceneElement* e = self->scene_.find(id)) e->powerPct = sl->value();
    }
    self->changed();
}
void PropertiesPanel::cbKelvin(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) e->colorTempK = static_cast<int>(static_cast<Fl_Valuator*>(w)->value());
    SELF->fillCharacteristics(*ELEM);
    SELF->changed();
}
void PropertiesPanel::cbOutput(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) {
        const double v = static_cast<Fl_Valuator*>(w)->value();
        if (e->info().isFlash)
            e->guideNumber = v;
        else
            e->outputLux1m = v;
        SELF->fillCharacteristics(*e);
    }
    SELF->changed();
}
void PropertiesPanel::cbDepth(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) e->subjectDepthM = static_cast<Fl_Valuator*>(w)->value();
    SELF->changed();
}
void PropertiesPanel::cbMotion(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) e->motion = static_cast<Motion>(static_cast<Fl_Choice*>(w)->value());
    SELF->changed();
}
void PropertiesPanel::cbCamera(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) {
        const auto& db = EquipmentDatabase::instance();
        e->cameraIndex = static_cast<Fl_Choice*>(w)->value();
        const auto compatible = db.lensesForCamera(e->cameraIndex);
        bool ok = false;
        for (int li : compatible) ok = ok || li == e->lensIndex;
        if (!ok && !compatible.empty()) {
            e->lensIndex = compatible.front();
            e->focalMm = db.lenses()[e->lensIndex].focalMin;
        }
    }
    SELF->changed();
    SELF->rebuildLater();
}
void PropertiesPanel::cbLens(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) {
        const auto& db = EquipmentDatabase::instance();
        const auto compatible = db.lensesForCamera(e->cameraIndex);
        const int idx = static_cast<Fl_Choice*>(w)->value();
        if (idx >= 0 && idx < static_cast<int>(compatible.size())) {
            e->lensIndex = compatible[idx];
            const Lens& l = db.lenses()[e->lensIndex];
            e->focalMm = std::min(std::max(e->focalMm, l.focalMin), std::max(l.focalMin, l.focalMax));
        }
    }
    SELF->changed();
    SELF->rebuildLater();
}
void PropertiesPanel::cbFocal(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) {
        e->focalMm = static_cast<Fl_Valuator*>(w)->value();
        if (SELF->preview_) SELF->preview_->setElement(*e);
    }
    SELF->fillCharacteristics(*ELEM);
    SELF->changed();
}
void PropertiesPanel::cbTripod(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) e->tripod = static_cast<Fl_Check_Button*>(w)->value() != 0;
    SELF->changed();
}
void PropertiesPanel::cbGoal(Fl_Widget* w, void* data) {
    SELF->scene_.goal = static_cast<ShootGoal>(static_cast<Fl_Choice*>(w)->value());
    SELF->changed();
}
void PropertiesPanel::cbLocation(Fl_Widget* w, void* data) {
    const int i = static_cast<Fl_Choice*>(w)->value();
    const auto& presets = locationPresets();
    if (i <= 0) {
        SELF->scene_.location.clear();
        SELF->scene_.ambientLuxOverride = -1;
        SELF->scene_.ambientKOverride = 0;
    } else if (i - 1 < static_cast<int>(presets.size())) {
        applyLocationLight(SELF->scene_, presets[i - 1]);
    }
    SELF->changed();
    SELF->rebuildLater();
}
void PropertiesPanel::cbAmbient(Fl_Widget* w, void* data) {
    SELF->scene_.ambient = static_cast<Ambient>(static_cast<Fl_Choice*>(w)->value());
    SELF->scene_.location.clear();
    SELF->scene_.ambientLuxOverride = -1;
    SELF->scene_.ambientKOverride = 0;
    SELF->rebuildLater();
    SELF->changed();
}
void PropertiesPanel::cbFps(Fl_Widget* w, void* data) {
    const int fpsValues[] = {24, 25, 30, 50, 60};
    const int i = static_cast<Fl_Choice*>(w)->value();
    if (i >= 0 && i < 5) SELF->scene_.videoFps = fpsValues[i];
    SELF->changed();
}
void PropertiesPanel::cbList(Fl_Widget* w, void* data) {
    auto* b = static_cast<Fl_Browser*>(w);
    const int line = b->value();
    if (line <= 0) return;
    const int id = static_cast<int>(reinterpret_cast<intptr_t>(b->data(line)));
    if (id && SELF->onSelect) {
        // Rimanda la selezione: il callback ricostruisce il pannello che contiene questo browser.
        static int pending;
        pending = id;
        Fl::add_timeout(0, [](void* d) {
            auto* self = static_cast<PropertiesPanel*>(d);
            if (self->onSelect) self->onSelect(pending);
        }, data);
    }
}
void PropertiesPanel::cbShape(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) {
        e->shape = static_cast<Fl_Choice*>(w)->value();
        SELF->fillCharacteristics(*e);
    }
    SELF->changed();
}
void PropertiesPanel::cbObjSize(Fl_Widget* w, void* data) {
    if (auto* e = ELEM) {
        const double v = static_cast<Fl_Valuator*>(w)->value();
        if (w == SELF->objW_)
            e->objWidthM = std::clamp(v, 0.02, 20.0);
        else if (w == SELF->objD_)
            e->objDepthM = std::clamp(v, 0.02, 20.0);
        else
            e->objHeightM = std::clamp(v, 0.02, 10.0);
        SELF->changed();
        SELF->fillCharacteristics(*e);
    }
}
void PropertiesPanel::cbObjColor(Fl_Widget* w, void* data) {
    auto* e = ELEM;
    if (!e) return;
    uchar r = (e->objColor >> 16) & 255, g = (e->objColor >> 8) & 255, b = e->objColor & 255;
    if (!fl_color_chooser("Colore dell'oggetto", r, g, b)) return;
    e->objColor = (static_cast<unsigned>(r) << 16) | (static_cast<unsigned>(g) << 8) | b;
    w->color(fl_rgb_color(r, g, b));
    w->labelcolor(r * 3 + g * 6 + b > 1300 ? FL_BLACK : FL_WHITE);
    w->redraw();
    SELF->changed();
}
void PropertiesPanel::cbDelete(Fl_Widget*, void* data) {
    Fl::add_timeout(0, [](void* d) {
        auto* self = static_cast<PropertiesPanel*>(d);
        if (self->onDelete && self->elementId_) self->onDelete(self->elementId_);
    }, data);
}

#undef SELF
#undef ELEM

}  // namespace ph
