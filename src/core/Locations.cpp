#include "Locations.h"

#include <cmath>

namespace ph {

namespace {
using K = ElementKind;
constexpr double kPi = 3.14159265358979323846;
}  // namespace

const std::vector<LocationPreset>& locationPresets() {
    // Valori tipici di illuminamento (lux) e temperatura colore della luce ambiente.
    static const std::vector<LocationPreset> presets = {
        {"studio", "Studio fotografico", "Luce ambiente spenta, schema a tre luci con fondale", 2, 5600,
         ShootGoal::Portrait, false,
         {{K::Backdrop, 4.6, 0, 0, 0, false}, {K::Person, 3.2, 0, 0, 0, false}, {K::Softbox, 2.2, -1.2, 70, 0, true},
          {K::Umbrella, 2.2, 1.3, 35, 0, true}, {K::LedPanel, 4.2, -1.0, 40, 0, true}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"campo_sole", "Campo aperto, sole", "Pieno sole di giorno, pannello riflettente per le ombre", 60000, 5500,
         ShootGoal::Portrait, false,
         {{K::Person, 4, 0, 0, 0, false}, {K::Reflector, 3.2, 1.2, 0, 0, true}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"campo_tramonto", "Campo al tramonto", "Golden hour: luce calda e radente", 1500, 3500, ShootGoal::Portrait, false,
         {{K::Person, 4, 0, 0, 0, false}, {K::Reflector, 3.2, 1.2, 0, 0, true}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"bosco", "Bosco / ombra aperta", "Luce morbida e fredda filtrata dagli alberi", 4000, 7000, ShootGoal::Portrait, false,
         {{K::Person, 3.5, 0, 0, 0, false}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"spiaggia", "Spiaggia", "Sole forte e sabbia che riflette", 100000, 5800, ShootGoal::Portrait, false,
         {{K::Person, 4, 0, 0, 0, false}, {K::Diffuser, 3.4, -0.6, 0, 0, true}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"chiesa", "Chiesa", "Interno scuro, luce dalle vetrate e lampade calde", 60, 3200, ShootGoal::Event, false,
         {{K::Person, 6, 0, 0, 0, false}, {K::Window, 6, -3, 60, 6000, true}, {K::Window, 8, 3, 40, 6000, true},
          {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"casa_giorno", "Interno casa, giorno", "Soggiorno illuminato da una finestra", 250, 4800, ShootGoal::Portrait, false,
         {{K::Person, 3, 0, 0, 0, false}, {K::Window, 2.5, -2, 80, 6000, true}, {K::Reflector, 3, 1, 0, 0, true},
          {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"casa_sera", "Interno casa, sera", "Lampade domestiche calde e poca luce", 50, 2800, ShootGoal::Event, false,
         {{K::Person, 3, 0, 0, 0, false}, {K::LedPanel, 2, -1.3, 30, 3000, true}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"cantina", "Cantina", "Ambiente molto buio con luce artificiale calda", 10, 2700, ShootGoal::Product, true,
         {{K::Product, 2, 0, 0, 0, false}, {K::LedPanel, 1.2, -1, 50, 2900, true}, {K::BlackFlag, 2.6, 0.8, 0, 0, false},
          {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"ufficio", "Ufficio", "Neon e luce mista da finestre", 450, 4000, ShootGoal::Portrait, false,
         {{K::Person, 3, 0, 0, 0, false}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"palestra", "Palestra / palazzetto", "Luce artificiale uniforme, azione veloce", 800, 4500, ShootGoal::Sport, false,
         {{K::Person, 12, 0, 0, 0, false}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"teatro", "Teatro / palco", "Fari puntati sul palco, platea buia", 300, 3200, ShootGoal::Event, false,
         {{K::Person, 10, 0, 0, 0, false}, {K::LedPanel, 8, -2, 100, 3200, true}, {K::LedPanel, 8, 2, 80, 3200, true},
          {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"concerto", "Concerto", "Luci colorate e forti contrasti", 100, 3200, ShootGoal::Event, false,
         {{K::Person, 9, 0, 0, 0, false}, {K::LedPanel, 7, -1.5, 100, 6500, true}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"matrimonio", "Sala ricevimenti", "Luci calde della sala, flash di schiarita", 150, 3000, ShootGoal::Event, false,
         {{K::Group, 4, 0, 0, 0, false}, {K::Flash, 0.4, -0.4, 25, 0, true}, {K::ShootPoint, 0, 0, 0, 0, true}}},
        {"citta_notte", "Città di notte", "Lampioni e insegne, scatto su treppiede", 15, 3200, ShootGoal::Night, true,
         {{K::ShootPoint, 0, 0, 0, 0, false}}},
    };
    return presets;
}

const LocationPreset* findLocation(const std::string& id) {
    for (const auto& p : locationPresets())
        if (id == p.id) return &p;
    return nullptr;
}

void applyLocationLight(Scene& scene, const LocationPreset& p) {
    scene.location = p.id;
    scene.ambientLuxOverride = p.ambientLux;
    scene.ambientKOverride = p.ambientK;
}

void loadLocation(Scene& scene, const LocationPreset& p) {
    scene.clear();
    scene.goal = p.goal;
    applyLocationLight(scene, p);
    double sx = 3, sy = 0;
    for (const auto& le : p.elements)
        if (kindInfo(le.kind).category == ElementCategory::Subject) {
            sx = le.x;
            sy = le.y;
            break;
        }
    for (const auto& le : p.elements) {
        SceneElement& e = scene.add(le.kind, le.x, le.y);
        if (le.powerPct > 0) e.powerPct = le.powerPct;
        if (le.colorTempK > 0) e.colorTempK = le.colorTempK;
        if (le.aimAtSubject) e.angleDeg = std::atan2(sy - e.y, sx - e.x) * 180.0 / kPi;
        if (kindInfo(le.kind).category == ElementCategory::Subject) e.angleDeg = 180;
        if (le.kind == ElementKind::Backdrop) e.angleDeg = 180;
        if (le.kind == ElementKind::ShootPoint) e.tripod = p.tripod;
    }
}

}  // namespace ph
