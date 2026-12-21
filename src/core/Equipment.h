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
constexpr int kMountCount = 8;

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
    // Libreria personalizzabile.
    std::string photoPath;  // foto scelta dall'utente (vuoto = illustrazione)
    bool custom = false;    // aggiunta dall'utente
    bool modified = false;  // voce di serie modificata dall'utente
    std::string key;        // nome originale delle voci di serie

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
    std::string photoPath;
    bool custom = false;
    bool modified = false;
    std::string key;

    bool isPrime() const { return focalMax <= focalMin; }
    // Apertura massima alla focale indicata (interpolazione per gli zoom).
    double maxApertureAt(double focal) const;
};

class EquipmentDatabase {
public:
    static const EquipmentDatabase& instance();
    // Accesso in scrittura per la libreria personalizzata.
    static EquipmentDatabase& edit();

    const std::vector<Camera>& cameras() const { return cameras_; }
    const std::vector<Lens>& lenses() const { return lenses_; }

    // Indici degli obiettivi compatibili con l'innesto della fotocamera.
    std::vector<int> lensesForCamera(int cameraIndex) const;
    int findCamera(const std::string& displayName) const;
    int findLens(const std::string& name) const;

    // ---- Libreria personalizzata (salvata in libraryDir()/library.txt)
    static std::string libraryDir();
    bool loadLibrary(std::string* error = nullptr);
    // Torna ai dati di serie e rilegge la libreria da disco.
    bool reload(std::string* error = nullptr);
    bool saveLibrary(std::string* error = nullptr) const;
    // Copia una foto nella cartella della libreria e restituisce il nuovo percorso.
    static std::string importPhoto(const std::string& source, const std::string& baseName, std::string* error = nullptr);

    int addCamera(Camera c);  // restituisce l'indice
    int addLens(Lens l);
    void updateCamera(int index, const Camera& c);
    void updateLens(int index, const Lens& l);
    bool removeCamera(int index);  // solo voci personalizzate; almeno una fotocamera resta
    bool removeLens(int index);    // solo voci personalizzate
    void restoreCamera(int index);  // ripristina i dati di serie
    void restoreLens(int index);
    // Incrementato a ogni modifica: chi tiene immagini in cache lo usa per invalidarle.
    int revision() const { return revision_; }

private:
    EquipmentDatabase();
    void loadBuiltins();
    std::vector<Camera> builtinCameras_;
    std::vector<Lens> builtinLenses_;
    int revision_ = 0;
    std::vector<Camera> cameras_;
    std::vector<Lens> lenses_;
};

}  // namespace ph
