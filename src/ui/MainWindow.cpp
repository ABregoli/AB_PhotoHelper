// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "MainWindow.h"

#include "DockPanel.h"
#include "EquipmentCatalog.h"
#include "Theme.h"
#include "ai/ComputeBackend.h"
#include "core/Locations.h"
#include "core/Preferences.h"
#include "PalettePanel.h"
#include "PropertiesPanel.h"
#include "ResultsPanel.h"
#include "SceneCanvas.h"
#include "ShotPreviewWindow.h"
#include "AssistantWindow.h"
#include "CameraPreviewBox.h"
#include "PersonalTrainingWindow.h"

#include <FL/Fl.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/fl_ask.H>

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <thread>

#ifndef PHOTOHELPER_UPDATE_REPO
#  define PHOTOHELPER_UPDATE_REPO "ABregoli/AB_PhotoHelper"
#endif

namespace ph {

namespace {
constexpr int kMenuH = 26;
constexpr int kStatusH = 22;

enum Action {
    ActNew = 1,
    ActOpen,
    ActSave,
    ActExample,
    ActQuit,
    ActTogglePalette,
    ActToggleProps,
    ActToggleResults,
    ActPinAll,
    ActAutoHideAll,
    ActResetView,
    ActCheckUpdates,
    ActAbout,
    ActCatalog,
    ActLightMap,
    ActComputeAuto,
    ActComputeCpu,
    ActComputeGpu,
    ActComputeInfo,
    ActSaveAs,
    ActPreview,
    ActAnalyze,
    ActRulers,
    ActClearGuides,
    ActAssistant,
    ActTraining,
    ActCameraBox,
    ActLightCatalog,
    ActUpdateCatalog
};

constexpr int kLocationBase = 1000;
int idxPalette = -1, idxProps = -1, idxResults = -1;

struct UpdateJob {
    MainWindow* win;
    Updater* updater;
    bool silent;
    ReleaseInfo info;
    bool installed = false;
    std::string error;
};

constexpr double kPi = 3.14159265358979323846;
void lookAt(SceneElement& e, double tx, double ty) { e.angleDeg = std::atan2(ty - e.y, tx - e.x) * 180.0 / kPi; }
}  // namespace

MainWindow::MainWindow(int W, int H)
    : Fl_Double_Window(W, H, "photoHelper"), updater_(PHOTOHELPER_UPDATE_REPO) {
    size_range(900, 600);
    color(fl_rgb_color(236, 238, 242));
    callback(closeCb, this);

    menu_ = new Fl_Menu_Bar(0, 0, W, kMenuH);
    menu_->box(FL_FLAT_BOX);
    menu_->color(fl_rgb_color(250, 251, 253));
    menu_->textsize(13);
    auto act = [](int a) { return reinterpret_cast<void*>(static_cast<intptr_t>(a)); };
    menu_->add("&File/&Nuova scena", FL_COMMAND + 'n', menuCb, act(ActNew));
    menu_->add("&File/&Apri scena...", FL_COMMAND + 'o', menuCb, act(ActOpen));
    menu_->add("&File/&Salva scena", FL_COMMAND + 's', menuCb, act(ActSave));
    menu_->add("&File/Salva scena con &nome...", FL_COMMAND + FL_SHIFT + 's', menuCb, act(ActSaveAs), FL_MENU_DIVIDER);
    {
        const auto& presets = locationPresets();
        for (size_t i = 0; i < presets.size(); ++i)
            menu_->add((std::string("&File/Nuova scena da &ambiente/") + menuEscape(presets[i].label)).c_str(), 0, menuCb,
                       act(kLocationBase + static_cast<int>(i)));
    }
    menu_->add("&File/Scena di &esempio (ritratto)", 0, menuCb, act(ActExample), FL_MENU_DIVIDER);
    menu_->add("&File/&Esci", FL_COMMAND + 'q', menuCb, act(ActQuit));
    idxPalette = menu_->add("&Visualizza/Elenco &elementi", FL_F + 9, menuCb, act(ActTogglePalette), FL_MENU_TOGGLE | FL_MENU_VALUE);
    idxProps = menu_->add("&Visualizza/&Caratteristiche", FL_F + 10, menuCb, act(ActToggleProps), FL_MENU_TOGGLE | FL_MENU_VALUE);
    idxResults = menu_->add("&Visualizza/&Impostazioni consigliate", FL_F + 11, menuCb, act(ActToggleResults),
                            FL_MENU_TOGGLE | FL_MENU_VALUE | FL_MENU_DIVIDER);
    menu_->add("&Visualizza/&Ancora tutti i pannelli", 0, menuCb, act(ActPinAll));
    menu_->add("&Visualizza/Tutti i pannelli a &scomparsa", 0, menuCb, act(ActAutoHideAll), FL_MENU_DIVIDER);
    menu_->add("&Visualizza/&Mappa della luce sul piano", FL_COMMAND + 'l', menuCb, act(ActLightMap), FL_MENU_TOGGLE);
    menu_->add("&Visualizza/Anteprima dell'&inquadratura", FL_COMMAND + FL_SHIFT + 'i', menuCb, act(ActCameraBox), FL_MENU_TOGGLE | FL_MENU_VALUE);
    menu_->add("&Visualizza/R&ighelli e guide", FL_COMMAND + FL_SHIFT + 'r', menuCb, act(ActRulers), FL_MENU_TOGGLE | FL_MENU_VALUE);
    menu_->add("&Visualizza/Rimuovi tutte le &guide", 0, menuCb, act(ActClearGuides));
    menu_->add("&Visualizza/&Reimposta vista del piano", FL_COMMAND + '0', menuCb, act(ActResetView));
    menu_->add("A&ttrezzatura/&Catalogo fotocamere e obiettivi...", FL_COMMAND + 'k', menuCb, act(ActCatalog));
    menu_->add("A&ttrezzatura/Catalogo &luci e lampadine...", FL_COMMAND + FL_SHIFT + 'k', menuCb, act(ActLightCatalog));
    menu_->add("A&ttrezzatura/&Aggiorna il catalogo da Internet...", 0, menuCb, act(ActUpdateCatalog));
    menu_->add("&Scatto/&Anteprima dello scatto (RAW e JPEG)...", FL_COMMAND + 'r', menuCb, act(ActPreview));
    menu_->add("&Scatto/Anali&zza una foto scattata...", FL_COMMAND + 'i', menuCb, act(ActAnalyze), FL_MENU_DIVIDER);
    menu_->add("&Scatto/Assistente AI &locale (llama.cpp)...", FL_COMMAND + 'j', menuCb, act(ActAssistant));
    menu_->add("&Scatto/&Dataset personale e addestramento...", 0, menuCb, act(ActTraining));
    menu_->add("&Elaborazione/&Automatica (GPU se conviene)", 0, menuCb, act(ActComputeAuto), FL_MENU_RADIO | FL_MENU_VALUE);
    menu_->add("&Elaborazione/Solo &CPU", 0, menuCb, act(ActComputeCpu), FL_MENU_RADIO);
    menu_->add("&Elaborazione/&GPU (OpenCL)", 0, menuCb, act(ActComputeGpu), FL_MENU_RADIO | FL_MENU_DIVIDER);
    menu_->add("&Elaborazione/&Informazioni sul dispositivo...", 0, menuCb, act(ActComputeInfo));
    menu_->add("&Aiuto/Controlla &aggiornamenti...", 0, menuCb, act(ActCheckUpdates));
    menu_->add("&Aiuto/&Informazioni su photoHelper", 0, menuCb, act(ActAbout));

    // Il piano va aggiunto prima dei pannelli: così i pannelli a scomparsa si disegnano sopra.
    canvas_ = new SceneCanvas(0, kMenuH, W, H - kMenuH - kStatusH, scene_);
    // Riquadro dell'inquadratura: sopra il piano, sotto i pannelli.
    cameraBox_ = new CameraPreviewBox(0, kMenuH);
    canvas_->onDrawn = [this] {
        if (cameraBox_->visible()) cameraBox_->damage(FL_DAMAGE_ALL);
    };
    cameraBox_->onOpenPreview = [this] { openPreview(0); };
    cameraBox_->onLayoutChange = [this] {
        Fl::remove_timeout(layoutTimer, this);
        Fl::add_timeout(0, layoutTimer, this);
    };

    bottomDock_ = new DockPanel(DockPanel::Side::Bottom, "Impostazioni consigliate (motore AI)", 230);
    bottomDock_->content()->begin();
    Fl_Group* bc = bottomDock_->content();
    results_ = new ResultsPanel(bc->x(), bc->y(), bc->w(), bc->h());
    bottomDock_->content()->end();
    bottomDock_->content()->resizable(results_);
    bottomDock_->end();

    leftDock_ = new DockPanel(DockPanel::Side::Left, "Elementi", 250);
    leftDock_->content()->begin();
    Fl_Group* lc = leftDock_->content();
    palette_ = new PalettePanel(lc->x(), lc->y(), lc->w(), lc->h());
    leftDock_->content()->end();
    leftDock_->content()->resizable(palette_);
    leftDock_->end();

    rightDock_ = new DockPanel(DockPanel::Side::Right, "Caratteristiche", 320);
    rightDock_->content()->begin();
    Fl_Group* rc = rightDock_->content();
    properties_ = new PropertiesPanel(rc->x(), rc->y(), rc->w(), rc->h(), scene_);
    rightDock_->content()->end();
    rightDock_->content()->resizable(properties_);
    rightDock_->end();

    status_ = new Fl_Box(0, H - kStatusH, W, kStatusH);
    status_->box(FL_FLAT_BOX);
    status_->color(theme::headerBottom());
    status_->labelcolor(FL_WHITE);
    status_->labelsize(12);
    status_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    end();
    resizable(canvas_);

    for (DockPanel* d : {leftDock_, rightDock_, bottomDock_})
        d->onLayoutChanged = [this] {
            // Rimandato: il cambio di stato arriva spesso dall'interno della gestione di un evento.
            Fl::remove_timeout(layoutTimer, this);
            Fl::add_timeout(0, layoutTimer, this);
        };

    palette_->list()->onActivate = [this](ElementKind k) { canvas_->addAtCenter(k); };
    canvas_->onSelectionChanged = [this](int id) { properties_->showElement(id); };
    canvas_->onSceneChanged = [this] {
        properties_->refreshValues();
        recompute();
    };
    properties_->onChanged = [this] {
        canvas_->redraw();
        recompute();
    };
    properties_->onSelect = [this](int id) { canvas_->select(id); };
    properties_->onOpenCatalog = [this] { openCatalog(); };
    properties_->onOpenLightCatalog = [this] { openLightCatalog(); };
    properties_->onDelete = [this](int id) {
        scene_.remove(id);
        canvas_->select(0);
        properties_->showElement(0);
        canvas_->redraw();
        recompute();
    };

    doLayout();
    recompute();
}

MainWindow::~MainWindow() = default;

void MainWindow::resize(int X, int Y, int W, int H) {
    Fl_Window::resize(X, Y, W, H);  // posizionamento dei figli gestito da doLayout
    doLayout();
}

void MainWindow::doLayout() {
    const int W = w(), H = h();
    menu_->resize(0, 0, W, kMenuH);
    status_->resize(0, H - kStatusH, W, kStatusH);
    const int top = kMenuH, bottom = H - kStatusH;

    const int leftSpace = leftDock_->layoutSize();
    const int rightSpace = rightDock_->layoutSize();
    const int bottomSpace = bottomDock_->layoutSize();

    // Il pannello inferiore occupa la larghezza tra i pannelli laterali.
    const int midX = leftSpace, midW = W - leftSpace - rightSpace;
    canvas_->resize(midX, top, std::max(50, midW), std::max(50, bottom - top - bottomSpace));
    // Inquadratura nell'angolo in basso a destra del piano.
    cameraBox_->resize(canvas_->x() + canvas_->w() - cameraBox_->boxWidth() - 12,
                       canvas_->y() + canvas_->h() - cameraBox_->boxHeight() - 12, cameraBox_->boxWidth(),
                       cameraBox_->boxHeight());

    auto place = [&](DockPanel* d, int x, int y, int w, int h) {
        if (d->hiddenPanel()) {
            d->hide();
            return;
        }
        d->show();
        d->resize(x, y, w, h);
    };
    // Laterali: se a scomparsa ed espansi si sovrappongono al piano.
    const int lw = (leftDock_->pinned() || leftDock_->expanded()) ? leftDock_->openSize() : DockPanel::kTabSize;
    place(leftDock_, 0, top, lw, bottom - top);
    const int rw = (rightDock_->pinned() || rightDock_->expanded()) ? rightDock_->openSize() : DockPanel::kTabSize;
    place(rightDock_, W - rw, top, rw, bottom - top);
    const int bh = (bottomDock_->pinned() || bottomDock_->expanded()) ? bottomDock_->openSize() : DockPanel::kTabSize;
    place(bottomDock_, midX, bottom - bh, std::max(50, midW), bh);

    // Ordine di disegno: i pannelli espansi in sovrimpressione vanno in cima.
    for (DockPanel* d : {bottomDock_, leftDock_, rightDock_})
        if (!d->pinned() && d->expanded()) {
            remove(d);
            add(d);
        }
    // La barra di stato resta sopra a tutto.
    remove(status_);
    add(status_);
    redraw();
}

void MainWindow::layoutTimer(void* self) {
    auto* w = static_cast<MainWindow*>(self);
    w->doLayout();
    w->updateMenuToggles();
}

void MainWindow::updateMenuToggles() {
    auto set = [&](int idx, bool on) {
        if (idx < 0) return;
        Fl_Menu_Item& item = const_cast<Fl_Menu_Item&>(menu_->menu()[idx]);
        if (on)
            item.set();
        else
            item.clear();
    };
    set(idxPalette, !leftDock_->hiddenPanel());
    set(idxProps, !rightDock_->hiddenPanel());
    set(idxResults, !bottomDock_->hiddenPanel());
}

void MainWindow::setStatus(const std::string& text) {
    statusText_ = "  " + text;
    status_->label(statusText_.c_str());
    status_->redraw();
}

void MainWindow::recompute() {
    const Recommendation r = engine_.compute(scene_);
    lastRec_ = r;
    updateTitle();
    results_->show(r);
    if (preview_ && preview_->shown()) preview_->sceneChanged(r);
    if (assistant_) assistant_->sceneChanged(r);
    if (cameraBox_->visible()) cameraBox_->request(scene_, r);
    if (r.valid) {
        char buf[200];
        std::snprintf(buf, sizeof buf, "%s   %s   ISO %d   %dK", SettingsEngine::formatAperture(r.aperture).c_str(),
                      SettingsEngine::formatShutter(r.shutterS).c_str(), r.iso, r.whiteBalanceK);
        canvas_->setOverlay(buf);
        setStatus(std::string("Consiglio: ") + buf + "   |   " + std::to_string(scene_.elements().size()) +
                  " elementi sul piano   |   " + std::to_string(r.candidatesEvaluated) + " combinazioni valutate su " +
                  r.computeBackend + "   |   photoHelper " + Updater::currentVersion().str());
    } else {
        canvas_->setOverlay("");
        setStatus(r.error + "   |   photoHelper " + Updater::currentVersion().str());
    }
}

void MainWindow::setComputeMode(int mode) {
    ComputeBackend& b = ComputeBackend::instance();
    if (mode == 2 && !b.gpuAvailable()) {
        fl_alert("GPU non disponibile: %s.\nResta attiva l'elaborazione su CPU.", b.gpuError().c_str());
        mode = 0;
    }
    b.setMode(mode == 1 ? ComputeBackend::Mode::Cpu : mode == 2 ? ComputeBackend::Mode::Gpu : ComputeBackend::Mode::Auto);
    // Allinea i pulsanti radio del menu.
    for (int i = 0; i < menu_->size(); ++i) {
        Fl_Menu_Item& it = const_cast<Fl_Menu_Item&>(menu_->menu()[i]);
        if (it.callback() != menuCb) continue;
        const int a = static_cast<int>(reinterpret_cast<intptr_t>(it.user_data()));
        if (a == ActComputeAuto || a == ActComputeCpu || a == ActComputeGpu) {
            if (a - ActComputeAuto == mode) it.setonly();
        }
    }
    canvas_->redraw();
    recompute();
}

void MainWindow::openCatalog() {
    const SceneElement* sp = scene_.shootPoint();
    if (!sp) {
        SceneElement& e = scene_.add(ElementKind::ShootPoint, canvas_ ? 0 : 0, 0);
        sp = &e;
        canvas_->redraw();
    }
    if (!catalog_) {
        catalog_ = new EquipmentCatalog();
        catalog_->onCameraPicked = [this](int ci) {
            for (auto& e : scene_.elements()) {
                if (e.kind != ElementKind::ShootPoint) continue;
                const auto& db = EquipmentDatabase::instance();
                e.cameraIndex = ci;
                const auto lenses = db.lensesForCamera(ci);
                if (std::find(lenses.begin(), lenses.end(), e.lensIndex) == lenses.end()) {
                    e.lensIndex = lenses.front();
                    e.focalMm = db.lenses()[e.lensIndex].focalMin;
                }
                canvas_->select(e.id);
                properties_->showElement(e.id);
                catalog_->open(e.cameraIndex, e.lensIndex);
            }
            canvas_->redraw();
            recompute();
        };
        catalog_->onModify = [this](const std::function<void()>& op) { modifyLibrary(op); };
        catalog_->onLightPicked = [this](int li) { applyLightFixture(li); };
        catalog_->onLensPicked = [this](int li) {
            for (auto& e : scene_.elements()) {
                if (e.kind != ElementKind::ShootPoint) continue;
                const Lens& l = EquipmentDatabase::instance().lenses()[li];
                e.lensIndex = li;
                e.focalMm = std::clamp(e.focalMm, l.focalMin, std::max(l.focalMin, l.focalMax));
                canvas_->select(e.id);
                properties_->showElement(e.id);
            }
            canvas_->redraw();
            recompute();
        };
    }
    catalog_->open(sp->cameraIndex, sp->lensIndex);
}

// Esegue una modifica alla libreria mantenendo coerente il punto di scatto (gli indici possono cambiare).
void MainWindow::openPreview(int tab) {
    if (!preview_) {
        preview_ = new ShotPreviewWindow(scene_);
        preview_->applyPrefs(prefs_);
        preview_->onSceneModified = [this] { sceneModifiedExternally(); };
        preview_->setDataset(&dataset_);
        preview_->onDatasetChanged = [this] { datasetChanged(); };
    }
    preview_->open(lastRec_, tab);
}

void MainWindow::openAssistant() {
    if (!assistant_) {
        assistant_ = new AssistantWindow(scene_);
        assistant_->applyPrefs(prefs_);
    }
    assistant_->open(lastRec_);
}

void MainWindow::ensureTrainingWindow() {
    if (training_) return;
    training_ = new PersonalTrainingWindow(dataset_);
    training_->setThreshold(prefs_.getInt("dataset.soglia", 50));
    training_->onSettingsChanged = [this] { prefs_.set("dataset.soglia", training_->threshold()); };
    training_->onDatasetEdited = [this] { prefs_.set("dataset.prossima_proposta", 0); };
    training_->onReleaseModel = [this] {
        if (assistant_) assistant_->releaseModel(AssistantWindow::Fast);
    };
    training_->onTrained = [this](const std::string& path) {
        prefs_.set("assistente.modello_veloce", path);
        prefs_.set("dataset.prossima_proposta", 0);
        if (assistant_) assistant_->loadModel(AssistantWindow::Fast, path, true);
        setStatus("Modello personale addestrato: il preset veloce dell'assistente ora lo usa.");
    };
}

void MainWindow::openTraining() {
    ensureTrainingWindow();
    training_->open();
}

void MainWindow::datasetChanged() {
    if (training_) training_->refresh();
    const int fresh = dataset_.untrainedCount();
    const int threshold = prefs_.getInt("dataset.soglia", 50);
    // Dopo un "Più tardi" si ripropone con altre 25 foto nuove.
    const int next = std::max(threshold, prefs_.getInt("dataset.prossima_proposta", 0));
    if (fresh < next || (training_ && training_->training())) return;
    const int choice = fl_choice(
        "Hai %d foto nuove nel dataset personale.\n\nVuoi riaddestrare ora il modello mini con le tue foto e i tuoi "
        "voti di gradimento?\nL'addestramento gira in background (qualche minuto) e puoi continuare a lavorare.",
        "Più tardi", "Addestra ora", nullptr, fresh);
    if (choice == 1) {
        openTraining();
        training_->startTraining();
    } else {
        prefs_.set("dataset.prossima_proposta", fresh + 25);
    }
}

void MainWindow::markSaved() {
    savedText_ = scene_.toText();
    updateTitle();
}

void MainWindow::updateTitle() {
    std::string t = "photoHelper";
    if (!currentPath_.empty()) {
        const auto slash = currentPath_.find_last_of("/\\");
        t += " \xE2\x80\x94 " + (slash == std::string::npos ? currentPath_ : currentPath_.substr(slash + 1));
    }
    if (isModified()) t += " *";  // modifiche non salvate
    if (t != title_) {
        title_ = t;
        copy_label(title_.c_str());
    }
}

bool MainWindow::saveScene(bool askPath) {
    std::string path = currentPath_;
    if (askPath || path.empty()) {
        Fl_Native_File_Chooser fc;
        fc.title("Salva scena");
        fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
        fc.filter("Scene photoHelper\t*.phs");
        fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::USE_FILTER_EXT);
        if (!currentPath_.empty()) fc.preset_file(currentPath_.c_str());
        if (fc.show() != 0) return false;
        path = fc.filename();
        if (path.size() < 4 || path.substr(path.size() - 4) != ".phs") path += ".phs";
    }
    if (!scene_.save(path)) {
        fl_alert("Impossibile salvare la scena in\n%s", path.c_str());
        return false;
    }
    currentPath_ = path;
    markSaved();
    return true;
}

