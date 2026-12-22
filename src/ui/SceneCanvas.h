#pragma once
// Piano di lavoro: mostra la scena vista dall'alto, accetta elementi trascinati dalla palette,
// permette di selezionarli, spostarli (trascinamento) e ruotarli (rotellina del mouse).
// Righelli in metri sui bordi: trascinando da un righello si inserisce una guida (gli elementi si
// agganciano alle guide), riportandola sul righello la si elimina. Tasto destro: metro per misurare.

#include "core/Scene.h"

#include <FL/Fl_Widget.H>

#include <functional>
#include <string>
#include <vector>

namespace ph {

class SceneCanvas : public Fl_Widget {
public:
    static constexpr const char* kDndPrefix = "photohelper:";

    SceneCanvas(int x, int y, int w, int h, Scene& scene);

    int selected() const { return selectedId_; }
    void select(int id);
    void setOverlay(const std::string& text) { overlay_ = text; redraw(); }
    void resetView();
    void setShowLightMap(bool on) { showLightMap_ = on; redraw(); }
    bool showLightMap() const { return showLightMap_; }
    void setShowRulers(bool on) { showRulers_ = on; redraw(); }
    bool showRulers() const { return showRulers_; }
    void clearGuides();
    static constexpr int kRuler = 22;  // spessore dei righelli in pixel
    // Aggiunge un elemento al centro della vista (doppio clic nella palette).
    void addAtCenter(ElementKind kind);

    std::function<void(int)> onSelectionChanged;
    std::function<void()> onSceneChanged;
    // Chiamata alla fine di ogni disegno (per ridisegnare i riquadri sovrapposti al piano).
    std::function<void()> onDrawn;

    int handle(int event) override;
    void draw() override;

private:
    double toSceneX(int px) const { return (px - x() - originX_) / scale_; }
    double toSceneY(int py) const { return (py - y() - originY_) / scale_; }
    int toPxX(double m) const { return x() + originX_ + static_cast<int>(m * scale_); }
    int toPxY(double m) const { return y() + originY_ + static_cast<int>(m * scale_); }
    int hitTest(int px, int py) const;
    void drawGrid();
    void drawBackground();
    void drawLightMap();
    void drawElement(const SceneElement& e, bool sel);
    void drawShootPoint(const SceneElement& e, bool sel);
    void drawCone(const SceneElement& e);
    void drawBeam(const SceneElement& e);
    // Sfondo, fasci di luce e campo inquadrato calcolati in un'unica immagine, sommando i fasci
    // invece di dipingerli uno sopra l'altro (niente bordi netti dove si sovrappongono).
    void drawLightLayer();
    // Etichette degli elementi, disposte in modo da non coprirsi tra loro né coprire gli elementi.
    void drawLabels();
    // Cambia la potenza della luce selezionata (in punti percentuali); false se non è una luce.
    bool adjustPower(double delta);
    void addFromDrop(const char* text, int px, int py);
    void drawRulers();
    void drawGuides();
    void drawMeasure();
    double rulerStep() const;           // distanza tra le tacche principali (m)
    int guideAt(int px, int py, bool& vertical) const;
    bool inTopRuler(int px, int py) const { return showRulers_ && py < y() + kRuler && px >= x() + kRuler; }
    bool inLeftRuler(int px, int py) const { return showRulers_ && px < x() + kRuler && py >= y() + kRuler; }
    void snapToGuides(SceneElement& e) const;
    void changed();

    Scene& scene_;
    double scale_ = 70.0;  // pixel per metro
    int originX_ = 0, originY_ = 0;
    bool viewInitialized_ = false;
    int selectedId_ = 0;
    bool dragging_ = false;
    bool panning_ = false;
    int dragDx_ = 0, dragDy_ = 0;
    int panStartX_ = 0, panStartY_ = 0, panOrigX_ = 0, panOrigY_ = 0;
    int dropX_ = -1, dropY_ = -1;
    std::string overlay_;
    std::vector<double> layerKey_;      // parametri con cui è stata calcolata l'immagine dei fasci
    std::vector<unsigned char> layer_;  // RGB, dimensione del widget
    bool showLightMap_ = false;
    std::string lastMapBackend_;
    bool showRulers_ = true;
    // Guida trascinata: indice in scene_.guidesX (verticale) o guidesY (orizzontale), -1 = nessuna.
    int dragGuide_ = -1;
    bool dragGuideVertical_ = false;
    // Metro (tasto destro): estremi in metri.
    bool measuring_ = false, hasMeasure_ = false;
    double measX0_ = 0, measY0_ = 0, measX1_ = 0, measY1_ = 0;
};

}  // namespace ph
