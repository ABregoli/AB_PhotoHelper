#include "Scene.h"

#include "Equipment.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace ph {

namespace {
// kind, categoria, id, etichetta, descrizione, emette, flash, lux@1m, GN, K, larghezza, profondità
const ElementKindInfo kKinds[] = {
    {ElementKind::LedPanel, ElementCategory::Light, "led", "Pannello LED", "Luce continua bicolore 60 W", true, false, 4000, 0, 5600, 0.35, 0.10},
    {ElementKind::Softbox, ElementCategory::Light, "softbox", "Softbox", "Luce continua 150 W con softbox 60x90", true, false, 3500, 0, 5600, 0.90, 0.40},
    {ElementKind::Umbrella, ElementCategory::Light, "umbrella", "Ombrello", "Luce continua con ombrello diffusore", true, false, 2500, 0, 5600, 0.90, 0.40},
    {ElementKind::Flash, ElementCategory::Light, "flash", "Flash / Speedlight", "Flash a slitta o da studio", true, true, 0, 45, 5500, 0.20, 0.20},
    {ElementKind::RingLight, ElementCategory::Light, "ringlight", "Ring light", "Anello LED 18\"", true, false, 1500, 0, 5000, 0.45, 0.10},
    {ElementKind::Window, ElementCategory::Light, "window", "Finestra", "Luce naturale da finestra", true, false, 2000, 0, 6000, 1.20, 0.15},
    {ElementKind::FluorescentTube, ElementCategory::Light, "neon", "Neon / tubo fluorescente", "Plafoniera a tubo T8 36 W, luce fredda", true, false, 420, 0, 4000, 1.20, 0.10, false, true},
    {ElementKind::IncandescentBulb, ElementCategory::Light, "incandescenza", "Lampadina a incandescenza", "Lampadina 60 W nuda, luce calda", true, false, 55, 0, 2700, 0.12, 0.12, true, true},
    {ElementKind::LedBulb, ElementCategory::Light, "lampadina_led", "Lampadina LED", "Lampadina LED E27 9 W (806 lm)", true, false, 65, 0, 3000, 0.12, 0.12, true, true},
    {ElementKind::LedStrip, ElementCategory::Light, "striscia_led", "Striscia LED", "Striscia LED 1 m, 14 W/m", true, false, 160, 0, 4000, 1.00, 0.05, false, true},
    {ElementKind::Monitor, ElementCategory::Screen, "monitor", "Schermo / Monitor", "Schermo emissivo (monitor, LED wall)", true, false, 120, 0, 6500, 0.70, 0.10},
    {ElementKind::Diffuser, ElementCategory::Screen, "diffuser", "Pannello diffusore", "Telo diffusore per ammorbidire la luce", false, false, 0, 0, 0, 1.00, 0.05},
    {ElementKind::Reflector, ElementCategory::Screen, "reflector", "Pannello riflettente", "Pannello bianco/argento per schiarire le ombre", false, false, 0, 0, 0, 0.80, 0.05},
    {ElementKind::BlackFlag, ElementCategory::Screen, "flag", "Bandiera nera", "Assorbe luce, aumenta il contrasto", false, false, 0, 0, 0, 0.80, 0.05},
    {ElementKind::Backdrop, ElementCategory::Backdrop, "backdrop", "Fondale", "Fondale in carta o tessuto", false, false, 0, 0, 0, 2.70, 0.10},
    {ElementKind::GreenScreen, ElementCategory::Backdrop, "greenscreen", "Green screen", "Fondale chroma key", false, false, 0, 0, 0, 2.00, 0.10},
    {ElementKind::Person, ElementCategory::Subject, "person", "Persona", "Soggetto ritratto", false, false, 0, 0, 0, 0.50, 0.30},
    {ElementKind::Group, ElementCategory::Subject, "group", "Gruppo", "Gruppo di persone", false, false, 0, 0, 0, 2.00, 1.00},
    {ElementKind::Product, ElementCategory::Subject, "product", "Prodotto", "Oggetto da still life", false, false, 0, 0, 0, 0.30, 0.20},
    {ElementKind::MusicStand, ElementCategory::Prop, "leggio", "Leggio per spartiti", "Leggio musicale regolabile in altezza", false, false, 0, 0, 0, 0.50, 0.40},
    {ElementKind::CustomObject, ElementCategory::Prop, "oggetto", "Oggetto personalizzato", "Forma, misure e colore a scelta", false, false, 0, 0, 0, 0.60, 0.40},
    {ElementKind::ShootPoint, ElementCategory::Camera, "shootpoint", "Punto di scatto", "Fotocamera + obiettivo", false, false, 0, 0, 0, 0.30, 0.20},
};
}  // namespace

static_assert(sizeof(kKinds) / sizeof(kKinds[0]) == static_cast<size_t>(ElementKind::Count), "tabella dei tipi incompleta");

const ElementKindInfo& kindInfo(ElementKind k) { return kKinds[static_cast<int>(k)]; }

