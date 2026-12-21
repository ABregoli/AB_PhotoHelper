#pragma once
// Immagini di alta qualità per la libreria dell'attrezzatura.
//
// - Le illustrazioni vettoriali vengono disegnate a 4x in un buffer fuori schermo e poi ridotte
//   con media per aree: bordi e curve risultano levigati (antialiasing) su Windows e Linux.
// - Le foto personalizzate (PNG, JPEG, BMP...) vengono ridotte con lo stesso filtro, che è molto più
//   nitido del ridimensionamento "nearest neighbour" di FLTK.
// Tutto viene tenuto in cache e invalidato quando la libreria cambia.

#include "core/Equipment.h"
#include "core/Scene.h"

#include <FL/Fl_RGB_Image.H>

#include <functional>
#include <string>

namespace ph::images {

// Da chiamare una volta all'avvio (registra i formati immagine di FLTK).
void init();

// Disegna con `draw` (coordinate 0,0 - w,h moltiplicate per il fattore) e restituisce l'immagine levigata.
Fl_RGB_Image* renderSmooth(const std::string& key, int w, int h, Fl_Color background,
                           const std::function<void(int x, int y, int w, int h)>& draw);

// Icona di un tipo di elemento.
Fl_RGB_Image* kindIcon(ElementKind kind, int size, Fl_Color background);
// Fotocamera + obiettivo: usa la foto personalizzata della fotocamera se presente, altrimenti l'illustrazione.
Fl_RGB_Image* cameraImage(int cameraIndex, int lensIndex, double focalMm, int w, int h, Fl_Color background);
// Obiettivo da solo: foto personalizzata o illustrazione montata su un corpo neutro.
Fl_RGB_Image* lensImage(int lensIndex, int cameraIndex, int w, int h, Fl_Color background);
// Foto da file ridotta per stare in w x h (mantiene le proporzioni); nullptr se non leggibile.
Fl_RGB_Image* photo(const std::string& path, int w, int h, Fl_Color background);

// Fattore di sovracampionamento usato per le illustrazioni (per lo spessore delle linee).
int superSample();

void clear();

}  // namespace ph::images
