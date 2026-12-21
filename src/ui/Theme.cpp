// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Theme.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>

namespace ph::theme {

Fl_Color accent() { return fl_rgb_color(47, 111, 222); }
Fl_Color headerTop() { return fl_rgb_color(58, 70, 96); }
Fl_Color headerBottom() { return fl_rgb_color(38, 46, 66); }
Fl_Color panelBg() { return fl_rgb_color(241, 243, 247); }
Fl_Color text() { return fl_rgb_color(30, 35, 45); }
Fl_Color mutedText() { return fl_rgb_color(110, 116, 128); }

namespace {

// Larghezza della riga orizzontale a quota dy dentro un angolo di raggio r.
int inset(int r, int dy) {
    if (r <= 0 || dy >= r) return 0;
    const double d = r - dy - 0.5;
    return static_cast<int>(std::lround(r - std::sqrt(std::max(0.0, double(r) * r - d * d))));
}

Fl_Color mix(Fl_Color a, Fl_Color b, double t) {
    return fl_color_average(b, a, static_cast<float>(std::clamp(t, 0.0, 1.0)));
}

int radiusFor(int w, int h) { return std::max(2, std::min(7, std::min(w, h) / 3)); }

// Pulsante in rilievo: sfumatura chiara, bordo grigio, angoli arrotondati.
void upBox(int x, int y, int w, int h, Fl_Color c) {
    const int r = radiusFor(w, h);
    const Fl_Color base = Fl::box_color(c);
    verticalGradient(x, y, w, h, mix(base, FL_WHITE, 0.55), mix(base, FL_WHITE, 0.05), r);
    roundedFrame(x, y, w, h, r, fl_rgb_color(168, 176, 190));
}

// Pulsante premuto / campo di testo.
void downBox(int x, int y, int w, int h, Fl_Color c) {
    const int r = radiusFor(w, h);
    const Fl_Color base = Fl::box_color(c);
    roundedRect(x, y, w, h, r, base);
    roundedFrame(x, y, w, h, r, fl_rgb_color(160, 168, 182));
    // Leggera ombra interna in alto.
    fl_color(mix(base, FL_BLACK, 0.06));
    fl_xyline(x + r, y + 1, x + w - r - 1);
}

void upFrame(int x, int y, int w, int h, Fl_Color) { roundedFrame(x, y, w, h, radiusFor(w, h), fl_rgb_color(168, 176, 190)); }
void downFrame(int x, int y, int w, int h, Fl_Color) { roundedFrame(x, y, w, h, radiusFor(w, h), fl_rgb_color(160, 168, 182)); }

// Pulsante "attivo" (toggle premuto): pieno nel colore di selezione.
void flatRound(int x, int y, int w, int h, Fl_Color c) { roundedRect(x, y, w, h, radiusFor(w, h), Fl::box_color(c)); }

}  // namespace

void roundedRect(int x, int y, int w, int h, int r, Fl_Color fill) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w, h) / 2);
    fl_color(fill);
    for (int dy = 0; dy < h; ++dy) {
        const int edge = std::min(dy, h - 1 - dy);
        const int in = inset(r, edge);
        fl_xyline(x + in, y + dy, x + w - 1 - in);
    }
}

void roundedFrame(int x, int y, int w, int h, int r, Fl_Color border) {
    if (w <= 1 || h <= 1) return;
    r = std::min(r, std::min(w, h) / 2);
    fl_color(border);
    fl_xyline(x + r, y, x + w - 1 - r);
    fl_xyline(x + r, y + h - 1, x + w - 1 - r);
    fl_yxline(x, y + r, y + h - 1 - r);
    fl_yxline(x + w - 1, y + r, y + h - 1 - r);
    if (r > 0) {
        const int d = 2 * r;
        fl_arc(x, y, d, d, 90, 180);
        fl_arc(x + w - d, y, d, d, 0, 90);
        fl_arc(x, y + h - d, d, d, 180, 270);
        fl_arc(x + w - d, y + h - d, d, d, 270, 360);
    }
}

void verticalGradient(int x, int y, int w, int h, Fl_Color c1, Fl_Color c2, int r) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w, h) / 2);
    for (int dy = 0; dy < h; ++dy) {
        fl_color(mix(c1, c2, h > 1 ? double(dy) / (h - 1) : 0));
        const int edge = std::min(dy, h - 1 - dy);
        const int in = inset(r, edge);
        fl_xyline(x + in, y + dy, x + w - 1 - in);
    }
}

void softShadow(int x, int y, int w, int h, int r) {
    for (int i = 4; i >= 1; --i) roundedRect(x - i + 2, y - i + 3, w + 2 * i - 4, h + 2 * i - 4, r + i, mix(FL_WHITE, FL_BLACK, 0.025 * (5 - i)));
}

void install() {
    Fl::scheme("gtk+");
    Fl::background(241, 243, 247);
    Fl::background2(255, 255, 255);
    Fl::foreground(30, 35, 45);
    Fl::set_color(FL_SELECTION_COLOR, 47, 111, 222);
    Fl::set_color(FL_DARK3, 150, 156, 168);
    // Sostituisce i box standard con versioni arrotondate: vale per pulsanti, menu a tendina,
    // campi di testo, cursori e barre di scorrimento.
    Fl::set_boxtype(FL_UP_BOX, upBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_DOWN_BOX, downBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_THIN_UP_BOX, upBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_THIN_DOWN_BOX, downBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_UP_FRAME, upFrame, 2, 2, 4, 4);
    Fl::set_boxtype(FL_DOWN_FRAME, downFrame, 2, 2, 4, 4);
    Fl::set_boxtype(FL_THIN_UP_FRAME, upFrame, 1, 1, 2, 2);
    Fl::set_boxtype(FL_THIN_DOWN_FRAME, downFrame, 1, 1, 2, 2);
    Fl::set_boxtype(FL_GTK_UP_BOX, upBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_GTK_DOWN_BOX, downBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_GTK_THIN_UP_BOX, upBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_GTK_THIN_DOWN_BOX, downBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_GTK_UP_FRAME, upFrame, 2, 2, 4, 4);
    Fl::set_boxtype(FL_GTK_DOWN_FRAME, downFrame, 2, 2, 4, 4);
    Fl::set_boxtype(FL_GTK_THIN_UP_FRAME, upFrame, 1, 1, 2, 2);
    Fl::set_boxtype(FL_GTK_THIN_DOWN_FRAME, downFrame, 1, 1, 2, 2);
    Fl::set_boxtype(FL_GTK_ROUND_UP_BOX, upBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_GTK_ROUND_DOWN_BOX, downBox, 2, 2, 4, 4);
    Fl::set_boxtype(FL_RFLAT_BOX, flatRound, 1, 1, 2, 2);
}

}  // namespace ph::theme