bool MainWindow::confirmDiscard(const char* what) {
    if (!isModified()) return true;
    const int choice = fl_choice("La scena è stata modificata.\nVuoi salvare le modifiche prima di %s?", "Annulla", "Salva",
                                 "Non salvare", what);
    if (choice == 1) return saveScene(false);
    return choice == 2;
}

void MainWindow::requestClose() {
    if (!confirmDiscard("chiudere photoHelper")) return;
    if (training_ && training_->training()) {
        if (fl_choice("È in corso l'addestramento del modello personale.\nChiudendo photoHelper si interrompe "
                      "(il dataset resta salvato e potrai rifarlo).",
                      "Annulla", "Chiudi comunque", nullptr) != 1)
            return;
        savePreferences();
        dataset_.save();
        // Il calcolo di llama.cpp non si interrompe a metà epoca: si esce senza aspettarlo.
        std::_Exit(0);
    }
    savePreferences();
    // Chiude anche le finestre secondarie (catalogo, anteprima), altrimenti l'app resterebbe aperta.
    while (Fl_Window* w = Fl::first_window()) w->hide();
}

void MainWindow::setMenuToggle(int action, bool on) {
    for (int i = 0; i < menu_->size(); ++i) {
        Fl_Menu_Item& it = const_cast<Fl_Menu_Item&>(menu_->menu()[i]);
        if (it.callback() != menuCb || static_cast<int>(reinterpret_cast<intptr_t>(it.user_data())) != action) continue;
        if (on) it.set();
        else it.clear();
    }
}

