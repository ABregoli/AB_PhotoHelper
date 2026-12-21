#include "SettingsEngine.h"

#include "ComputeBackend.h"
#include "ComputeKernels.cl.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace ph {

namespace {

constexpr double kPi = 3.14159265358979323846;

const double kApertures[] = {1.0, 1.1, 1.2, 1.4, 1.6, 1.8, 2.0, 2.2, 2.5, 2.8, 3.2, 3.5, 4.0, 4.5, 5.0, 5.6,
                             6.3, 7.1, 8.0, 9.0, 10, 11, 13, 14, 16, 18, 20, 22, 25, 29, 32};

const double kShutters[] = {30, 25, 20, 15, 13, 10, 8, 6, 5, 4, 3.2, 2.5, 2, 1.6, 1.3, 1, 0.8, 0.6, 0.5, 0.4,
                            0.3, 1.0 / 4, 1.0 / 5, 1.0 / 6, 1.0 / 8, 1.0 / 10, 1.0 / 13, 1.0 / 15, 1.0 / 20,
                            1.0 / 25, 1.0 / 30, 1.0 / 40, 1.0 / 50, 1.0 / 60, 1.0 / 80, 1.0 / 100, 1.0 / 125,
                            1.0 / 160, 1.0 / 200, 1.0 / 250, 1.0 / 320, 1.0 / 400, 1.0 / 500, 1.0 / 640,
                            1.0 / 800, 1.0 / 1000, 1.0 / 1250, 1.0 / 1600, 1.0 / 2000, 1.0 / 2500, 1.0 / 3200,
                            1.0 / 4000, 1.0 / 5000, 1.0 / 6400, 1.0 / 8000};

const int kIsos[] = {100, 125, 160, 200, 250, 320, 400, 500, 640, 800, 1000, 1250, 1600, 2000,
                     2500, 3200, 4000, 5000, 6400, 8000, 10000, 12800, 16000, 20000, 25600, 32000, 40000, 51200};

double dist(double ax, double ay, double bx, double by) { return std::hypot(bx - ax, by - ay); }

// Quanto un elemento orientato "guarda" verso un punto: 1 = frontale, 0 = di lato, < 0 dietro.
double facing(const SceneElement& e, double tx, double ty) {
    const double d = dist(e.x, e.y, tx, ty);
    if (d < 1e-6) return 1.0;
    const double a = e.angleDeg * kPi / 180.0;
    return (std::cos(a) * (tx - e.x) + std::sin(a) * (ty - e.y)) / d;
}

// Distanza di un punto dal segmento AB e posizione lungo il segmento (0..1).
double pointSegment(double px, double py, double ax, double ay, double bx, double by, double& t) {
    const double vx = bx - ax, vy = by - ay;
    const double len2 = vx * vx + vy * vy;
    t = len2 > 0 ? ((px - ax) * vx + (py - ay) * vy) / len2 : 0;
    t = std::clamp(t, 0.0, 1.0);
    return dist(px, py, ax + t * vx, ay + t * vy);
}

// Attenuazione dovuta a diffusori o bandiere posti tra la luce e il soggetto.
double pathTransmission(const Scene& scene, const SceneElement& light, double sx, double sy, bool& diffused) {
    double tr = 1.0;
    for (const auto& o : scene.elements()) {
        if (o.kind != ElementKind::Diffuser && o.kind != ElementKind::BlackFlag) continue;
        double t;
        const double d = pointSegment(o.x, o.y, light.x, light.y, sx, sy, t);
        if (t <= 0.02 || t >= 0.98 || d > o.info().widthM / 2) continue;
        if (o.kind == ElementKind::Diffuser) {
            tr *= 0.5;  // circa 1 stop di perdita
            diffused = true;
        } else {
            tr *= 0.1;
        }
    }
    return tr;
}

double motionLimitS(Motion m, ShootGoal g, bool isPerson) {
    double lim = std::numeric_limits<double>::infinity();
    switch (m) {
        case Motion::Still: lim = isPerson ? 1.0 / 60 : lim; break;
        case Motion::Slow: lim = 1.0 / 250; break;
        case Motion::Fast: lim = 1.0 / 500; break;
        case Motion::VeryFast: lim = 1.0 / 1000; break;
    }
    if (g == ShootGoal::Sport) lim = std::min(lim, 1.0 / 1000);
    if (g == ShootGoal::Event) lim = std::min(lim, 1.0 / 125);
    return lim;
}

}  // namespace

