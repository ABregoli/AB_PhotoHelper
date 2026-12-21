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

RenderedShot renderShot(const Scene& scene, const ShotSettings& settings, int width, int height);

// Colore (RGB lineare normalizzato, verde = 1) di una sorgente alla temperatura indicata.
void kelvinToRgb(double kelvin, double rgb[3]);

}  // namespace ph