void MainWindow::loadPreferences() {
    prefs_.load(Preferences::defaultPath());
    dataset_.load(PersonalDataset::defaultPath());
    const Preferences& p = prefs_;
    // Finestra: posizione e dimensione, solo se ricadono su uno schermo presente.
    if (p.has("finestra.w")) {
        const int X = p.getInt("finestra.x", x()), Y = p.getInt("finestra.y", y());
        const int W = std::max(900, p.getInt("finestra.w", w())), H = std::max(600, p.getInt("finestra.h", h()));
        int sx, sy, sw, sh;
        Fl::screen_xywh(sx, sy, sw, sh, X + W / 2, Y + 20);
        if (X + W / 2 >= sx && X + W / 2 < sx + sw && Y >= sy - 40 && Y < sy + sh - 40)
            resize(X, Y, std::min(W, sw), std::min(H, sh));
        else
            size(std::min(W, sw), std::min(H, sh));
    }
    // Pannelli: visibile/nascosto e ancorato/a scomparsa.
    const struct { DockPanel* d; const char* key; } docks[] = {
        {leftDock_, "pannello.elementi"}, {rightDock_, "pannello.caratteristiche"}, {bottomDock_, "pannello.impostazioni"}};
    for (const auto& dk : docks) {
        const std::string k = dk.key;
        if (p.has(k + ".ancorato")) dk.d->setPinned(p.getBool(k + ".ancorato", true));
        if (p.has(k + ".nascosto")) dk.d->setHidden(p.getBool(k + ".nascosto", false));
    }
    updateMenuToggles();
    // Vista del piano.
    canvas_->setShowRulers(p.getBool("piano.righelli", true));
    if (!p.getBool("piano.inquadratura", true)) cameraBox_->hide();
    cameraBox_->setCollapsed(p.getBool("piano.inquadratura_ridotta", false));
    cameraBox_->setSizeLevel(p.getInt("piano.inquadratura_dim", 1));
    setMenuToggle(ActCameraBox, cameraBox_->visible() != 0);
    canvas_->setShowLightMap(p.getBool("piano.mappa_luce", false));
    setMenuToggle(ActRulers, canvas_->showRulers());
    setMenuToggle(ActLightMap, canvas_->showLightMap());
    // Elaborazione: la GPU si riattiva solo se ancora disponibile (altrimenti resta Automatica).
    const int mode = std::clamp(p.getInt("elaborazione", 0), 0, 2);
    if (mode == 2 && !ComputeBackend::instance().gpuAvailable()) setComputeMode(0);
    else setComputeMode(mode);
    doLayout();
}

