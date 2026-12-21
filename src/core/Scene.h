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
    // Punto di scatto
    ShootPoint,
    Count
};

enum class ElementCategory { Light, Screen, Backdrop, Subject, Camera };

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

    const ElementKindInfo& info() const { return kindInfo(kind); }
};

enum class ShootGoal { Portrait, Product, Landscape, Sport, Event, Night, Video };
const char* goalLabel(ShootGoal g);

enum class Ambient { Dark, DimIndoor, BrightIndoor, Overcast, Shade, Sunny };
const char* ambientLabel(Ambient a);
double ambientLux(Ambient a);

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
