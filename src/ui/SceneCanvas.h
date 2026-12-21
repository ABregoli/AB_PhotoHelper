#pragma once
// Piano di lavoro: mostra la scena vista dall'alto, accetta elementi trascinati dalla palette,
// permette di selezionarli, spostarli (trascinamento) e ruotarli (rotellina del mouse).

#include "core/Scene.h"

#include <FL/Fl_Widget.H>

#include <functional>
#include <string>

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
    // Aggiunge un elemento al centro della vista (doppio clic nella palette).
    void addAtCenter(ElementKind kind);

    std::function<void(int)> onSelectionChanged;
    std::function<void()> onSceneChanged;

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
    void addFromDrop(const char* text, int px, int py);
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
    bool showLightMap_ = false;
    std::string lastMapBackend_;
};

}  // namespace ph