void MainWindow::savePreferences() {
    Preferences& p = prefs_;
    p.set("finestra.x", x());
    p.set("finestra.y", y());
    p.set("finestra.w", w());
    p.set("finestra.h", h());
    const struct { DockPanel* d; const char* key; } docks[] = {
        {leftDock_, "pannello.elementi"}, {rightDock_, "pannello.caratteristiche"}, {bottomDock_, "pannello.impostazioni"}};
    for (const auto& dk : docks) {
        const std::string k = dk.key;
        p.set(k + ".ancorato", dk.d->pinned());
        p.set(k + ".nascosto", dk.d->hiddenPanel());
    }
    p.set("piano.righelli", canvas_->showRulers());
    p.set("piano.inquadratura", cameraBox_->visible() != 0);
    p.set("piano.inquadratura_ridotta", cameraBox_->collapsed());
    p.set("piano.inquadratura_dim", cameraBox_->sizeLevel());
    p.set("piano.mappa_luce", canvas_->showLightMap());
    const auto m = ComputeBackend::instance().mode();
    p.set("elaborazione", m == ComputeBackend::Mode::Cpu ? 1 : m == ComputeBackend::Mode::Gpu ? 2 : 0);
    if (preview_) preview_->storePrefs(p);
    if (assistant_) assistant_->storePrefs(p);
    if (!p.save(Preferences::defaultPath())) setStatus("Impossibile salvare le preferenze in " + Preferences::defaultPath());
}

