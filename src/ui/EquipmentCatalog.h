#pragma once
// Catalogo illustrato di fotocamere e obiettivi: schede con immagine, dati principali e prezzo.
// Un clic su una scheda la monta sul punto di scatto.

#include "core/Equipment.h"

#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Widget.H>

#include <functional>
#include <vector>

namespace ph {

class CatalogGrid : public Fl_Widget {
public:
    enum class Mode { Cameras, Lenses };
    CatalogGrid(int x, int y, int w, Mode mode);

    void setItems(std::vector<int> items, int selected);
    void setCameraForLenses(int cameraIndex) { cameraIndex_ = cameraIndex; }
    void relayout(int width);
    std::function<void(int)> onPick;
    std::function<void(int)> onEdit;  // doppio clic
    int selected() const { return selected_; }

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

class EquipmentCatalog : public Fl_Double_Window {
public:
    EquipmentCatalog();
    // Mostra il catalogo per la combinazione attuale del punto di scatto.
    void open(int cameraIndex, int lensIndex);

    std::function<void(int)> onCameraPicked;
    std::function<void(int)> onLensPicked;
    // Esegue una modifica alla libreria: il chiamante salva, aggiorna la scena e richiama open().
    std::function<void(const std::function<void()>&)> onModify;

    void resize(int x, int y, int w, int h) override;

private:
    void refresh();
    void action(bool lenses, int what);
    static void toolbarCb(Fl_Widget*, void*);
    Fl_Tabs* tabs_;
    Fl_Group* camTab_;
    Fl_Group* lensTab_;
    Fl_Scroll* camScroll_;
    Fl_Scroll* lensScroll_;
    CatalogGrid* cameras_;
    CatalogGrid* lenses_;
    Fl_Widget* camRestore_;
    Fl_Widget* lensRestore_;
    int cameraIndex_ = 0;
    int lensIndex_ = 0;
};

}  // namespace ph
