// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "LibraryEditor.h"

#include "ImageCache.h"
#include "Icons.h"
#include "PropertiesPanel.h"  // menuEscape
#include "Theme.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Value_Input.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ph {

namespace {

constexpr int kLabelW = 170;
constexpr int kFieldW = 200;
constexpr int kRowH = 30;

// Anteprima della foto (o dell'illustrazione se non c'è una foto).
class PhotoBox : public Fl_Widget {
public:
    PhotoBox(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
    std::string path;
    std::function<void(int, int, int, int)> fallback;
    void draw() override {
        theme::roundedRect(x(), y(), w(), h(), 10, FL_WHITE);
        theme::roundedFrame(x(), y(), w(), h(), 10, fl_rgb_color(205, 210, 220));
        if (Fl_RGB_Image* img = images::photo(path, w() - 12, h() - 12, FL_WHITE)) {
            img->draw(x() + 6, y() + 6);
        } else {
            if (!path.empty()) {
                fl_color(fl_rgb_color(170, 60, 60));
                fl_font(FL_HELVETICA, 12);
                fl_draw("Foto non leggibile", x(), y(), w(), 20, FL_ALIGN_CENTER);
            }
            if (fallback) fallback(x() + 8, y() + 8, w() - 16, h() - 16);
        }
        fl_color(fl_rgb_color(120, 126, 138));
        fl_font(FL_HELVETICA, 11);
        fl_draw(path.empty() ? "Illustrazione automatica" : "Foto personalizzata", x(), y() + h() - 18, w(), 16,
                FL_ALIGN_CENTER);
    }
};

struct Form {
    Fl_Double_Window* win = nullptr;
    int y = 16;
    bool saved = false;
    PhotoBox* photo = nullptr;
    std::string photoSource;  // file scelto (da copiare al salvataggio)

