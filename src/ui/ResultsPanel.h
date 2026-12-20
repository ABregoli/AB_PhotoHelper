#pragma once
// Pannello inferiore con le impostazioni consigliate dal motore AI.

#include "ai/SettingsEngine.h"

#include <FL/Fl_Browser.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Widget.H>

namespace ph {

class SettingsTiles : public Fl_Widget {
public:
    SettingsTiles(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
    void set(const Recommendation& r) {
        rec_ = r;
        redraw();
    }
    void draw() override;

private:
    Recommendation rec_;
};

class ResultsPanel : public Fl_Group {
public:
    ResultsPanel(int x, int y, int w, int h);
    void show(const Recommendation& r);
    void resize(int x, int y, int w, int h) override;

private:
    SettingsTiles* tiles_;
    Fl_Browser* details_;
    Fl_Browser* notes_;
    int lastNotesW_ = 0;
};

}  // namespace ph
