#pragma once
// Pannello laterale che può essere:
//  - ancorato aperto (occupa spazio, sempre visibile)
//  - a scomparsa automatica: si riduce a una linguetta e si apre in sovrimpressione al passaggio del mouse
//  - nascosto del tutto (dal menu Visualizza)

#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Toggle_Button.H>

#include <functional>
#include <string>

namespace ph {

class DockPanel : public Fl_Group {
public:
    enum class Side { Left, Right, Bottom };

    DockPanel(Side side, const char* title, int size);

    Side side() const { return side_; }
    // Dimensione del pannello aperto (larghezza o altezza).
    int openSize() const { return openSize_; }
    static constexpr int kTabSize = 24;
    static constexpr int kHeaderH = 26;

    bool pinned() const { return pinned_; }
    void setPinned(bool p);
    bool expanded() const { return expanded_; }
    void setExpanded(bool e);
    bool hiddenPanel() const { return hidden_; }
    void setHidden(bool h);

    // Spazio occupato nel layout: dimensione aperta se ancorato, linguetta se a scomparsa, 0 se nascosto.
    int layoutSize() const;

    // Area utile per il contenuto (sotto l'intestazione).
    Fl_Group* content() { return content_; }

    // Chiamata quando cambia lo stato: la finestra principale ricalcola il layout.
    std::function<void()> onLayoutChanged;

    int handle(int event) override;
    void draw() override;
    void resize(int x, int y, int w, int h) override;

private:
    static void pinCb(Fl_Widget*, void* self);
    static void hideCb(Fl_Widget*, void* self);
    static void watchMouse(void* self);
    void arrangeChildren();
    void notify();

    Side side_;
    std::string title_;
    int openSize_;
    bool pinned_ = true;
    bool expanded_ = true;
    bool hidden_ = false;
    Fl_Toggle_Button* pinBtn_;
    Fl_Button* hideBtn_;
    Fl_Group* content_;
};

}  // namespace ph