std::string SettingsEngine::formatShutter(double s) {
    char buf[32];
    if (s >= 0.3) {
        if (std::fabs(s - std::round(s)) < 0.05)
            std::snprintf(buf, sizeof buf, "%.0f\"", s);
        else
            std::snprintf(buf, sizeof buf, "%.1f\"", s);
    } else {
        std::snprintf(buf, sizeof buf, "1/%.0f", 1.0 / s);
    }
    return buf;
}

std::string SettingsEngine::formatAperture(double n) {
    char buf[16];
    if (n >= 10)
        std::snprintf(buf, sizeof buf, "f/%.0f", n);
    else
        std::snprintf(buf, sizeof buf, "f/%.1f", n);
    return buf;
}

double SettingsEngine::hyperfocal(double f, double n, double coc) { return (f * f / (n * coc) + f) / 1000.0; }

void SettingsEngine::depthOfField(double f, double n, double coc, double distM, double& nearM, double& farM) {
    const double h = hyperfocal(f, n, coc) * 1000.0;  // mm
    const double s = distM * 1000.0;
    nearM = (s * (h - f)) / (h + s - 2 * f) / 1000.0;
    farM = (s >= h) ? -1.0 : (s * (h - f)) / (h - s) / 1000.0;
}

double SettingsEngine::horizontalFov(double f, double sensorWidth) {
    return 2.0 * std::atan(sensorWidth / (2.0 * f)) * 180.0 / kPi;
}

