#pragma once
// Analisi di una foto scattata.
//
// Legge i dati EXIF (diaframma, tempo, ISO, focale, fotocamera) da JPEG e dai RAW basati su TIFF
// (CR2, NEF, ARW, DNG, ORF, RW2, PEF) ed estrae dai RAW l'anteprima JPEG incorporata, che è il JPEG
// sviluppato dalla fotocamera. Sui pixel misura esposizione, alte luci e ombre bruciate, contrasto,
// dominante di colore, nitidezza e rumore, e propone modifiche alle impostazioni e all'attrezzatura
// della scena (potenza o distanza della luce principale, riflettori, bilanciamento del bianco).
//
// La decodifica dei pixel è fatta dall'interfaccia (FLTK): qui arrivano già in RGB a 8 bit.

#include "ai/SettingsEngine.h"
#include "core/Scene.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ph {

struct ExifInfo {
    bool present = false;
    std::string make, model;
    double aperture = 0;      // f/
    double shutterS = 0;      // secondi
    int iso = 0;
    double focalMm = 0;
    double exposureBiasEv = 0;
    int orientation = 1;
};

// Legge gli EXIF da un file JPEG (APP1 "Exif") o da un RAW basato su TIFF.
ExifInfo parseExif(const std::vector<uint8_t>& file);

// Restituisce il JPEG più grande incorporato nel file (anteprima dei RAW), vuoto se non c'è.
std::vector<uint8_t> extractEmbeddedJpeg(const std::vector<uint8_t>& file);

// Vero per le estensioni RAW riconosciute.
bool isRawExtension(const std::string& path);

struct PhotoStats {
    int histLum[256] = {};
    int histR[256] = {}, histG[256] = {}, histB[256] = {};
    double meanLinear = 0;     // luminanza lineare media pesata al centro (0.18 = grigio medio)
    double medianLum = 0;      // 0..255
    double clipHighPct = 0;    // pixel con un canale a 255
    double clipLowPct = 0;     // pixel quasi neri
    double p5 = 0, p95 = 0, p98 = 0;  // percentili della luminanza (0..255)
    double redBlueRatio = 1;   // R/B lineare sui pixel quasi neutri
    double greenTint = 0;      // > 0 verde, < 0 magenta
    double sharpness = 0;      // varianza del laplaciano
    double noiseSigma = 0;     // stima del rumore (livelli su 255)
};

PhotoStats computeStats(const uint8_t* rgb, int width, int height);

// Modifica proposta a un elemento della scena.
struct SceneChange {
    int elementId = -1;
    double newPowerPct = -1;   // < 0 = invariata
    double newX = 0, newY = 0;
    bool move = false;
    std::string description;
};

struct PhotoAnalysis {
    PhotoStats stats;
    ExifInfo exif;
    double exposureCorrectionEv = 0;  // > 0 = serviva più luce
    int suggestedWhiteBalanceK = 0;   // 0 = va bene così
    std::vector<std::string> findings;          // cosa si vede nella foto
    std::vector<std::string> settingSuggestions;  // impostazioni della fotocamera
    std::vector<std::string> assetSuggestions;    // attrezzatura e posizione delle luci
    std::vector<SceneChange> changes;             // applicabili alla scena
    // Impostazioni suggerite per il prossimo scatto (se gli EXIF sono presenti).
    bool hasNewSettings = false;
    double newAperture = 0, newShutterS = 0;
    int newIso = 0;
};

// Analizza i pixel e li confronta con la scena e con il consiglio del motore (può essere non valido).
PhotoAnalysis analyzePhoto(const uint8_t* rgb, int width, int height, const ExifInfo& exif, const Scene& scene,
                           const Recommendation& rec);

// Applica le modifiche proposte alla scena; restituisce quante ne ha applicate.
int applyChanges(Scene& scene, const std::vector<SceneChange>& changes);

}  // namespace ph
