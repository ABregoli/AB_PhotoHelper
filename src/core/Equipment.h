#pragma once
// Database dell'attrezzatura: fotocamere economiche più diffuse e obiettivi compatibili.
// I valori sono indicativi (schede tecniche dei produttori, prezzi medi del nuovo/usato in EUR).

#include <string>
#include <vector>

namespace ph {

enum class Mount {
    CanonEF,   // Canon EF / EF-S (reflex APS-C)
    CanonRF,   // Canon RF / RF-S (mirrorless)
    NikonF,    // Nikon F (reflex)
    NikonZ,    // Nikon Z
    SonyE,     // Sony E / FE
    FujiX,     // Fujifilm X
    MFT,       // Micro Quattro Terzi
    LMount     // L-Mount (Panasonic / Sigma / Leica)
};

const char* mountName(Mount m);

struct Camera {
    std::string brand;
    std::string model;
    Mount mount;
    std::string sensorFormat;  // "APS-C", "Full Frame", "MFT"
    double sensorWidthMm;
    double sensorHeightMm;
    double megapixels;
    int baseIso;
    int maxIso;            // ISO massimo nativo
    int usableIso;         // ISO oltre il quale il rumore diventa evidente
    bool ibis;             // stabilizzazione sul sensore
    double ibisStops;
    double maxShutter;     // tempo più breve (s), es. 1/4000
    double flashSync;      // tempo di sincro flash (s)
    std::string video;     // risoluzione/frame rate massimi
    int priceEur;

    std::string displayName() const { return brand + " " + model; }
    double cropFactor() const;
    double pixelPitchUm() const;
    // Diametro del circolo di confusione (mm) per la profondità di campo.
    double circleOfConfusionMm() const { return 0.03 / cropFactor(); }
};

struct Lens {
    std::string name;
    Mount mount;
    double focalMin;      // mm
    double focalMax;      // mm (uguale a focalMin per le ottiche fisse)
    double apertureWide;  // f/ massimo alla focale minima
    double apertureTele;  // f/ massimo alla focale massima
    double apertureMin;   // f/ minimo (diaframma più chiuso)
    bool stabilized;
    double isStops;
    double minFocusM;
    int priceEur;

    bool isPrime() const { return focalMax <= focalMin; }
    // Apertura massima alla focale indicata (interpolazione per gli zoom).
    double maxApertureAt(double focal) const;
};

class EquipmentDatabase {
public:
    static const EquipmentDatabase& instance();

    const std::vector<Camera>& cameras() const { return cameras_; }
    const std::vector<Lens>& lenses() const { return lenses_; }

    // Indici degli obiettivi compatibili con l'innesto della fotocamera.
    std::vector<int> lensesForCamera(int cameraIndex) const;
    int findCamera(const std::string& displayName) const;
    int findLens(const std::string& name) const;

private:
    EquipmentDatabase();
    std::vector<Camera> cameras_;
    std::vector<Lens> lenses_;
};

}  // namespace ph