Recommendation SettingsEngine::compute(const Scene& scene) const {
    Recommendation r;
    const SceneElement* sp = scene.shootPoint();
    if (!sp) {
        r.error = "Aggiungi un \"Punto di scatto\" al piano per ottenere le impostazioni consigliate.";
        return r;
    }
    const auto& db = EquipmentDatabase::instance();
    const Camera& cam = db.cameras()[sp->cameraIndex];
    const Lens& lens = db.lenses()[sp->lensIndex];
    const ShootGoal goal = scene.goal;
    const bool video = goal == ShootGoal::Video;

    const double focal = std::clamp(sp->focalMm, lens.focalMin, std::max(lens.focalMin, lens.focalMax));
    const double crop = cam.cropFactor();
    const double coc = cam.circleOfConfusionMm();
    r.focalMm = focal;
    r.equivalentFocalMm = focal * crop;
    r.fovHorizontalDeg = horizontalFov(focal, cam.sensorWidthMm);

    // --- Soggetto: il più vicino nel campo inquadrato, altrimenti il più vicino in assoluto.
    const SceneElement* subject = nullptr;
    double bestScore = std::numeric_limits<double>::infinity();
    const double halfFovCos = std::cos((r.fovHorizontalDeg / 2 + 10) * kPi / 180.0);
    for (const auto& e : scene.elements()) {
        if (e.info().category != ElementCategory::Subject) continue;
        const double d = dist(sp->x, sp->y, e.x, e.y);
        const double score = d + (facing(*sp, e.x, e.y) >= halfFovCos ? 0 : 1000);
        if (score < bestScore) {
            bestScore = score;
            subject = &e;
        }
    }
    double sx, sy, depth;
    Motion motion = Motion::Still;
    bool isPerson = false;
    if (subject) {
        sx = subject->x;
        sy = subject->y;
        depth = subject->subjectDepthM;
        motion = subject->motion;
        isPerson = subject->kind == ElementKind::Person || subject->kind == ElementKind::Group;
        r.subjectName = subject->name;
        r.subjectDistanceM = std::max(lens.minFocusM, dist(sp->x, sp->y, sx, sy));
        if (facing(*sp, sx, sy) < halfFovCos)
            r.notes.push_back("Il soggetto \"" + subject->name +
                              "\" è fuori inquadratura: ruota il punto di scatto (rotellina del mouse).");
    } else {
        const double a = sp->angleDeg * kPi / 180.0;
        const double assumed = goal == ShootGoal::Landscape ? 50.0 : 3.0;
        sx = sp->x + std::cos(a) * assumed;
        sy = sp->y + std::sin(a) * assumed;
        depth = goal == ShootGoal::Landscape ? 1000.0 : 0.5;
        r.subjectName = "(nessun soggetto: distanza stimata)";
        r.subjectDistanceM = assumed;
        r.notes.push_back("Nessun soggetto sul piano: trascina una Persona o un Prodotto per un calcolo preciso.");
    }
    r.frameWidthM = 2.0 * r.subjectDistanceM * std::tan(r.fovHorizontalDeg / 2 * kPi / 180.0);

    // --- Luce sul soggetto.
    const double ambLux = scene.ambientLuxValue();
    double continuousLux = ambLux;
    double flashN2 = 0;  // somma dei quadrati dei diaframmi flash a ISO 100
    double wbWeight = ambLux, wbSum = ambLux * scene.ambientKelvin();
    double keyLux = 0;
    bool anyDiffused = false;
    std::vector<std::string> rimLights;
    for (const auto& e : scene.elements()) {
        const auto& info = e.info();
        if (!info.emitsLight) continue;
        const double d = std::max(0.3, dist(e.x, e.y, sx, sy));
        const double f = facing(e, sx, sy);
        double dirFactor = e.directionFactor(f);
        // Quanta parte del lato del soggetto visto dalla fotocamera viene illuminata:
        // 1 = luce dalla fotocamera, 0.5 = luce laterale, minima = controluce (luce di contorno).
        if (subject) {
            const double lx = e.x - sx, ly = e.y - sy, cx = sp->x - sx, cy = sp->y - sy;
            const double ll = std::hypot(lx, ly), cl = std::hypot(cx, cy);
            if (ll > 1e-6 && cl > 1e-6) {
                const double front = (lx * cx + ly * cy) / (ll * cl);
                dirFactor *= std::max(0.1, 0.5 + 0.5 * front);
                if (front < -0.3) rimLights.push_back(e.name);
            }
        }
        bool diffused = false;
        const double tr = pathTransmission(scene, e, sx, sy, diffused);
        anyDiffused = anyDiffused || diffused;
        const double p = std::clamp(e.powerPct, 1.0, 100.0) / 100.0;
        LightContribution lc;
        lc.name = e.name;
        lc.colorTempK = e.colorTempK;
        if (info.isFlash) {
            if (video) continue;
            lc.flash = true;
            lc.flashAperture = e.guideNumber * std::sqrt(p * dirFactor * tr) / d;
            flashN2 += lc.flashAperture * lc.flashAperture;
            // Peso equivalente per bilanciamento del bianco e rapporto di illuminazione.
            lc.lux = lc.flashAperture * lc.flashAperture * 2.5 / (1.0 / 125);
        } else {
            lc.lux = e.outputLux1m * p * dirFactor * tr / (d * d);
            continuousLux += lc.lux;
        }
        keyLux = std::max(keyLux, lc.lux);
        wbWeight += lc.lux;
        wbSum += lc.lux * e.colorTempK;
        r.lights.push_back(lc);
    }
    // Pannelli riflettenti: rimandano parte della luce che li colpisce verso il soggetto.
    double bounce = 0;
    for (const auto& refl : scene.elements()) {
        if (refl.kind != ElementKind::Reflector) continue;
        double hit = 0;
        for (const auto& e : scene.elements()) {
            if (!e.info().emitsLight || e.info().isFlash) continue;
            const double d = std::max(0.3, dist(e.x, e.y, refl.x, refl.y));
            const double f = facing(e, refl.x, refl.y);
            hit += e.outputLux1m * (e.powerPct / 100.0) * e.directionFactor(f) / (d * d);
        }
        const double d = std::max(0.3, dist(refl.x, refl.y, sx, sy));
        const double area = refl.info().widthM * refl.info().widthM * 0.8;
        const double b = std::min(hit * 0.6, hit * 0.6 * area / (kPi * d * d)) * std::max(0.0, facing(refl, sx, sy));
        bounce += b;
    }
    continuousLux += bounce;
    if (bounce > 0) r.lights.push_back({"Riflessi dai pannelli", bounce, 0, 0, false});

    r.subjectLux = continuousLux;
    r.ev100 = std::log2(std::max(0.01, continuousLux) / 2.5);
    r.flashMode = flashN2 > 0;
    const double flashN100 = std::sqrt(flashN2);
    r.whiteBalanceK = static_cast<int>(std::round(wbSum / std::max(1e-9, wbWeight) / 50.0) * 50);

    // --- Limiti di tempo.
    double stab = 0;
    if (cam.ibis) stab = cam.ibisStops;
    if (lens.stabilized) stab = std::max(stab, lens.isStops) + (cam.ibis ? 0.5 : 0);
    const double handheldLimit = sp->tripod ? std::numeric_limits<double>::infinity()
                                            : (1.0 / (focal * crop)) * std::pow(2.0, std::min(stab, 4.0));
    double motionLimit = motionLimitS(motion, goal, isPerson);
    if (r.flashMode && motion != Motion::VeryFast) motionLimit = std::numeric_limits<double>::infinity();  // il flash congela
    const double shutterLimit = std::min(handheldLimit, motionLimit);
    const double videoShutter = 1.0 / (2.0 * scene.videoFps);

    // Profondità di campo richiesta.
    const bool wantsInfinity = goal == ShootGoal::Landscape && !subject;
    const double requiredDof = std::max(0.02, depth);
    const double diffractionN = cam.pixelPitchUm() * 1.5;  // diametro di Airy ~ 2 pixel
    const double maxN = lens.maxApertureAt(focal);

    // --- Ricerca della combinazione ottimale.
    // Si generano tutte le combinazioni valide; il costo di ognuna è calcolato da ComputeBackend
    // (CPU o GPU) con la funzione condivisa ph_candidate_cost.
    constexpr double kNoLimit = 1e30;
    std::vector<double> params(P_COUNT, 0.0);
    params[P_EV100] = r.ev100;
    params[P_FLASH] = r.flashMode ? 1 : 0;
    params[P_FLASH_N100] = flashN100;
    params[P_BASE_ISO] = cam.baseIso;
    params[P_USABLE_ISO] = cam.usableIso;
    params[P_VIDEO] = video ? 1 : 0;
    params[P_VIDEO_SHUTTER] = videoShutter;
    params[P_MOTION_LIMIT] = std::isinf(motionLimit) ? kNoLimit : motionLimit;
    params[P_HANDHELD_LIMIT] = std::isinf(handheldLimit) ? kNoLimit : handheldLimit;
    params[P_NIGHT_TRIPOD] = goal == ShootGoal::Night && sp->tripod ? 1 : 0;
    params[P_WANTS_INFINITY] = wantsInfinity ? 1 : 0;
    params[P_REQUIRED_DOF] = requiredDof;
    params[P_GOAL_PREF] = (goal == ShootGoal::Product || goal == ShootGoal::Landscape || goal == ShootGoal::Night) ? 1
                          : goal == ShootGoal::Sport                                                              ? 2
                                                                                                                  : 0;
    params[P_MAX_N] = maxN;
    params[P_DIFFRACTION_N] = diffractionN;
    params[P_SHARP_GOAL] = (goal == ShootGoal::Product || goal == ShootGoal::Landscape) ? 1 : 0;

    std::vector<double> cand;
    for (double n : kApertures) {
        if (n < maxN - 0.05 || n > lens.apertureMin + 0.05) continue;
        double nearM, farM;
        depthOfField(focal, n, coc, r.subjectDistanceM, nearM, farM);
        const double dofTotal = farM < 0 ? 1e9 : farM - nearM;
        for (double t : kShutters) {
            if (t < cam.maxShutter * 0.99) continue;
            if (r.flashMode && t < cam.flashSync * 0.99) continue;
            if (video && t > 1.0 / scene.videoFps) continue;
            for (int iso : kIsos) {
                if (iso < cam.baseIso || iso > cam.maxIso) continue;
                cand.insert(cand.end(), {n, t, static_cast<double>(iso), dofTotal, farM < 0 ? 1.0 : 0.0});
            }
        }
    }
    std::vector<double> costs;
    ComputeBackend& backend = ComputeBackend::instance();
    backend.evaluateCandidates(params, cand, costs);
    r.computeBackend = backend.lastBackendUsed();
    r.candidatesEvaluated = static_cast<int>(cand.size() / 5);
    std::vector<ExposureCandidate> all;
    all.reserve(cand.size() / 5);
    for (size_t i = 0; i < cand.size() / 5; ++i)
        all.push_back({cand[i * 5], cand[i * 5 + 1], static_cast<int>(cand[i * 5 + 2]), costs[i * 2 + 1], costs[i * 2]});
    if (all.empty()) {
        r.error = "Nessuna combinazione valida per questa fotocamera e questo obiettivo.";
        return r;
    }
    std::sort(all.begin(), all.end(), [](const ExposureCandidate& a, const ExposureCandidate& b) { return a.cost < b.cost; });
    const ExposureCandidate& best = all.front();
    r.valid = true;
    r.aperture = best.aperture;
    r.shutterS = best.shutterS;
    r.iso = best.iso;
    r.exposureErrorEv = best.exposureErrorEv;
    r.confidence = std::clamp(std::exp(-best.cost / 8.0), 0.05, 0.99);
    for (const auto& c : all) {
        if (r.alternatives.size() >= 3) break;
        if (std::fabs(c.aperture - best.aperture) < 0.05) continue;
        bool dup = false;
        for (const auto& a : r.alternatives) dup = dup || std::fabs(a.aperture - c.aperture) < 0.05;
        if (!dup && c.cost < best.cost + 6) r.alternatives.push_back(c);
    }

    depthOfField(focal, r.aperture, coc, r.subjectDistanceM, r.dofNearM, r.dofFarM);
    r.hyperfocalM = hyperfocal(focal, r.aperture, coc);

    // --- Modalità della fotocamera.
    r.exposureMode = r.flashMode ? "M (manuale) con flash" : (video ? "M (manuale), video" : "M oppure priorità di diaframma (A/Av)");
    const bool moving = motion != Motion::Still || goal == ShootGoal::Sport;
    r.focusMode = moving || video ? "AF-C (continuo)" : "AF-S (singolo)";
    if (isPerson) r.focusMode += " + rilevamento occhi";
    if (goal == ShootGoal::Landscape) r.focusMode = "AF-S o manuale sull'iperfocale";
    r.meteringMode = r.flashMode ? "Spot sul soggetto (ambiente), flash in manuale"
                                 : (keyLux > ambLux * 4 ? "Spot / media pesata al centro sul soggetto" : "Valutativa / matrix");
    r.driveMode = goal == ShootGoal::Sport || motion == Motion::VeryFast ? "Raffica alta velocità"
                  : (sp->tripod && !r.flashMode ? "Scatto singolo con autoscatto 2 s" : "Scatto singolo");
    if (sp->tripod)
        r.stabilization = "Disattivata (su treppiede)";
    else if (stab > 0)
        r.stabilization = "Attiva";
    else
        r.stabilization = "Non disponibile: tieni la fotocamera ben ferma";
    r.fileFormat = video ? "Profilo piatto / LOG se disponibile, " + std::to_string(scene.videoFps) + " fps"
                         : "RAW (+ JPEG per l'anteprima)";

    // --- Rapporto di illuminazione.
    double fill = 0;
    for (const auto& l : r.lights) fill += l.lux;
    fill = fill - keyLux + ambLux;
    if (keyLux > 0) {
        const double ratio = keyLux / std::max(1e-3, fill);
        char buf[96];
        const char* style = ratio < 2 ? "piatta, high key" : ratio < 4 ? "naturale" : ratio < 8 ? "drammatica" : "low key, molto contrastata";
        std::snprintf(buf, sizeof buf, "%.1f:1 (%.1f stop) - luce %s", ratio, std::log2(std::max(1.0, ratio)), style);
        r.lightingRatio = buf;
    } else {
        r.lightingRatio = "Solo luce ambiente";
    }

    // --- Consigli.
    if (r.exposureErrorEv > 0.6) {
        char buf[200];
        std::snprintf(buf, sizeof buf,
                      "Troppa luce di %.1f stop anche con le impostazioni migliori: riduci la potenza delle luci o usa un filtro ND%d.",
                      r.exposureErrorEv, 1 << std::min(10, static_cast<int>(std::ceil(r.exposureErrorEv))));
        r.notes.push_back(buf);
    } else if (r.exposureErrorEv < -0.6) {
        char buf[200];
        std::snprintf(buf, sizeof buf,
                      "Luce insufficiente (%.1f stop): avvicina le luci al soggetto, aumenta la potenza o usa un obiettivo più luminoso.",
                      r.exposureErrorEv);
        r.notes.push_back(buf);
    }
    if (r.iso > cam.usableIso)
        r.notes.push_back("ISO oltre la soglia di rumore pulito di questa fotocamera: aggiungi luce se puoi.");
    if (!video && r.shutterS > shutterLimit * 1.05) {
        if (handheldLimit < motionLimit)
            r.notes.push_back("Tempo più lungo del limite di sicurezza a mano libera (" + formatShutter(handheldLimit) +
                              "): usa un treppiede.");
        else
            r.notes.push_back("Tempo troppo lungo per congelare il movimento del soggetto (serve " +
                              formatShutter(motionLimit) + " o più rapido).");
    }
    if (video && std::fabs(std::log2(r.shutterS / videoShutter)) > 0.2)
        r.notes.push_back("Per il video mantieni il tempo vicino a " + formatShutter(videoShutter) +
                          " (regola dei 180°): usa un filtro ND variabile.");
    if (r.flashMode && video) r.notes.push_back("I flash non vengono considerati in modalità video.");
    if (r.aperture > diffractionN + 0.1)
        r.notes.push_back("Diaframma oltre il limite di diffrazione (circa " + formatAperture(diffractionN) +
                          "): leggera perdita di nitidezza.");
    if (r.flashMode && (goal == ShootGoal::Portrait || goal == ShootGoal::Event) && r.aperture > 5.6 && r.iso <= cam.baseIso)
        r.notes.push_back("Flash molto potente per un ritratto: riduci la potenza (es. 1/4) per lavorare a diaframmi più aperti e sfocare lo sfondo.");
    if (!video && r.flashMode && ambLux > 5000)
        r.notes.push_back("Luce ambiente molto forte: valuta la sincronizzazione ad alta velocità (HSS) o un filtro ND.");

    // Temperature colore miste.
    int minK = 100000, maxK = 0;
    double total = 0;
    for (const auto& l : r.lights) total += l.lux;
    for (const auto& l : r.lights) {
        if (l.colorTempK <= 0 || l.lux < total * 0.15) continue;
        minK = std::min(minK, l.colorTempK);
        maxK = std::max(maxK, l.colorTempK);
    }
    if (maxK - minK > 1200)
        r.notes.push_back("Luci con temperature colore diverse (" + std::to_string(minK) + "K - " + std::to_string(maxK) +
                          "K): uniformale o usa gelatine CTO/CTB.");
    for (const auto& name : rimLights)
        r.notes.push_back("\"" + name + "\" è dietro al soggetto: fa da luce di contorno/controluce e contribuisce poco all'esposizione.");
    if (anyDiffused) r.notes.push_back("Luce ammorbidita dai pannelli diffusori: ombre più morbide, circa 1 stop in meno.");

    // Luci commerciali: sfarfallio con la corrente di rete (50 Hz -> 100 lampi al secondo) e resa cromatica.
    bool fluorescent = false, ledCommercial = false, commercial = false;
    for (const auto& e : scene.elements()) {
        if (!e.info().commercial) continue;
        commercial = true;
        if (e.kind == ElementKind::FluorescentTube) fluorescent = true;
        if (e.kind == ElementKind::LedBulb || e.kind == ElementKind::LedStrip) ledCommercial = true;
    }
    if ((fluorescent || ledCommercial) && r.shutterS < 1.0 / 100 * 0.95)
        r.notes.push_back(std::string(fluorescent ? "Neon" : "LED d'ambiente") +
                          " con tempi più rapidi di 1/100 s: possibili bande e colori che cambiano da uno scatto all'altro "
                          "(sfarfallio a 100 Hz). Usa 1/100 o 1/50 s, oppure la funzione anti-flicker della fotocamera.");
    if (fluorescent)
        r.notes.push_back("I neon hanno spesso una dominante verde: bilancia il bianco su un cartoncino grigio o correggi la tinta verso il magenta.");
    if (commercial)
        r.notes.push_back("Le luci commerciali hanno una resa cromatica (CRI) inferiore alle luci fotografiche: per la pelle preferisci luci con CRI 95+ come luce principale.");

    // Focale consigliata per il ritratto.
    if (goal == ShootGoal::Portrait && isPerson && subject && subject->kind == ElementKind::Person) {
        const double ideal = 85.0 / crop;
        if (focal < ideal * 0.7) {
            char buf[200];
            std::snprintf(buf, sizeof buf,
                          "Per un ritratto è ideale una focale di circa %.0f mm (85 mm equivalenti): allontanati e stringi l'inquadratura.",
                          ideal);
            r.notes.push_back(buf);
        }
    }
    if (r.subjectDistanceM < lens.minFocusM * 1.05)
        r.notes.push_back("Soggetto alla distanza minima di messa a fuoco dell'obiettivo.");
    return r;
}

}  // namespace ph
