#pragma once
// Anteprima simulata dello scatto, vista dal punto di scatto.
//
// La scena viene ricostruita in 3D in modo semplificato (pavimento, fondali, persone, prodotti,
// luci e pannelli) e illuminata con lo stesso modello del motore. L'immagine "lineare" del sensore
// viene poi sviluppata in due modi:
//   - RAW:   curva piatta, nessuna saturazione o nitidezza aggiunta, rumore non filtrato e circa
//            1 stop di margine in più nelle alte luci; esposizione e bilanciamento del bianco
//            si possono correggere dopo lo scatto senza perdite.
//   - JPEG:  come lo produce la fotocamera: bilanciamento applicato, curva a S, saturazione,
//            riduzione rumore e nitidezza; le alte luci oltre il bianco sono perse.
// Simula anche profondità di campo (sfocato), mosso, rumore ISO e dominanti di colore.

#include "ai/SettingsEngine.h"
#include "core/Scene.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ph {

struct ShotSettings {
    double aperture = 2.8;
    double shutterS = 1.0 / 125;
    int iso = 100;
    int whiteBalanceK = 5500;
    double rawExposureEv = 0;  // compensazione in sviluppo del RAW
    int rawWhiteBalanceK = 0;  // 0 = come allo scatto
};

struct RenderedShot {
    int width = 0, height = 0;
    std::vector<uint8_t> raw;   // RGB 8 bit, sviluppo neutro del RAW
    std::vector<uint8_t> jpeg;  // RGB 8 bit, JPEG della fotocamera
    double clippedJpegPct = 0;  // alte luci bruciate nel JPEG
    double clippedRawPct = 0;   // alte luci bruciate anche nel RAW
    std::vector<std::string> notes;
};

// Immagine lineare del sensore, già con sfocato, mosso e rumore: dipende da diaframma, tempo e ISO,
// non dal bilanciamento del bianco né dallo sviluppo del RAW. Così, cambiando solo questi, basta
// rifare develop() senza ricalcolare la scena.
struct LinearShot {
    int width = 0, height = 0;
    std::vector<float> lin;    // RGB lineare, 0.18 = grigio medio
    std::vector<float> noise;  // rumore del sensore per ogni campione
    std::vector<std::string> notes;
    std::string backend;       // dove è stata calcolata la scena: "GPU: <scheda>" o "CPU (n thread)"
};

// supersample: campioni per lato di ogni pixel (1..4) per bordi senza scalettature.
LinearShot renderLinear(const Scene& scene, const ShotSettings& settings, int width, int height, int supersample = 1);
RenderedShot develop(const LinearShot& shot, const ShotSettings& settings);
RenderedShot renderShot(const Scene& scene, const ShotSettings& settings, int width, int height, int supersample = 1);

// Colore (RGB lineare normalizzato, verde = 1) di una sorgente alla temperatura indicata.
void kelvinToRgb(double kelvin, double rgb[3]);

}  // namespace ph