void MainWindow::closeCb(Fl_Widget*, void* data) {
    // Esc non chiude la finestra principale (serve per deselezionare sul piano).
    if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
    static_cast<MainWindow*>(data)->requestClose();
}

bool MainWindow::openScene(const std::string& path) {
    if (!scene_.load(path)) {
        fl_alert("Il file non è una scena photoHelper valida:\n%s", path.c_str());
        return false;
    }
    currentPath_ = path;
    canvas_->select(0);
    properties_->showElement(0);
    canvas_->redraw();
    recompute();
    markSaved();
    return true;
}

void MainWindow::openPhoto(const std::string& path) {
    openPreview(1);
    preview_->loadPhoto(path);
}

void MainWindow::sceneModifiedExternally() {
    properties_->showElement(canvas_->selected());
    canvas_->redraw();
    recompute();
}

void MainWindow::openLightCatalog() {
    openCatalog();
    catalog_->showTab(EquipmentCatalog::TabLights);
    const SceneElement* e = scene_.find(canvas_->selected());
    catalog_->setLightSelection(e && !e->fixture.empty() ? EquipmentDatabase::instance().findLight(e->fixture) : -1);
}

void MainWindow::applyLightFixture(int index) {
    const auto& db = EquipmentDatabase::instance();
    if (index < 0 || index >= static_cast<int>(db.lights().size())) return;
    const LightFixture& f = db.lights()[index];
    SceneElement* e = scene_.find(canvas_->selected());
    if (!e || !e->info().emitsLight || e->kind == ElementKind::Window || e->kind == ElementKind::Monitor) {
        // Nessuna luce selezionata: se ne aggiunge una nuova al centro del piano.
        const ElementKindInfo* k = kindInfoById(f.kindId);
        canvas_->addAtCenter(k ? k->kind : ElementKind::LedPanel);
        e = scene_.find(canvas_->selected());
        if (!e) return;
    }
    const std::string oldLabel = e->info().label;
    applyFixture(*e, f);
    // Il nome generico ("Softbox 1") diventa quello del modello; un nome scelto dall'utente resta.
    if (e->name.rfind(oldLabel, 0) == 0 || e->name.rfind(e->info().label, 0) == 0) {
        int n = 1;
        for (const auto& o : scene_.elements())
            if (o.id != e->id && o.fixture == e->fixture) ++n;
        e->name = f.model + (n > 1 ? " " + std::to_string(n) : std::string());
    }
    properties_->showElement(e->id);
    canvas_->redraw();
    recompute();
    setStatus("Luce: " + f.displayName());
}