const ElementKindInfo* kindInfoById(const std::string& id) {
    for (const auto& k : kKinds)
        if (id == k.id) return &k;
    return nullptr;
}

const char* categoryLabel(ElementCategory c) {
    switch (c) {
        case ElementCategory::Light: return "Luci";
        case ElementCategory::Screen: return "Schermi e modificatori";
        case ElementCategory::Backdrop: return "Fondali";
        case ElementCategory::Subject: return "Soggetti";
        case ElementCategory::Camera: return "Fotocamera";
        case ElementCategory::Prop: return "Oggetti di scena";
    }
    return "";
}

const char* motionLabel(Motion m) {
    switch (m) {
        case Motion::Still: return "Fermo";
        case Motion::Slow: return "Movimento lento";
        case Motion::Fast: return "Movimento rapido";
        case Motion::VeryFast: return "Molto rapido (sport)";
    }
    return "";
}

const char* goalLabel(ShootGoal g) {
    switch (g) {
        case ShootGoal::Portrait: return "Ritratto";
        case ShootGoal::Product: return "Prodotto / still life";
        case ShootGoal::Landscape: return "Paesaggio / architettura";
        case ShootGoal::Sport: return "Sport / azione";
        case ShootGoal::Event: return "Evento / reportage";
        case ShootGoal::Night: return "Notturna";
        case ShootGoal::Video: return "Video";
    }
    return "";
}

const char* ambientLabel(Ambient a) {
    switch (a) {
        case Ambient::Dark: return "Buio (studio a luci spente)";
        case Ambient::DimIndoor: return "Interno poco illuminato";
        case Ambient::BrightIndoor: return "Interno luminoso / ufficio";
        case Ambient::Overcast: return "Esterno nuvoloso";
        case Ambient::Shade: return "Esterno all'ombra";
        case Ambient::Sunny: return "Esterno sole pieno";
    }
    return "";
}

void applyFixture(SceneElement& e, const LightFixture& f) {
    if (const ElementKindInfo* k = kindInfoById(f.kindId)) e.kind = k->kind;
    if (f.isFlash()) e.guideNumber = f.guideNumber;
    else e.outputLux1m = f.outputLux1m;
    e.colorTempK = f.kelvin;
    e.fixture = f.displayName();
}

double ambientLux(Ambient a) {
    switch (a) {
        case Ambient::Dark: return 2;
        case Ambient::DimIndoor: return 80;
        case Ambient::BrightIndoor: return 400;
        case Ambient::Overcast: return 2000;
        case Ambient::Shade: return 8000;
        case Ambient::Sunny: return 80000;
    }
    return 100;
}

Scene::Scene() = default;

int Scene::ambientKelvin() const {
    if (ambientKOverride > 0) return ambientKOverride;
    switch (ambient) {
        case Ambient::Dark: return 3200;
        case Ambient::DimIndoor: return 3200;
        case Ambient::BrightIndoor: return 4000;
        case Ambient::Overcast: return 6500;
        case Ambient::Shade: return 7500;
        case Ambient::Sunny: return 5500;
    }
    return 5500;
}

SceneElement& Scene::add(ElementKind kind, double x, double y) {
    SceneElement e;
    e.id = nextId_++;
    e.kind = kind;
    const ElementKindInfo& info = kindInfo(kind);
    int sameKind = 1;
    for (const auto& o : elements_)
        if (o.kind == kind) ++sameKind;
    e.name = std::string(info.label) + " " + std::to_string(sameKind);
    e.x = x;
    e.y = y;
    e.colorTempK = info.colorTempK ? info.colorTempK : 5600;
    e.outputLux1m = info.outputLux1m;
    e.guideNumber = info.guideNumber;
    if (kind == ElementKind::Group) e.subjectDepthM = 1.0;
    if (kind == ElementKind::Product) e.subjectDepthM = 0.15;
    if (kind == ElementKind::MusicStand) e.objHeightM = 1.1;
    if (kind == ElementKind::ShootPoint) {
        const auto& db = EquipmentDatabase::instance();
        e.cameraIndex = 0;
        auto lenses = db.lensesForCamera(0);
        e.lensIndex = lenses.empty() ? 0 : lenses.front();
        e.focalMm = db.lenses()[e.lensIndex].focalMin;
    }
    elements_.push_back(e);
    return elements_.back();
}

void Scene::remove(int id) {
    elements_.erase(std::remove_if(elements_.begin(), elements_.end(),
                                   [id](const SceneElement& e) { return e.id == id; }),
                    elements_.end());
}

void Scene::clear() {
    elements_.clear();
    nextId_ = 1;
    guidesX.clear();
    guidesY.clear();
}

SceneElement* Scene::find(int id) {
    for (auto& e : elements_)
        if (e.id == id) return &e;
    return nullptr;
}

const SceneElement* Scene::find(int id) const {
    for (const auto& e : elements_)
        if (e.id == id) return &e;
    return nullptr;
}

