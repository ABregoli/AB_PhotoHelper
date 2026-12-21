#pragma once
// Immagini vettoriali dell'attrezzatura, disegnate con le primitive FLTK:
// nessun file esterno, nitide a qualsiasi dimensione e uguali su Windows e Linux.

#include "core/Equipment.h"
#include "core/Scene.h"

#include <FL/Fl_Widget.H>

namespace ph {

// Icona di un tipo di elemento nel riquadro (x, y, w, h).
void drawKindIcon(ElementKind kind, int x, int y, int w, int h);

// Fotocamera vista di lato con l'obiettivo montato; le proporzioni seguono i dati del database
// (reflex con pentaprisma, mirrorless, stile retrò; lunghezza e diametro dell'obiettivo da focale e apertura).
void drawCameraWithLens(const Camera& cam, const Lens& lens, double focalMm, int x, int y, int w, int h);

// Riquadro con l'immagine dell'elemento selezionato (pannello Caratteristiche).
class EquipmentPreview : public Fl_Widget {
public:
    EquipmentPreview(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
    void setElement(const SceneElement& e) {
        kind_ = e.kind;
        cameraIndex_ = e.cameraIndex;
        lensIndex_ = e.lensIndex;
        focal_ = e.focalMm;
        redraw();
    }
    void draw() override;

private:
    ElementKind kind_ = ElementKind::Person;
    int cameraIndex_ = 0;
    int lensIndex_ = 0;
    double focal_ = 50;
};

}  // namespace ph