void MainWindow::modifyLibrary(const std::function<void()>& op) {
    auto& db = EquipmentDatabase::edit();
    std::string camName, lensName;
    if (const SceneElement* sp = scene_.shootPoint()) {
        camName = db.cameras()[sp->cameraIndex].key;
        lensName = db.lenses()[sp->lensIndex].key;
    }
    op();
    for (auto& e : scene_.elements()) {
        if (e.kind != ElementKind::ShootPoint) continue;
        int ci = -1, li = -1;
        for (int i = 0; i < static_cast<int>(db.cameras().size()); ++i)
            if (db.cameras()[i].key == camName) ci = i;
        for (int i = 0; i < static_cast<int>(db.lenses().size()); ++i)
            if (db.lenses()[i].key == lensName) li = i;
        e.cameraIndex = ci >= 0 ? ci : 0;
        const auto compatible = db.lensesForCamera(e.cameraIndex);
        if (li < 0 || std::find(compatible.begin(), compatible.end(), li) == compatible.end())
            li = compatible.empty() ? 0 : compatible.front();
        if (li != e.lensIndex || ci < 0) e.focalMm = db.lenses()[li].focalMin;
        e.lensIndex = li;
        const Lens& l = db.lenses()[li];
        e.focalMm = std::clamp(e.focalMm, l.focalMin, std::max(l.focalMin, l.focalMax));
    }
    std::string error;
    if (!db.saveLibrary(&error)) fl_alert("Impossibile salvare la libreria:\n%s", error.c_str());
    properties_->showElement(canvas_->selected());
    canvas_->redraw();
    recompute();
    if (const SceneElement* sp = scene_.shootPoint()) catalog_->open(sp->cameraIndex, sp->lensIndex);
}

