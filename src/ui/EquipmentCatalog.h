#pragma once
// Catalogo illustrato di fotocamere e obiettivi: schede con immagine, dati principali e prezzo.
// Un clic su una scheda la monta sul punto di scatto.

#include "core/Equipment.h"

#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Widget.H>

#include <functional>
#include <string>
#include <vector>

class Fl_Choice;
class Fl_Box;

namespace ph {

class CatalogGrid : public Fl_Widget {
public:
    enum class Mode { Cameras, Lenses, Lights };
    CatalogGrid(int x, int y, int w, Mode mode);

    void setItems(std::vector<int> items, int selected);
    void setCameraForLenses(int cameraIndex) { cameraIndex_ = cameraIndex; }
    void relayout(int width);
    std::function<void(int)> onPick;
    std::function<void(int)> onEdit;  // doppio clic
    int selected() const { return selected_; }
    void setSelected(int index) { selected_ = index; redraw(); }
    void clearHover() { hover_ = -1; }

    int handle(int event) override;
    void draw() override;

private:
    int itemAt(int px, int py) const;
    Mode mode_;
    std::vector<int> items_;
    int selected_ = -1;
    int hover_ = -1;
    int cols_ = 3;
    int cameraIndex_ = 0;
    static constexpr int kCardW = 240;
    static constexpr int kCardH = 200;
    static constexpr int kGap = 10;
};

// Area scorrevole che ridisegna tutto il contenuto a ogni scorrimento: le schede sono disegnate
// a mano e la copia dei pixel dello scorrimento veloce lasciava zone non aggiornate.
class CatalogScroll : public Fl_Scroll {
public:
    CatalogScroll(int x, int y, int w, int h) : Fl_Scroll(x, y, w, h) {}
    CatalogGrid* grid = nullptr;
    void draw() override;
    int handle(int event) override;

private:
    int lastY_ = 0;
};

class EquipmentCatalog : public Fl_Double_Window {
public:
    enum Tab { TabCameras = 0, TabLenses = 1, TabLights = 2 };
    EquipmentCatalog();
    // Mostra il catalogo per la combinazione attuale del punto di scatto.
    void open(int cameraIndex, int lensIndex);
    void showTab(Tab tab);
    // Luce del catalogo evidenziata (quella della luce selezionata sul piano, -1 = nessuna).
    void setLightSelection(int index);
    // Scarica il catalogo aggiornato da Internet e lo applica.
    void updateCatalog();

    std::function<void(int)> onCameraPicked;
    std::function<void(int)> onLensPicked;
    // Clic su una luce del catalogo: applicala alla luce selezionata o aggiungila al piano.
    std::function<void(int)> onLightPicked;
    // Esegue una modifica alla libreria: il chiamante salva, aggiorna la scena e richiama open().
    std::function<void(const std::function<void()>&)> onModify;

    void resize(int x, int y, int w, int h) override;

private:
    void refresh();
    void action(int tab, int what);
    void lightAction(int what);
    void fillBrands();
    static void toolbarCb(Fl_Widget*, void*);
    Fl_Tabs* tabs_;
    Fl_Group* camTab_;
    Fl_Group* lensTab_;
    Fl_Group* lightTab_;
    CatalogScroll* camScroll_;
    CatalogScroll* lensScroll_;
    CatalogScroll* lightScroll_;
    CatalogGrid* cameras_;
    CatalogGrid* lenses_;
    CatalogGrid* lights_;
    Fl_Choice* brand_;
    Fl_Box* brandInfo_;
    int cameraIndex_ = 0;
    int lensIndex_ = 0;
    int lightIndex_ = -1;
    std::string brandName_;  // filtro per produttore (vuoto = tutti)
};

}  // namespace ph
