#pragma once
// Tema grafico di photoHelper: palette di colori, pulsanti e campi arrotondati, sfumature.

#include <FL/Enumerations.H>

namespace ph::theme {

// Applica il tema a tutta l'applicazione (da chiamare prima di creare le finestre).
void install();

// Colori principali.
Fl_Color accent();       // blu dei pulsanti attivi e delle selezioni
Fl_Color headerTop();    // intestazioni dei pannelli (sfumatura)
Fl_Color headerBottom();
Fl_Color panelBg();
Fl_Color text();
Fl_Color mutedText();

// Rettangolo con angoli arrotondati pieno e/o bordato.
void roundedRect(int x, int y, int w, int h, int r, Fl_Color fill);
void roundedFrame(int x, int y, int w, int h, int r, Fl_Color border);
// Sfumatura verticale da c1 (in alto) a c2 (in basso), con angoli arrotondati se r > 0.
void verticalGradient(int x, int y, int w, int h, Fl_Color c1, Fl_Color c2, int r = 0);
// Ombra morbida sotto un riquadro (per schede e pannelli sovrapposti).
void softShadow(int x, int y, int w, int h, int r);

}  // namespace ph::theme
