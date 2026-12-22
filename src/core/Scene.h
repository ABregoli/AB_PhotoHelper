#pragma once
// Modello della scena: elementi fotografici disposti sul piano (coordinate in metri).

#include <string>
#include <vector>

namespace ph {

enum class ElementKind {
    // Luci
    LedPanel,
    Softbox,
    Umbrella,
    Flash,
    RingLight,
    Window,
    // Luci commerciali (illuminazione di ambienti)
    FluorescentTube,
    IncandescentBulb,
    LedBulb,
    LedStrip,
    // Schermi e modificatori
    Monitor,
    Diffuser,
    Reflector,
    BlackFlag,
    // Fondali
    Backdrop,
    GreenScreen,
    // Soggetti
    Person,
    Group,
    Product,
    // Oggetti di scena
    MusicStand,
    CustomObject,
    // Punto di scatto
    ShootPoint,
    Count
};

enum class ElementCategory { Light, Screen, Backdrop, Subject, Camera, Prop };

struct ElementKindInfo {
    ElementKind kind;
    ElementCategory category;
    const char* id;          // identificatore stabile (salvataggio / drag and drop)
    const char* label;       // nome mostrato
    const char* description; // descrizione breve
    bool emitsLight;
    bool isFlash;
    double outputLux1m;      // illuminamento a 1 m alla massima potenza (luci continue)
    double guideNumber;      // numero guida a ISO 100 in metri (flash)
    int colorTempK;
    double widthM;           // ingombro sul piano
    double depthM;
    bool omnidirectional = false;  // lampadine nude: emettono in tutte le direzioni
    bool commercial = false;       // luce d'ambiente commerciale (CRI basso, possibile sfarfallio)
};

const ElementKindInfo& kindInfo(ElementKind k);
const ElementKindInfo* kindInfoById(const std::string& id);
const char* categoryLabel(ElementCategory c);

enum class Motion { Still, Slow, Fast, VeryFast };
const char* motionLabel(Motion m);

struct SceneElement {
    int id = 0;
    ElementKind kind = ElementKind::LedPanel;
    std::string name;
    double x = 0, y = 0;       // metri
    double angleDeg = 0;       // direzione (0 = verso destra, senso antiorario)
    // Luci
    double powerPct = 100;
    int colorTempK = 5600;
    double outputLux1m = 0;
    double guideNumber = 0;
    // Soggetti
    double subjectDepthM = 0.3;  // profondità da tenere a fuoco
    Motion motion = Motion::Still;
    // Punto di scatto
    int cameraIndex = 0;
    int lensIndex = 0;
    double focalMm = 50;
    bool tripod = false;
    // Oggetti di scena (oggetto personalizzabile; il leggio usa solo l'altezza)
    int shape = 0;              // 0 = parallelepipedo, 1 = cilindro
    double objWidthM = 0.6, objDepthM = 0.4, objHeightM = 0.8;
    unsigned objColor = 0x8C7A6A;  // RGB
    std::string fixture;           // modello del catalogo luci (vuoto = generico)

    const ElementKindInfo& info() const { return kindInfo(kind); }
    // Ingombro reale sul piano (per l'oggetto personalizzabile dipende dalle misure scelte).
    double widthM() const { return kind == ElementKind::CustomObject ? objWidthM : info().widthM; }
    double depthM() const { return kind == ElementKind::CustomObject ? objDepthM : info().depthM; }
    // Quanto della luce arriva in una direzione: f = coseno tra asse della luce e direzione.
    double directionFactor(double f) const {
        if (info().omnidirectional) return 1.0;
        return f > 0 ? 0.25 + 0.75 * f : 0.03;
    }
};

enum class ShootGoal { Portrait, Product, Landscape, Sport, Event, Night, Video };
const char* goalLabel(ShootGoal g);

enum class Ambient { Dark, DimIndoor, BrightIndoor, Overcast, Shade, Sunny };
const char* ambientLabel(Ambient a);
double ambientLux(Ambient a);

struct LightFixture;
// Applica a una luce i dati di un modello del catalogo (tipo, potenza, temperatura colore).
void applyFixture(SceneElement& e, const LightFixture& f);

class Scene {
public:
    Scene();

    SceneElement& add(ElementKind kind, double x, double y);
    void remove(int id);
    void clear();
    SceneElement* find(int id);
    const SceneElement* find(int id) const;
    const SceneElement* shootPoint() const;

    std::vector<SceneElement>& elements() { return elements_; }
    const std::vector<SceneElement>& elements() const { return elements_; }

    ShootGoal goal = ShootGoal::Portrait;
    Ambient ambient = Ambient::DimIndoor;
    int videoFps = 25;
    // Ambiente predefinito scelto (vuoto = si usa "ambient"); sostituisce la luce ambiente.
    std::string location;
    double ambientLuxOverride = -1;
    int ambientKOverride = 0;

    double ambientLuxValue() const { return ambientLuxOverride >= 0 ? ambientLuxOverride : ambientLux(ambient); }
    int ambientKelvin() const;

    // Guide del piano di lavoro (righelli): linee verticali a x costante e orizzontali a y costante, in metri.
    std::vector<double> guidesX, guidesY;

    // Contenuto del file .phs (usato anche per capire se la scena è cambiata dall'ultimo salvataggio).
    std::string toText() const;
    bool save(const std::string& path) const;
    bool load(const std::string& path);

private:
    std::vector<SceneElement> elements_;
    int nextId_ = 1;
};

}  // namespace ph
