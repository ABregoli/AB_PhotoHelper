#pragma once
// Elenco degli elementi fotografici da trascinare sul piano.

#include "core/Scene.h"

#include <FL/Fl_Group.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Widget.H>

#include <functional>
#include <vector>

namespace ph {

class PaletteList : public Fl_Widget {
public:
    PaletteList(int x, int y, int w);
    std::function<void(ElementKind)> onActivate;  // doppio clic: aggiungi al centro del piano

    int handle(int event) override;
    void draw() override;

private:
    struct Row {
        bool header;
        ElementCategory category;
        ElementKind kind;
    };
    int rowAt(int py) const;
    std::vector<Row> rows_;
    int pressed_ = -1;
    int hover_ = -1;
    int pressX_ = 0, pressY_ = 0;
    static constexpr int kRowH = 34;
    static constexpr int kHeaderH = 24;
    int rowY(int i) const;
};

class PalettePanel : public Fl_Group {
public:
    PalettePanel(int x, int y, int w, int h);
    PaletteList* list() { return list_; }
    void resize(int x, int y, int w, int h) override;

private:
    Fl_Scroll* scroll_;
    PaletteList* list_;
};

}  // namespace ph