void MainWindow::loadExampleScene() {
    scene_.clear();
    scene_.goal = ShootGoal::Portrait;
    scene_.ambient = Ambient::DimIndoor;
    SceneElement& backdrop = scene_.add(ElementKind::Backdrop, 4.6, 0);
    backdrop.angleDeg = 180;
    SceneElement& person = scene_.add(ElementKind::Person, 3.2, 0);
    person.angleDeg = 180;
    const double px = person.x, py = person.y;
    SceneElement& key = scene_.add(ElementKind::Softbox, 2.2, -1.2);
    lookAt(key, px, py);
    key.powerPct = 70;
    SceneElement& refl = scene_.add(ElementKind::Reflector, 2.6, 1.0);
    lookAt(refl, px, py);
    SceneElement& hair = scene_.add(ElementKind::LedPanel, 4.2, -1.0);
    lookAt(hair, px, py);
    hair.powerPct = 40;
    SceneElement& cam = scene_.add(ElementKind::ShootPoint, 0, 0);
    const auto& db = EquipmentDatabase::instance();
    for (int li : db.lensesForCamera(cam.cameraIndex))
        if (db.lenses()[li].isPrime() && db.lenses()[li].focalMin == 50) {
            cam.lensIndex = li;
            cam.focalMm = 50;
        }
    canvas_->resetView();
    canvas_->select(0);
    properties_->showElement(0);
    canvas_->redraw();
    recompute();
}

void MainWindow::menuCb(Fl_Widget* w, void* data) {
    auto* self = static_cast<MainWindow*>(w->window());
    const int action = static_cast<int>(reinterpret_cast<intptr_t>(data));
    if (action >= kLocationBase) {
        const auto& presets = locationPresets();
        if (action - kLocationBase < static_cast<int>(presets.size())) {
            if (!self->confirmDiscard("creare una nuova scena")) return;
            loadLocation(self->scene_, presets[action - kLocationBase]);
            self->currentPath_.clear();
            self->canvas_->resetView();
            self->canvas_->select(0);
            self->properties_->showElement(0);
            self->canvas_->redraw();
            self->recompute();
        }
        return;
    }
    switch (action) {
        case ActNew:
            if (!self->confirmDiscard("creare una nuova scena")) break;
            self->scene_.clear();
            self->currentPath_.clear();
            self->canvas_->select(0);
            self->properties_->showElement(0);
            self->canvas_->redraw();
            self->recompute();
            break;
        case ActSave: self->saveScene(false); break;
        case ActSaveAs: self->saveScene(true); break;
        case ActOpen: {
            if (!self->confirmDiscard("aprire un'altra scena")) break;
            Fl_Native_File_Chooser fc;
            fc.title("Apri scena");
            fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
            fc.filter("Scene photoHelper\t*.phs");
            if (fc.show() != 0) break;
            self->openScene(fc.filename());
            break;
        }
        case ActExample:
            if (!self->confirmDiscard("aprire la scena di esempio")) break;
            self->loadExampleScene();
            self->currentPath_.clear();
            self->markSaved();
            break;
        case ActQuit: self->requestClose(); break;
        case ActTogglePalette: self->leftDock_->setHidden(!self->leftDock_->hiddenPanel()); break;
        case ActToggleProps: self->rightDock_->setHidden(!self->rightDock_->hiddenPanel()); break;
        case ActToggleResults: self->bottomDock_->setHidden(!self->bottomDock_->hiddenPanel()); break;
        case ActPinAll:
            for (DockPanel* d : {self->leftDock_, self->rightDock_, self->bottomDock_}) {
                d->setHidden(false);
                d->setPinned(true);
            }
            break;
        case ActAutoHideAll:
            for (DockPanel* d : {self->leftDock_, self->rightDock_, self->bottomDock_}) {
                d->setPinned(false);
                d->setExpanded(false);
            }
            break;
        case ActResetView: self->canvas_->resetView(); break;
        case ActLightMap: self->canvas_->setShowLightMap(!self->canvas_->showLightMap()); break;
        case ActCatalog: self->openCatalog(); break;
        case ActLightCatalog: self->openLightCatalog(); break;
        case ActUpdateCatalog:
            self->openCatalog();
            self->catalog_->updateCatalog();
            break;
        case ActPreview: self->openPreview(0); break;
        case ActCameraBox:
            if (self->cameraBox_->visible()) self->cameraBox_->hide();
            else {
                self->cameraBox_->show();
                self->cameraBox_->request(self->scene_, self->lastRec_);
            }
            self->canvas_->redraw();
            break;
        case ActRulers: self->canvas_->setShowRulers(!self->canvas_->showRulers()); break;
        case ActClearGuides: self->canvas_->clearGuides(); break;
        case ActAnalyze: self->openPreview(1); break;
        case ActAssistant: self->openAssistant(); break;
        case ActTraining: self->openTraining(); break;
        case ActComputeAuto: self->setComputeMode(0); break;
        case ActComputeCpu: self->setComputeMode(1); break;
        case ActComputeGpu: self->setComputeMode(2); break;
        case ActComputeInfo: {
            ComputeBackend& b = ComputeBackend::instance();
            if (b.gpuAvailable())
                fl_message("Dispositivo OpenCL: %s%s\n\nModalità: %s\nUltimo calcolo eseguito su: %s",
                           b.gpuDeviceName().c_str(), b.gpuIsRealGpu() ? " (GPU)" : " (CPU tramite OpenCL)",
                           computeModeLabel(b.mode()), b.lastBackendUsed().c_str());
            else
                fl_message("Nessuna GPU utilizzabile: %s.\nI calcoli vengono eseguiti sulla CPU.\n\n"
                           "Per usare la GPU installa i driver aggiornati della scheda video (includono OpenCL).",
                           b.gpuError().c_str());
            break;
        }
        case ActCheckUpdates: self->checkForUpdates(false); break;
        case ActAbout:
            fl_message_title("Informazioni");
            fl_message("photoHelper %s\n\nAssistente per scegliere le impostazioni della fotocamera.\n"
                       "Disponi luci, schermi e soggetti sul piano, aggiungi il punto di scatto\n"
                       "con fotocamera e obiettivo: il motore AI calcola diaframma, tempo, ISO\n"
                       "e bilanciamento del bianco consigliati.\n\nAggiornamenti: github.com/%s",
                       Updater::currentVersion().str().c_str(), PHOTOHELPER_UPDATE_REPO);
            break;
        default: break;
    }
}