    template <class W>
    W* add(const char* label) {
        auto* w = new W(16 + kLabelW, y, kFieldW, kRowH - 6);
        w->copy_label(label);
        w->align(FL_ALIGN_LEFT);
        w->labelsize(13);
        y += kRowH;
        return w;
    }
    Fl_Value_Input* number(const char* label, double v, double lo, double hi, double step) {
        auto* w = add<Fl_Value_Input>(label);
        w->range(lo, hi);
        w->step(step);
        w->value(v);
        return w;
    }
    Fl_Choice* mountChoice(Mount m) {
        auto* c = add<Fl_Choice>("Innesto");
        for (int i = 0; i < kMountCount; ++i) c->add(menuEscape(mountName(static_cast<Mount>(i))).c_str());
        c->value(static_cast<int>(m));
        return c;
    }
};

void buildPhotoPanel(Form& f, const std::string& currentPhoto, int top, int height) {
    const int px = 16 + kLabelW + kFieldW + 24;
    f.photo = new PhotoBox(px, top, 300, height - 80);
    f.photo->path = currentPhoto;
    auto* choose = new Fl_Button(px, top + height - 70, 146, 30, "Scegli foto...");
    auto* remove = new Fl_Button(px + 154, top + height - 70, 146, 30, "Rimuovi foto");
    auto* hint = new Fl_Box(px, top + height - 36, 300, 30, "PNG, JPEG, BMP o GIF: viene copiata nella libreria.");
    hint->labelsize(11);
    hint->labelcolor(theme::mutedText());
    hint->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
    choose->callback([](Fl_Widget*, void* d) {
        auto* form = static_cast<Form*>(d);
        Fl_Native_File_Chooser fc;
        fc.title("Scegli una foto");
        fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
        fc.filter("Immagini\t*.{png,jpg,jpeg,bmp,gif,PNG,JPG,JPEG,BMP,GIF}");
        if (fc.show() != 0) return;
        form->photoSource = fc.filename();
        form->photo->path = form->photoSource;
        form->photo->redraw();
    }, &f);
    remove->callback([](Fl_Widget*, void* d) {
        auto* form = static_cast<Form*>(d);
        form->photoSource.clear();
        form->photo->path.clear();
        form->photo->redraw();
    }, &f);
}

void addButtons(Form& f, int width) {
    f.y += 10;
    auto* cancel = new Fl_Button(width - 236, f.y, 106, 32, "Annulla");
    auto* save = new Fl_Return_Button(width - 122, f.y, 106, 32, "Salva");
    save->color(theme::accent());
    save->labelcolor(FL_WHITE);
    cancel->callback([](Fl_Widget* w, void*) { w->window()->hide(); });
    save->callback([](Fl_Widget* w, void* d) {
        static_cast<Form*>(d)->saved = true;
        w->window()->hide();
    }, &f);
    f.y += 48;
}

bool runModal(Form& f) {
    f.win->end();
    f.win->size(f.win->w(), f.y);
    f.win->set_modal();
    f.win->show();
    while (f.win->shown()) Fl::wait();
    return f.saved;
}

// Restituisce il percorso definitivo della foto (copiandola nella libreria se è nuova).
bool finalizePhoto(Form& f, std::string& photoPath, const std::string& baseName) {
    if (f.photo->path.empty()) {
        photoPath.clear();
        return true;
    }
    if (f.photoSource.empty()) return true;  // invariata
    std::string error;
    const std::string dest = EquipmentDatabase::importPhoto(f.photoSource, baseName, &error);
    if (dest.empty()) {
        fl_alert("Impossibile salvare la foto: %s", error.c_str());
        return false;
    }
    photoPath = dest;
    return true;
}

double denominator(double seconds) { return seconds > 0 ? std::round(1.0 / seconds) : 4000; }

}  // namespace

bool editCameraDialog(Camera& c, const char* title) {
    Form f;
    f.win = new Fl_Double_Window(16 + kLabelW + kFieldW + 24 + 300 + 16, 600, title);
    f.win->color(theme::panelBg());
    const int top = f.y;
    auto* brand = f.add<Fl_Input>("Marca");
    brand->value(c.brand.c_str());
    auto* model = f.add<Fl_Input>("Modello");
    model->value(c.model.c_str());
    auto* mount = f.mountChoice(c.mount);
    auto* format = f.add<Fl_Choice>("Formato sensore");
    const char* formats[] = {"APS-C", "Full Frame", "MFT", "1 pollice", "Medio formato"};
    const double dims[][2] = {{23.5, 15.6}, {35.9, 23.9}, {17.3, 13.0}, {13.2, 8.8}, {43.8, 32.9}};
    for (auto* name : formats) format->add(name);
    format->value(0);
    for (int i = 0; i < 5; ++i)
        if (c.sensorFormat == formats[i]) format->value(i);
    auto* sw = f.number("Larghezza sensore (mm)", c.sensorWidthMm, 5, 60, 0.1);
    auto* sh = f.number("Altezza sensore (mm)", c.sensorHeightMm, 4, 50, 0.1);
    struct FormatCtx {
        Fl_Value_Input *sw, *sh;
        const double (*dims)[2];
    } fctx{sw, sh, dims};
    format->callback([](Fl_Widget* w, void* d) {
        auto* ctx = static_cast<FormatCtx*>(d);
        const int i = static_cast<Fl_Choice*>(w)->value();
        ctx->sw->value(ctx->dims[i][0]);
        ctx->sh->value(ctx->dims[i][1]);
    }, &fctx);
    auto* mp = f.number("Megapixel", c.megapixels, 1, 200, 0.1);
    auto* baseIso = f.number("ISO base", c.baseIso, 50, 800, 1);
    auto* maxIso = f.number("ISO massimo", c.maxIso, 400, 409600, 100);
    auto* usable = f.number("ISO pulito fino a", c.usableIso, 200, 409600, 100);
    auto* ibis = f.add<Fl_Check_Button>("Stabilizzazione sul sensore");
    ibis->align(FL_ALIGN_LEFT);
    ibis->value(c.ibis ? 1 : 0);
    auto* ibisStops = f.number("Stop di stabilizzazione", c.ibisStops, 0, 8, 0.5);
    auto* maxShutter = f.number("Tempo minimo  1/", denominator(c.maxShutter), 1000, 32000, 1);
    auto* sync = f.number("Sincro flash  1/", denominator(c.flashSync), 30, 500, 1);
    auto* video = f.add<Fl_Input>("Video");
    video->value(c.video.c_str());
    auto* price = f.number("Prezzo indicativo (\xE2\x82\xAC)", c.priceEur, 0, 20000, 1);
    buildPhotoPanel(f, c.photoPath, top, f.y - top);
    const Camera preview = c;
    f.photo->fallback = [preview](int x, int y, int w, int h) {
        const auto& db = EquipmentDatabase::instance();
        for (const auto& l : db.lenses())
            if (l.mount == preview.mount) {
                drawCameraWithLens(preview, l, l.focalMin, x, y, w, h - 16);
                return;
            }
    };
    addButtons(f, f.win->w());

    while (runModal(f)) {
        if (!*brand->value() || !*model->value()) {
            fl_alert("Inserisci marca e modello.");
            f.saved = false;
            continue;
        }
        Camera n = c;
        n.brand = brand->value();
        n.model = model->value();
        n.mount = static_cast<Mount>(mount->value());
        n.sensorFormat = formats[std::max(0, format->value())];
        n.sensorWidthMm = sw->value();
        n.sensorHeightMm = sh->value();
        n.megapixels = mp->value();
        n.baseIso = static_cast<int>(baseIso->value());
        n.maxIso = static_cast<int>(std::max(maxIso->value(), baseIso->value()));
        n.usableIso = static_cast<int>(std::min(usable->value(), static_cast<double>(n.maxIso)));
        n.ibis = ibis->value() != 0;
        n.ibisStops = n.ibis ? ibisStops->value() : 0;
        n.maxShutter = 1.0 / std::max(1.0, maxShutter->value());
        n.flashSync = 1.0 / std::max(1.0, sync->value());
        n.video = video->value();
        n.priceEur = static_cast<int>(price->value());
        if (!finalizePhoto(f, n.photoPath, n.displayName())) {
            f.saved = false;
            continue;
        }
        c = n;
        delete f.win;
        return true;
    }
    delete f.win;
    return false;
}

bool editLensDialog(Lens& l, const char* title) {
    Form f;
    f.win = new Fl_Double_Window(16 + kLabelW + kFieldW + 24 + 300 + 16, 500, title);
    f.win->color(theme::panelBg());
    const int top = f.y;
    auto* name = f.add<Fl_Input>("Nome");
    name->value(l.name.c_str());
    auto* mount = f.mountChoice(l.mount);
    auto* fmin = f.number("Focale minima (mm)", l.focalMin, 4, 1200, 1);
    auto* fmax = f.number("Focale massima (mm)", l.focalMax, 4, 1200, 1);
    auto* aw = f.number("Apertura max a focale min  f/", l.apertureWide, 0.95, 16, 0.1);
    auto* at = f.number("Apertura max a focale max  f/", l.apertureTele, 0.95, 16, 0.1);
    auto* amin = f.number("Diaframma più chiuso  f/", l.apertureMin, 8, 64, 1);
    auto* stab = f.add<Fl_Check_Button>("Stabilizzato");
    stab->align(FL_ALIGN_LEFT);
    stab->value(l.stabilized ? 1 : 0);
    auto* stops = f.number("Stop di stabilizzazione", l.isStops, 0, 8, 0.5);
    auto* mfd = f.number("Distanza minima di fuoco (m)", l.minFocusM, 0.05, 10, 0.01);
    auto* price = f.number("Prezzo indicativo (\xE2\x82\xAC)", l.priceEur, 0, 20000, 1);
    f.y = std::max(f.y, top + 360);
    buildPhotoPanel(f, l.photoPath, top, f.y - top);
    const Lens preview = l;
    f.photo->fallback = [preview](int x, int y, int w, int h) {
        const auto& db = EquipmentDatabase::instance();
        for (const auto& c : db.cameras())
            if (c.mount == preview.mount) {
                drawCameraWithLens(c, preview, preview.focalMin, x, y, w, h - 16);
                return;
            }
    };
    addButtons(f, f.win->w());

    while (runModal(f)) {
        if (!*name->value()) {
            fl_alert("Inserisci il nome dell'obiettivo.");
            f.saved = false;
            continue;
        }
        Lens n = l;
        n.name = name->value();
        n.mount = static_cast<Mount>(mount->value());
        n.focalMin = fmin->value();
        n.focalMax = std::max(fmax->value(), fmin->value());
        n.apertureWide = aw->value();
        n.apertureTele = std::max(at->value(), aw->value());
        n.apertureMin = std::max(amin->value(), n.apertureTele);
        n.stabilized = stab->value() != 0;
        n.isStops = n.stabilized ? stops->value() : 0;
        n.minFocusM = mfd->value();
        n.priceEur = static_cast<int>(price->value());
        if (!finalizePhoto(f, n.photoPath, n.name)) {
            f.saved = false;
            continue;
        }
        l = n;
        delete f.win;
        return true;
    }
    delete f.win;
    return false;
}

bool editLightDialog(LightFixture& l, const char* title) {
    Form f;
    f.win = new Fl_Double_Window(16 + kLabelW + kFieldW + 24 + 300 + 16, 560, title);
    f.win->color(theme::panelBg());
    const int top = f.y;
    auto* brand = f.add<Fl_Input>("Produttore");
    brand->value(l.brand.c_str());
    // Produttori già presenti, per non doverli riscrivere.
    auto* known = f.add<Fl_Choice>("Produttori noti");
    known->add("(scegli per copiare il nome)");
    const auto brands = EquipmentDatabase::instance().lightBrands();
    for (const auto& b : brands) known->add(menuEscape(b).c_str());
    known->value(0);
    struct BrandCtx {
        Fl_Input* input;
        std::vector<std::string> brands;
    } bctx{brand, brands};
    known->callback([](Fl_Widget* w, void* d) {
        auto* ctx = static_cast<BrandCtx*>(d);
        const int v = static_cast<Fl_Choice*>(w)->value();
        if (v > 0 && v <= static_cast<int>(ctx->brands.size())) ctx->input->value(ctx->brands[v - 1].c_str());
    }, &bctx);
    auto* model = f.add<Fl_Input>("Modello");
    model->value(l.model.c_str());
    auto* kind = f.add<Fl_Choice>("Tipo sul piano");
    std::vector<const ElementKindInfo*> kinds;
    for (int k = 0; k < static_cast<int>(ElementKind::Count); ++k) {
        const ElementKindInfo& info = kindInfo(static_cast<ElementKind>(k));
        if (!info.emitsLight || info.kind == ElementKind::Window || info.kind == ElementKind::Monitor) continue;
        kinds.push_back(&info);
        kind->add(menuEscape(info.label).c_str());
        if (l.kindId == info.id) kind->value(static_cast<int>(kinds.size()) - 1);
    }
    if (kind->value() < 0) kind->value(0);
    auto* power = f.number("Potenza (W)", l.powerW, 0, 5000, 1);
    auto* lux = f.number("Lux a 1 m (luci continue)", l.outputLux1m, 0, 200000, 10);
    lux->tooltip("Illuminamento a 1 m alla massima potenza, con il modificatore tipico.\n"
                 "Lampadine nude: flusso in lumen diviso 12,6.");
    auto* gn = f.number("Numero guida (flash, ISO 100)", l.guideNumber, 0, 200, 1);
    auto* k = f.number("Temperatura colore (K)", l.kelvin, 1500, 10000, 50);
    auto* kmin = f.number("Regolabile da (K, 0 = fissa)", l.kelvinMin, 0, 10000, 50);
    auto* kmax = f.number("Regolabile fino a (K)", l.kelvinMax, 0, 10000, 50);
    auto* cri = f.number("CRI (resa cromatica)", l.cri, 0, 100, 1);
    auto* price = f.number("Prezzo indicativo (\xE2\x82\xAC)", l.priceEur, 0, 20000, 1);
    auto* notes = f.add<Fl_Input>("Note");
    notes->value(l.notes.c_str());
    buildPhotoPanel(f, l.photoPath, top, f.y - top);
    struct IconCtx {
        Fl_Choice* kind;
        std::vector<const ElementKindInfo*> kinds;
    };
    auto ictx = std::make_shared<IconCtx>(IconCtx{kind, kinds});
    f.photo->fallback = [ictx](int x, int y, int w, int h) {
        const int v = std::max(0, ictx->kind->value());
        const int s = std::min(w, h - 16);
        drawKindIcon(ictx->kinds[v]->kind, x + (w - s) / 2, y, s, s);
    };
    kind->callback([](Fl_Widget*, void* d) { static_cast<Form*>(d)->photo->redraw(); }, &f);
    addButtons(f, f.win->w());

    while (runModal(f)) {
        if (!*brand->value() || !*model->value()) {
            fl_alert("Inserisci produttore e modello.");
            f.saved = false;
            continue;
        }
        LightFixture n = l;
        n.brand = brand->value();
        n.model = model->value();
        n.kindId = kinds[std::max(0, kind->value())]->id;
        n.powerW = power->value();
        n.outputLux1m = lux->value();
        n.guideNumber = gn->value();
        if (n.isFlash() ? n.guideNumber <= 0 : n.outputLux1m <= 0) {
            fl_alert(n.isFlash() ? "Per un flash serve il numero guida." : "Per una luce continua servono i lux a 1 m.");
            f.saved = false;
            continue;
        }
        n.kelvin = static_cast<int>(k->value());
        n.kelvinMin = static_cast<int>(kmin->value());
        n.kelvinMax = static_cast<int>(std::max(kmax->value(), kmin->value()));
        n.cri = static_cast<int>(cri->value());
        n.priceEur = static_cast<int>(price->value());
        n.notes = notes->value();
        if (!finalizePhoto(f, n.photoPath, n.displayName())) {
            f.saved = false;
            continue;
        }
        l = n;
        delete f.win;
        return true;
    }
    delete f.win;
    return false;
}

}  // namespace ph
