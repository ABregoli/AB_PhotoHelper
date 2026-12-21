#include "AiPrompt.h"

#include "core/Equipment.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ph {

const char* const kAiAnswerEnd = "<fine>";

namespace {
std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}

std::string lower(const char* s) {
    std::string t = s;
    if (!t.empty() && t[0] >= 'A' && t[0] <= 'Z') t[0] = static_cast<char>(t[0] - 'A' + 'a');
    return t;
}

// Apertura massima dell'obiettivo alla focale indicata (interpolazione tra grandangolo e tele).
double maxApertureAt(const Lens& l, double focal) {
    if (l.focalMax <= l.focalMin) return l.apertureWide;
    const double t = std::clamp((focal - l.focalMin) / (l.focalMax - l.focalMin), 0.0, 1.0);
    return l.apertureWide + (l.apertureTele - l.apertureWide) * t;
}

// Posizione della luce rispetto al soggetto visto dal punto di scatto.
const char* lightSide(const SceneElement& l, const SceneElement& subj, const SceneElement& cam) {
    const double vx = cam.x - subj.x, vy = cam.y - subj.y;  // dal soggetto verso la fotocamera
    const double lx = l.x - subj.x, ly = l.y - subj.y;
    const double n1 = std::hypot(vx, vy), n2 = std::hypot(lx, ly);
    if (n1 < 1e-6 || n2 < 1e-6) return "sul soggetto";
    const double c = (vx * lx + vy * ly) / (n1 * n2);
    return c > 0.7 ? "frontale" : c > 0.0 ? "a 45 gradi" : c > -0.5 ? "laterale" : "dietro";
}
}  // namespace

std::string aiScenePrompt(const Scene& scene, const Recommendation& a) {
    const auto& db = EquipmentDatabase::instance();
    const SceneElement* cam = scene.shootPoint();
    std::string s;
    s += "Scatto: " + lower(goalLabel(scene.goal));
    if (scene.goal == ShootGoal::Video) s += fmt(", %.0f fps", scene.videoFps);
    s += "\n";
    s += "Luce ambiente: " + fmt("%.0f lux", scene.ambientLuxValue()) + fmt(", %.0f K\n", scene.ambientKelvin());
    if (cam && cam->cameraIndex >= 0 && cam->cameraIndex < static_cast<int>(db.cameras().size()) && cam->lensIndex >= 0 &&
        cam->lensIndex < static_cast<int>(db.lenses().size())) {
        const Camera& c = db.cameras()[cam->cameraIndex];
        const Lens& l = db.lenses()[cam->lensIndex];
        s += "Fotocamera: sensore " + c.sensorFormat + fmt(" (crop %.1f)", c.cropFactor()) +
             fmt(", ISO %.0f", c.baseIso) + fmt("-%.0f", c.maxIso) + fmt(", pulito fino a %.0f", c.usableIso) +
             (c.ibis ? fmt(", IBIS %.0f stop", c.ibisStops) : std::string(", senza IBIS")) + ", tempo minimo " +
             SettingsEngine::formatShutter(c.maxShutter) + ", sincro flash " + SettingsEngine::formatShutter(c.flashSync) + "\n";
        s += "Obiettivo: " + fmt("%.0f mm", a.focalMm) + fmt(" (equivalente %.0f mm)", a.equivalentFocalMm) +
             ", apertura massima " + SettingsEngine::formatAperture(maxApertureAt(l, a.focalMm)) + ", minima " +
             SettingsEngine::formatAperture(l.apertureMin) +
             (l.stabilized ? fmt(", stabilizzato %.0f stop", l.isStops) : std::string(", non stabilizzato")) + "\n";
        s += std::string("Treppiede: ") + (cam->tripod ? "si" : "no") + "\n";
    }
    // Soggetto principale (quello analizzato dal motore).
    const SceneElement* subj = nullptr;
    for (const auto& e : scene.elements())
        if (e.info().category == ElementCategory::Subject && (!subj || e.name == a.subjectName)) subj = &e;
    if (subj) {
        s += std::string("Soggetto: ") + lower(subj->info().label) + fmt(" a %.1f m", a.subjectDistanceM) + ", " +
             lower(motionLabel(subj->motion)) + fmt(", profondita %.2f m\n", subj->subjectDepthM);
    }
    // Luci: tipo, posizione, potenza, temperatura e contributo sul soggetto.
    int n = 0;
    for (const auto& e : scene.elements()) {
        const auto& info = e.info();
        if (!info.emitsLight) continue;
        std::string line = std::string("Luce: ") + lower(info.label);
        if (subj && cam) line += std::string(", ") + lightSide(e, *subj, *cam);
        if (subj) line += fmt(", %.1f m", std::hypot(e.x - subj->x, e.y - subj->y));
        line += fmt(", potenza %.0f%%", e.powerPct) + fmt(", %.0f K", info.isFlash ? 5500 : e.colorTempK);
        for (const auto& lc : a.lights)
            if (lc.name == e.name) {
                line += lc.flash ? ", flash f/" + fmt("%.1f a ISO 100", lc.flashAperture) : fmt(", %.0f lux sul soggetto", lc.lux);
                break;
            }
        s += line + "\n";
        if (++n >= 6) break;
    }
    if (n == 0) s += "Luci: nessuna, solo luce ambiente\n";
    s += fmt("Luce totale sul soggetto: %.0f lux", a.subjectLux) + fmt(" (EV100 %.1f)\n", a.ev100);
    return s;
}

std::string aiAnswer(const Recommendation& r) {
    std::string s = "Diaframma " + SettingsEngine::formatAperture(r.aperture) + " | Tempo " +
                    SettingsEngine::formatShutter(r.shutterS) + " | ISO " + std::to_string(r.iso) + " | Bianco " +
                    std::to_string(r.whiteBalanceK) + " K\n";
    s += "Fuoco: " + r.focusMode + " | Scatto: " + r.driveMode + (r.flashMode ? " | Flash: si" : " | Flash: no") + "\n";
    // Un consiglio generale (senza nomi degli elementi, che il modello non conosce).
    for (const auto& n : r.notes)
        if (n.find('"') == std::string::npos && n.size() < 220) {
            s += "Nota: " + n + "\n";
            break;
        }
    return s;
}

bool parseAiAnswer(const std::string& text, AiSettings& out) {
    const char* p = std::strstr(text.c_str(), "Diaframma f/");
    if (!p) return false;
    out.aperture = std::atof(p + 12);
    const char* t = std::strstr(p, "Tempo ");
    if (!t) return false;
    t += 6;
    if (t[0] == '1' && t[1] == '/') {
        const double d = std::atof(t + 2);
        out.shutterS = d > 0 ? 1.0 / d : 0;
    } else {
        out.shutterS = std::atof(t);
    }
    const char* i = std::strstr(p, "ISO ");
    if (!i) return false;
    out.iso = std::atoi(i + 4);
    const char* b = std::strstr(p, "Bianco ");
    out.whiteBalanceK = b ? std::atoi(b + 7) : 0;
    return out.aperture > 0 && out.shutterS > 0 && out.iso > 0;
}

std::string aiChatPrompt(const std::string& scenePrompt) {
    return "<scena>\n" + scenePrompt + "<impostazioni>\n";
}

}  // namespace ph
