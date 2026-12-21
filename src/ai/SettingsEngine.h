#pragma once
// Motore "AI" di photoHelper.
//
// Combina un modello fisico della luce (legge dell'inverso del quadrato, numero guida dei flash,
// esposizione EV) con un sistema esperto di regole fotografiche (tempo di sicurezza, profondità di
// campo, diffrazione, rumore ISO, regola dei 180° per il video). Le regole diventano termini di una
// funzione di costo e il motore cerca la combinazione diaframma / tempo / ISO che la minimizza tra
// tutti i valori a 1/3 di stop disponibili per la fotocamera e l'obiettivo scelti.

#include "core/Equipment.h"
#include "core/Scene.h"

#include <string>
#include <vector>

namespace ph {

struct ExposureCandidate {
    double aperture = 0;
    double shutterS = 0;
    int iso = 0;
    double exposureErrorEv = 0;  // > 0 sovraesposto, < 0 sottoesposto
    double cost = 0;
};

struct LightContribution {
    std::string name;
    double lux = 0;          // luci continue: illuminamento sul soggetto
    double flashAperture = 0; // flash: diaframma corretto a ISO 100
    int colorTempK = 0;
    bool flash = false;
};

struct Recommendation {
    bool valid = false;
    std::string error;

    // Impostazioni consigliate
    double aperture = 0;
    double shutterS = 0;
    int iso = 0;
    int whiteBalanceK = 5600;
    double exposureErrorEv = 0;
    double confidence = 0;  // 0..1
    bool flashMode = false;

    std::string focusMode;
    std::string meteringMode;
    std::string driveMode;
    std::string stabilization;
    std::string fileFormat;
    std::string exposureMode;

    // Analisi della scena
    std::string subjectName;
    double subjectDistanceM = 0;
    double subjectLux = 0;
    double ev100 = 0;
    double focalMm = 0;
    double equivalentFocalMm = 0;
    double fovHorizontalDeg = 0;
    double frameWidthM = 0;
    double dofNearM = 0;
    double dofFarM = 0;  // < 0 = infinito
    double hyperfocalM = 0;
    std::string lightingRatio;

    std::vector<LightContribution> lights;
    std::vector<ExposureCandidate> alternatives;
    std::vector<std::string> notes;

    // Dove è stato eseguito il calcolo ("CPU" o "GPU: <dispositivo>") e quante combinazioni.
    std::string computeBackend;
    int candidatesEvaluated = 0;
};

class SettingsEngine {
public:
    Recommendation compute(const Scene& scene) const;

    // Funzioni di supporto esposte per i test e per l'interfaccia.
    static std::string formatShutter(double seconds);
    static std::string formatAperture(double n);
    static double hyperfocal(double focalMm, double aperture, double cocMm);
    // Restituisce vicino/lontano (m); lontano < 0 indica infinito.
    static void depthOfField(double focalMm, double aperture, double cocMm, double distM, double& nearM,
                             double& farM);
    static double horizontalFov(double focalMm, double sensorWidthMm);
};

}  // namespace ph
