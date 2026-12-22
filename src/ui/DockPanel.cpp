// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "DockPanel.h"

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>

#include "Theme.h"

namespace ph {

DockPanel::DockPanel(Side side, const char* title, int size)
    : Fl_Group(0, 0, size, size), side_(side), title_(title), openSize_(size) {
    box(FL_FLAT_BOX);
    color(theme::panelBg());
    pinBtn_ = new Fl_Toggle_Button(0, 0, 70, kHeaderH - 6, "Ancorato");
    pinBtn_->labelsize(11);
    pinBtn_->value(1);
    pinBtn_->tooltip("Ancorato: il pannello resta sempre aperto.\nAuto: si chiude da solo e si riapre al passaggio del mouse.");
    pinBtn_->callback(pinCb, this);
    pinBtn_->selection_color(theme::accent());
    pinBtn_->labelcolor(theme::text());
    hideBtn_ = new Fl_Button(0, 0, kHeaderH - 6, kHeaderH - 6, "\xC3\x97");  // ×
    hideBtn_->labelsize(14);
    hideBtn_->tooltip("Chiudi il pannello (riaprilo dal menu Visualizza)");
    hideBtn_->callback(hideCb, this);
    content_ = new Fl_Group(0, kHeaderH, size, size - kHeaderH);
    content_->box(FL_NO_BOX);
    content_->end();
    end();
    resizable(content_);
}

int DockPanel::layoutSize() const {
    if (hidden_) return 0;
    return pinned_ ? openSize_ : kTabSize;
}

void DockPanel::setPinned(bool p) {
    pinned_ = p;
    pinBtn_->value(p ? 1 : 0);
    pinBtn_->label(p ? "Ancorato" : "Auto");
    pinBtn_->labelcolor(p ? FL_WHITE : theme::text());
    expanded_ = p;
    if (!p) {
        // Appena sganciato resta aperto finché il mouse è sopra.
        expanded_ = true;
        Fl::remove_timeout(watchMouse, this);
        Fl::add_timeout(0.4, watchMouse, this);
    }
    notify();
}

void DockPanel::setExpanded(bool e) {
    if (expanded_ == e) return;
    expanded_ = e;
    if (e && !pinned_) {
        Fl::remove_timeout(watchMouse, this);
        Fl::add_timeout(0.4, watchMouse, this);
    }
    notify();
}

void DockPanel::setHidden(bool h) {
    hidden_ = h;
    if (!h && !pinned_) expanded_ = false;
    notify();
}

void DockPanel::notify() {
    arrangeChildren();
    if (onLayoutChanged) onLayoutChanged();
    redraw();
}

void DockPanel::pinCb(Fl_Widget*, void* self) {
    auto* p = static_cast<DockPanel*>(self);
    p->setPinned(p->pinBtn_->value() != 0);
}

void DockPanel::hideCb(Fl_Widget*, void* self) { static_cast<DockPanel*>(self)->setHidden(true); }

void DockPanel::watchMouse(void* self) {
    auto* p = static_cast<DockPanel*>(self);
    if (p->pinned_ || !p->expanded_ || p->hidden_) return;
    Fl_Window* win = p->window();
    if (!win) return;
    // Non chiudere mentre è aperto un menu a tendina o si sta trascinando qualcosa.
    if (Fl::grab() || Fl::pushed()) {
        Fl::repeat_timeout(0.4, watchMouse, self);
        return;
    }
    int mx, my;
    Fl::get_mouse(mx, my);
    mx -= win->x_root();
    my -= win->y_root();
    const int margin = 12;
    const bool inside = mx >= p->x() - margin && mx < p->x() + p->w() + margin && my >= p->y() - margin &&
                        my < p->y() + p->h() + margin;
    if (inside)
        Fl::repeat_timeout(0.4, watchMouse, self);
    else
        p->setExpanded(false);
}

int DockPanel::handle(int event) {
    const bool collapsed = !pinned_ && !expanded_;
    if (collapsed) {
        switch (event) {
            case FL_ENTER:
            case FL_PUSH:
            case FL_DND_ENTER:
                setExpanded(true);
                return 1;
            case FL_MOVE:
            case FL_DND_DRAG:
                return 1;
            default: break;
        }
    }
    return Fl_Group::handle(event);
}

void DockPanel::resize(int X, int Y, int W, int H) {
    Fl_Widget::resize(X, Y, W, H);  // le posizioni dei figli le calcola arrangeChildren
    arrangeChildren();
}

void DockPanel::arrangeChildren() {
    const bool collapsed = !pinned_ && !expanded_;
    if (collapsed || hidden_) {
        pinBtn_->hide();
        hideBtn_->hide();
        content_->hide();
        return;
    }
    pinBtn_->show();
    hideBtn_->show();
    content_->show();
    const int bh = kHeaderH - 6;
    hideBtn_->resize(x() + w() - bh - 4, y() + 3, bh, bh);
    pinBtn_->resize(hideBtn_->x() - 74, y() + 3, 70, bh);
    content_->resize(x(), y() + kHeaderH, w(), h() - kHeaderH);
}

void DockPanel::draw() {
    const bool collapsed = !pinned_ && !expanded_;
    fl_push_clip(x(), y(), w(), h());
    if (collapsed) {
        if (side_ == Side::Bottom)
            theme::verticalGradient(x(), y(), w(), h(), theme::headerTop(), theme::headerBottom());
        else
            theme::verticalGradient(x(), y(), w(), h(), theme::headerTop(), theme::headerBottom());
        fl_color(FL_WHITE);
        fl_font(FL_HELVETICA_BOLD, 12);
        if (side_ == Side::Bottom) {
            fl_draw(("\xE2\x96\xB2  " + title_).c_str(), x() + 10, y() + h() / 2 + 4);
        } else {
            const int tw = static_cast<int>(fl_width(title_.c_str()));
            fl_draw(90, title_.c_str(), x() + w() / 2 + 4, y() + 20 + tw);
        }
        fl_color(fl_rgb_color(160, 170, 185));
        fl_rect(x(), y(), w(), h());
        fl_pop_clip();
        return;
    }
    // Pannello aperto: se è cambiato solo un figlio (per esempio lo scorrimento delle
    // caratteristiche) si ridisegna solo quello, senza cancellare il resto del pannello.
    if (!(damage() & FL_DAMAGE_ALL)) {
        draw_children();
        fl_pop_clip();
        return;
    }
    // Sfondo, intestazione e figli.
    fl_color(color());
    fl_rectf(x(), y(), w(), h());
    theme::verticalGradient(x(), y(), w(), kHeaderH, theme::headerTop(), theme::headerBottom());
    fl_color(theme::accent());
    fl_rectf(x(), y() + kHeaderH - 2, w(), 2);
    fl_color(FL_WHITE);
    fl_font(FL_HELVETICA_BOLD, 13);
    fl_draw(title_.c_str(), x() + 8, y() + kHeaderH / 2 + 5);
    fl_color(fl_rgb_color(160, 170, 185));
    fl_rect(x(), y(), w(), h());
    if (!pinned_) {
        // Ombra per indicare che il pannello è sovrapposto al piano.
        fl_color(fl_rgb_color(120, 130, 150));
        if (side_ == Side::Left) fl_yxline(x() + w() - 1, y(), y() + h());
        if (side_ == Side::Right) fl_yxline(x(), y(), y() + h());
    }
    draw_children();
    fl_pop_clip();
}

}  // namespace ph