// ------------------------------------------------------------------ aggiornamenti

void MainWindow::checkForUpdates(bool silent) {
    if (updateBusy_) return;
    updateBusy_ = true;
    if (!silent) setStatus("Controllo aggiornamenti in corso...");
    auto* job = new UpdateJob{this, &updater_, silent, {}, false, {}};
    std::thread([job] {
        job->info = job->updater->checkLatest();
        Fl::awake(onUpdateChecked, job);
    }).detach();
}

void MainWindow::onUpdateChecked(void* data) {
    auto* job = static_cast<UpdateJob*>(data);
    MainWindow* self = job->win;
    const ReleaseInfo& info = job->info;
    const Version current = Updater::currentVersion();
    if (!info.ok) {
        self->updateBusy_ = false;
        self->recompute();
        if (!job->silent) fl_alert("Controllo aggiornamenti non riuscito.\n%s", info.error.c_str());
        delete job;
        return;
    }
    if (!(current < info.version)) {
        self->updateBusy_ = false;
        self->recompute();
        if (!job->silent) fl_message("Stai usando l'ultima versione (%s).", current.str().c_str());
        delete job;
        return;
    }
    std::string notes = info.notes.substr(0, 600);
    if (info.assetUrl.empty()) {
        self->updateBusy_ = false;
        fl_message("È disponibile photoHelper %s, ma senza un pacchetto per questo sistema.\nScaricalo da:\n%s",
                   info.version.str().c_str(), info.pageUrl.c_str());
        delete job;
        return;
    }
    const int choice = fl_choice("È disponibile photoHelper %s (in uso: %s).\n\n%s\n\nVuoi scaricarlo e installarlo ora?",
                                 "Più tardi", "Aggiorna ora", nullptr, info.version.str().c_str(), current.str().c_str(),
                                 notes.c_str());
    if (choice != 1) {
        self->updateBusy_ = false;
        delete job;
        return;
    }
    self->setStatus("Download dell'aggiornamento " + info.version.str() + " in corso...");
    std::thread([job] {
        job->installed = job->updater->downloadAndInstall(job->info, job->error);
        Fl::awake(onUpdateInstalled, job);
    }).detach();
}

void MainWindow::onUpdateInstalled(void* data) {
    auto* job = static_cast<UpdateJob*>(data);
    MainWindow* self = job->win;
    self->updateBusy_ = false;
    if (!job->installed) {
        fl_alert("Aggiornamento non riuscito:\n%s", job->error.c_str());
        self->recompute();
    } else if (fl_choice("photoHelper %s è stato installato.\nRiavviare ora l'applicazione?", "Più tardi", "Riavvia",
                         nullptr, job->info.version.str().c_str()) == 1 &&
               self->confirmDiscard("riavviare photoHelper")) {
        self->savePreferences();
        delete job;
        Updater::restart();
        return;
    } else {
        self->setStatus("Aggiornamento installato: sarà attivo al prossimo avvio.");
    }
    delete job;
}

}  // namespace ph
