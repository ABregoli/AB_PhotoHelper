#pragma once
// Pannello delle caratteristiche: mostra e modifica le proprietà dell'elemento selezionato
// (luce, schermo, soggetto, fotocamera + obiettivo) oppure le impostazioni della scena.

#include "core/Scene.h"

#include <FL/Fl_Browser.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Value_Input.H>
#include <FL/Fl_Value_Slider.H>

#include <utility>
#include <vector>

#include "Icons.h"

#include <functional>
#include <string>

namespace ph {

class PropertiesPanel : public Fl_Group {
public:
    PropertiesPanel(int x, int y, int w, int h, Scene& scene);

    // Ricostruisce il pannello per l'elemento indicato (0 = impostazioni della scena).
    void showElement(int id);
    // Aggiorna i valori visualizzati senza ricostruire (es. durante il trascinamento sul piano).
    void refreshValues();

    std::function<void()> onChanged;           // un valore è stato modificato
    std::function<void(int)> onSelect;         // selezione dall'elenco elementi
    std::function<void(int)> onDelete;         // richiesta di eliminare un elemento
    std::function<void()> onOpenCatalog;       // apre il catalogo illustrato
    std::function<void()> onOpenLightCatalog;  // apre il catalogo luci e lampadine

    void resize(int x, int y, int w, int h) override;

private:
    void rebuild();
    void rebuildLater();
    static void rebuildTimer(void* self);
    void buildScene(int& yy, int w);
    void buildElement(SceneElement& e, int& yy, int w);
    void fillCharacteristics(const SceneElement& e);
    int addSection(const char* title, int yy, int w);
    void changed();

    static void cbName(Fl_Widget*, void*);
    static void cbPos(Fl_Widget*, void*);
    static void cbAngle(Fl_Widget*, void*);
    static void cbPower(Fl_Widget*, void*);
    static void cbKelvin(Fl_Widget*, void*);
    static void cbOutput(Fl_Widget*, void*);
    static void cbDepth(Fl_Widget*, void*);
    static void cbMotion(Fl_Widget*, void*);
    static void cbCamera(Fl_Widget*, void*);
    static void cbLens(Fl_Widget*, void*);
    static void cbFocal(Fl_Widget*, void*);
    static void cbTripod(Fl_Widget*, void*);
    static void cbGoal(Fl_Widget*, void*);
    static void cbAmbient(Fl_Widget*, void*);
    static void cbLocation(Fl_Widget*, void*);
    static void cbFps(Fl_Widget*, void*);
    static void cbList(Fl_Widget*, void*);
    static void cbDelete(Fl_Widget*, void*);
    static void cbShape(Fl_Widget*, void*);
    static void cbObjSize(Fl_Widget*, void*);
    static void cbObjColor(Fl_Widget*, void*);

    Scene& scene_;
    int elementId_ = 0;
    Fl_Scroll* scroll_;
    // Widget dell'elemento corrente (nullptr se non presenti).
    Fl_Input* name_ = nullptr;
    Fl_Value_Input* posX_ = nullptr;
    Fl_Value_Input* posY_ = nullptr;
    Fl_Value_Slider* angle_ = nullptr;
    Fl_Value_Slider* power_ = nullptr;
    // Scena senza selezione: un cursore di potenza per ogni luce (cursore, id dell'elemento).
    std::vector<std::pair<Fl_Value_Slider*, int>> lightPowers_;
    Fl_Value_Slider* allPower_ = nullptr;
    double allPowerLast_ = 100;
    static void cbLightPower(Fl_Widget*, void*);
    Fl_Value_Slider* focal_ = nullptr;
    Fl_Choice* lens_ = nullptr;
    Fl_Browser* specs_ = nullptr;
    Fl_Widget* objW_ = nullptr;  // campi dell'oggetto personalizzato
    Fl_Widget* objD_ = nullptr;
    Fl_Button* colorBtn_ = nullptr;
    Fl_Browser* list_ = nullptr;
    EquipmentPreview* preview_ = nullptr;
};

// Rende sicura una stringa per Fl_Menu_::add (che interpreta '/', '&' e '_').
std::string menuEscape(const std::string& s);

}  // namespace ph
