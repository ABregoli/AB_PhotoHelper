#pragma once
// Finestra "Anteprima dello scatto e analisi foto".
//
//  - Anteprima: la scena vista dal punto di scatto, renderizzata con le impostazioni consigliate
//    (modificabili), come JPEG della fotocamera, come RAW con sviluppo neutro o affiancati con un
//    divisore trascinabile. Il RAW si può correggere (esposizione e bilanciamento del bianco).
//  - Analizza foto: il percorso inverso. Si carica la foto scattata (JPEG, PNG, BMP o RAW, da cui si
//    usa l'anteprima JPEG incorporata), si leggono gli EXIF e si valutano le modifiche alle
//    impostazioni e all'attrezzatura, che si possono applicare alla scena.

#include "ai/SettingsEngine.h"
#include "core/PhotoAnalysis.h"
#include "core/Preferences.h"
#include "core/Scene.h"
#include "core/ShotRender.h"

#include <FL/Fl_Double_Window.H>

#include <functional>
#include <string>
#include <vector>

class Fl_Tabs;
class Fl_Group;
class Fl_Choice;
class Fl_Value_Slider;
class Fl_Button;
class Fl_Box;
class Fl_Text_Display;
class Fl_Text_Buffer;

namespace ph {

class PersonalDataset;
class ShotView;
class HistogramView;

class ShotPreviewWindow : public Fl_Double_Window {
public:
    explicit ShotPreviewWindow(Scene& scene);
    ~ShotPreviewWindow() override;

    // tab: 0 = anteprima, 1 = analisi della foto.
    void open(const Recommendation& rec, int tab);
    // Da chiamare quando la scena o il consiglio cambiano.
    void sceneChanged(const Recommendation& rec);
    // Chiamata dopo che "Applica alla scena" ha modificato la scena.
    std::function<void()> onSceneModified;

    void resize(int x, int y, int w, int h) override;
    // Carica e analizza una foto (usata anche dai test dell'interfaccia).
    bool loadPhoto(const std::string& path);
    // Dataset personale: ogni foto analizzata vi viene aggiunta, con il gradimento scelto qui.
    void setDataset(PersonalDataset* dataset) { dataset_ = dataset; }
    // Chiamata quando il dataset personale cambia (foto aggiunta o voto cambiato).
    std::function<void()> onDatasetChanged;
    // Gradimento della foto caricata (0 = non valutata, 1..5); usata anche dai test.
    void setRating(int rating);
    // Preferenze ricordate tra un avvio e l'altro (vista, risoluzione, zoom).
    void applyPrefs(const Preferences& prefs);
    void storePrefs(Preferences& prefs) const;

private:
    void buildPreviewTab(int x, int y, int w, int h);
    void buildAnalysisTab(int x, int y, int w, int h);
    void fillSettingChoices();
    void settingsFromRecommendation();
    void scheduleRender();
    void render();
    void analyze();
    void showReport();
    void addToDataset();
    void updateDatasetInfo(const std::string& prefix);
    void layoutAnalysisSide();
    void saveImage();

    static void renderTimer(void* self);
    static void controlCb(Fl_Widget*, void* self);

    Scene& scene_;
    Recommendation rec_;
    Fl_Tabs* tabs_;
    Fl_Group* previewTab_;
    Fl_Group* analysisTab_;

    // Anteprima
    ShotView* shot_;
    Fl_Choice* viewMode_;
    Fl_Choice* resolution_;
    Fl_Choice* zoom_;
    LinearShot linear_;      // ultimo rendering del sensore, riusato se cambia solo lo sviluppo
    bool linearDirty_ = true;
    double renderSeconds_ = 0;  // durata dell'ultimo calcolo della scena
    Fl_Choice* aperture_;
    Fl_Choice* shutter_;
    Fl_Choice* iso_;
    Fl_Value_Slider* wb_;
    Fl_Value_Slider* rawEv_;
    Fl_Value_Slider* rawWb_;
    Fl_Button* resetBtn_;
    Fl_Button* saveBtn_;
    Fl_Text_Buffer* previewInfo_;
    Fl_Text_Display* previewInfoView_;
    std::vector<double> apertures_, shutters_;
    std::vector<int> isos_;
    bool renderPending_ = false;
    bool userEdited_ = false;

    // Analisi
    ShotView* photo_;
    HistogramView* histogram_;
    Fl_Box* photoName_;
    Fl_Button* applyBtn_;
    Fl_Button* usePhotoSettingsBtn_;
    Fl_Text_Buffer* report_;
    Fl_Text_Display* reportView_;
    std::vector<uint8_t> photoRgb_;
    int photoW_ = 0, photoH_ = 0;
    ExifInfo exif_;
    PhotoAnalysis analysis_;
    bool hasPhoto_ = false;
    std::string photoSourceNote_;
    std::string photoPath_;
    bool addPending_ = false;      // la foto appena caricata va aggiunta al dataset
    std::string exampleId_;        // esempio del dataset per la foto caricata
    PersonalDataset* dataset_ = nullptr;
    Fl_Box* ratingLabel_;
    Fl_Choice* rating_;
    Fl_Box* datasetInfo_;
};

}  // namespace ph
