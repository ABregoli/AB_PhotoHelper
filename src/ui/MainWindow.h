#pragma once

#include "ai/PersonalDataset.h"
#include "ai/SettingsEngine.h"
#include "core/Preferences.h"
#include "core/Scene.h"
#include "core/Updater.h"

#include <FL/Fl_Box.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Menu_Bar.H>

#include <functional>

namespace ph {

class DockPanel;
class SceneCanvas;
class PalettePanel;
class PropertiesPanel;
class ResultsPanel;
class EquipmentCatalog;
class ShotPreviewWindow;
class AssistantWindow;
class PersonalTrainingWindow;
class CameraPreviewBox;

class MainWindow : public Fl_Double_Window {
public:
    MainWindow(int w, int h);
    ~MainWindow() override;

    void resize(int x, int y, int w, int h) override;
    void loadExampleScene();
    // Controlla gli aggiornamenti in background; silent = nessun messaggio se non ci sono novità.
    void checkForUpdates(bool silent);
    // Apre l'anteprima dello scatto, o l'analisi di una foto già caricata.
    void openPreviewWindow() { openPreview(0); }
    void openPhoto(const std::string& path);
    bool openScene(const std::string& path);  // carica una scena .phs
    // La scena attuale diventa quella "salvata" (nessuna modifica in sospeso).
    void markSaved();
    // Chiede se salvare le modifiche; false se l'utente annulla. what: "chiudere", "aprire un'altra scena"...
    bool confirmDiscard(const char* what);
    // Chiusura con richiesta di salvataggio (pulsante della finestra o File > Esci).
    void requestClose();
    // Preferenze: lette all'avvio (prima di show) e salvate alla chiusura.
    void loadPreferences();
    void savePreferences();

private:
    void doLayout();
    void recompute();
    void setStatus(const std::string& text);
    void updateMenuToggles();

    static void menuCb(Fl_Widget*, void*);
    static void layoutTimer(void* self);
    static void onUpdateChecked(void* data);
    static void onUpdateInstalled(void* data);

    Scene scene_;
    SettingsEngine engine_;
    Updater updater_;
    Fl_Menu_Bar* menu_;
    SceneCanvas* canvas_;
    DockPanel* leftDock_;
    DockPanel* rightDock_;
    DockPanel* bottomDock_;
    PalettePanel* palette_;
    PropertiesPanel* properties_;
    ResultsPanel* results_;
    Fl_Box* status_;
    std::string statusText_;
    bool updateBusy_ = false;
    EquipmentCatalog* catalog_ = nullptr;
    ShotPreviewWindow* preview_ = nullptr;
    CameraPreviewBox* cameraBox_ = nullptr;
    AssistantWindow* assistant_ = nullptr;
    void openAssistant();
    PersonalDataset dataset_;
    PersonalTrainingWindow* training_ = nullptr;
    void openTraining();
    void ensureTrainingWindow();
    void datasetChanged();
    Recommendation lastRec_;
    void openPreview(int tab);
    void sceneModifiedExternally();
    void openCatalog();
    void openLightCatalog();
    void applyLightFixture(int index);
    void modifyLibrary(const std::function<void()>& op);
    void setComputeMode(int mode);
    bool isModified() const { return scene_.toText() != savedText_; }
    bool saveScene(bool askPath);
    void updateTitle();
    static void closeCb(Fl_Widget*, void*);
    std::string savedText_;
    std::string currentPath_;
    std::string title_;
    Preferences prefs_;
    void setMenuToggle(int action, bool on);
};

}  // namespace ph
