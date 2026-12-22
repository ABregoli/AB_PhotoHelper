#pragma once
// Database dell'attrezzatura: fotocamere economiche più diffuse e obiettivi compatibili.
// I valori sono indicativi (schede tecniche dei produttori, prezzi medi del nuovo/usato in EUR).

#include <istream>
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

// Illuminatore o lampadina di un produttore. "kindId" è l'identificatore del tipo di elemento sul
// piano (led, softbox, umbrella, flash, ringlight, neon, incandescenza, lampadina_led, striscia_led).
// Luci continue: illuminamento a 1 m alla massima potenza (con il modificatore tipico); flash: numero guida.
struct LightFixture {
    std::string brand;
    std::string model;
    std::string kindId;
    double powerW = 0;
    double outputLux1m = 0;
    double guideNumber = 0;
    int kelvin = 5600;        // temperatura predefinita
    int kelvinMin = 0;        // 0 = fissa
    int kelvinMax = 0;
    int cri = 90;
    int priceEur = 0;
    std::string notes;
    std::string photoPath;
    bool custom = false;
    bool modified = false;
    std::string key;

    std::string displayName() const { return brand + " " + model; }
    bool isFlash() const { return kindId == "flash"; }
};

class EquipmentDatabase {
public:
    static const EquipmentDatabase& instance();
    // Accesso in scrittura per la libreria personalizzata.
    static EquipmentDatabase& edit();

    const std::vector<Camera>& cameras() const { return cameras_; }
    const std::vector<Lens>& lenses() const { return lenses_; }
    const std::vector<LightFixture>& lights() const { return lights_; }
    // Produttori delle luci in ordine alfabetico.
    std::vector<std::string> lightBrands() const;
    int findLight(const std::string& displayName) const;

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

    // ---- Catalogo aggiornabile da Internet (libraryDir()/catalogo.txt): voci di serie nuove o corrette.
    static std::string catalogPath();
    static const char* catalogUrl();
    // Scrive tutte le voci di serie nel formato del catalogo (per pubblicarle nel repository).
    bool writeCatalog(const std::string& path) const;
    // Controlla un catalogo scaricato: numero di voci per tipo; false se il file non è valido.
    static bool inspectCatalog(const std::string& path, int& cameras, int& lenses, int& lights);

    int addLight(LightFixture l);
    void updateLight(int index, const LightFixture& l);
    bool removeLight(int index);   // solo voci personalizzate
    void restoreLight(int index);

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
    void loadBuiltinLights();
    void mergeCatalog();
    bool readEntries(std::istream& in, bool catalog);
    std::vector<LightFixture> builtinLights_;
    std::vector<LightFixture> lights_;
    std::vector<Camera> builtinCameras_;
    std::vector<Lens> builtinLenses_;
    int revision_ = 0;
    std::vector<Camera> cameras_;
    std::vector<Lens> lenses_;
};

}  // namespace ph