const SceneElement* Scene::shootPoint() const {
    for (const auto& e : elements_)
        if (e.kind == ElementKind::ShootPoint) return &e;
    return nullptr;
}

// Formato di file semplice, una riga per elemento, campi separati da tabulazione.
bool Scene::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file) return false;
    file << toText();
    return static_cast<bool>(file);
}

std::string Scene::toText() const {
    std::ostringstream out;
    const auto& db = EquipmentDatabase::instance();
    out << "photoHelper-scene\t1\n";
    out << "settings\t" << static_cast<int>(goal) << '\t' << static_cast<int>(ambient) << '\t' << videoFps << '\t'
        << location << '\t' << ambientLuxOverride << '\t' << ambientKOverride << '\n';
    for (const auto& e : elements_) {
        std::string cam, lens;
        if (e.kind == ElementKind::ShootPoint) {
            cam = db.cameras()[e.cameraIndex].displayName();
            lens = db.lenses()[e.lensIndex].name;
        }
        out << "element\t" << e.info().id << '\t' << e.name << '\t' << e.x << '\t' << e.y << '\t'
            << e.angleDeg << '\t' << e.powerPct << '\t' << e.colorTempK << '\t' << e.outputLux1m << '\t'
            << e.guideNumber << '\t' << e.subjectDepthM << '\t' << static_cast<int>(e.motion) << '\t'
            << cam << '\t' << lens << '\t' << e.focalMm << '\t' << (e.tripod ? 1 : 0) << '\t' << e.shape << '\t'
            << e.objWidthM << '\t' << e.objDepthM << '\t' << e.objHeightM << '\t' << e.objColor << '\t' << e.fixture
            << '\n';
    }
    for (double g : guidesX) out << "guida\tx\t" << g << '\n';
    for (double g : guidesY) out << "guida\ty\t" << g << '\n';
    return out.str();
}

namespace {
std::vector<std::string> splitTabs(const std::string& line) {
    std::vector<std::string> parts;
    std::string cur;
    std::istringstream ss(line);
    while (std::getline(ss, cur, '\t')) parts.push_back(cur);
    if (!line.empty() && line.back() == '\t') parts.emplace_back();
    return parts;
}
}  // namespace

bool Scene::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    if (!std::getline(in, line) || line.rfind("photoHelper-scene", 0) != 0) return false;
    const auto& db = EquipmentDatabase::instance();
    Scene loaded;
    try {
        while (std::getline(in, line)) {
            auto p = splitTabs(line);
            if (p.empty()) continue;
            if (p[0] == "settings" && p.size() >= 4) {
                loaded.goal = static_cast<ShootGoal>(std::stoi(p[1]));
                loaded.ambient = static_cast<Ambient>(std::stoi(p[2]));
                loaded.videoFps = std::stoi(p[3]);
                if (p.size() >= 7) {
                    loaded.location = p[4];
                    loaded.ambientLuxOverride = std::stod(p[5]);
                    loaded.ambientKOverride = std::stoi(p[6]);
                }
            } else if (p[0] == "guida" && p.size() >= 3) {
                (p[1] == "x" ? loaded.guidesX : loaded.guidesY).push_back(std::stod(p[2]));
            } else if (p[0] == "element" && p.size() >= 16) {
                const ElementKindInfo* info = kindInfoById(p[1]);
                if (!info) continue;
                SceneElement& e = loaded.add(info->kind, std::stod(p[3]), std::stod(p[4]));
                e.name = p[2];
                e.angleDeg = std::stod(p[5]);
                e.powerPct = std::stod(p[6]);
                e.colorTempK = std::stoi(p[7]);
                e.outputLux1m = std::stod(p[8]);
                e.guideNumber = std::stod(p[9]);
                e.subjectDepthM = std::stod(p[10]);
                e.motion = static_cast<Motion>(std::stoi(p[11]));
                if (e.kind == ElementKind::ShootPoint) {
                    int ci = db.findCamera(p[12]);
                    int li = db.findLens(p[13]);
                    if (ci >= 0) e.cameraIndex = ci;
                    if (li >= 0 && db.lenses()[li].mount == db.cameras()[e.cameraIndex].mount) e.lensIndex = li;
                    e.focalMm = std::stod(p[14]);
                    e.tripod = p[15] == "1";
                }
                if (p.size() >= 21) {  // oggetti di scena (dalla versione con oggetti personalizzati)
                    e.shape = std::stoi(p[16]);
                    e.objWidthM = std::stod(p[17]);
                    e.objDepthM = std::stod(p[18]);
                    e.objHeightM = std::stod(p[19]);
                    e.objColor = static_cast<unsigned>(std::stoul(p[20]));
                }
                if (p.size() >= 22) e.fixture = p[21];  // modello del catalogo luci
            }
        }
    } catch (const std::exception&) {
        return false;
    }
    *this = loaded;
    return true;
}

}  // namespace ph
