#include "AiDataset.h"

#include "ai/AiPrompt.h"
#include "ai/ComputeBackend.h"
#include "ai/SettingsEngine.h"
#include "core/Equipment.h"
#include "core/Scene.h"

#include <cmath>
#include <string>
#include <random>
#include <vector>

namespace ph {

namespace {
std::string jsonEscape(const std::string& s) {
    std::string o;
    for (char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\t': o += "\\t"; break;
            default: o += c;
        }
    }
    return o;
}

Scene randomSceneImpl(std::mt19937& rng) {
    auto uni = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); };
    auto pick = [&](int n) { return std::uniform_int_distribution<int>(0, n - 1)(rng); };
    Scene s;
    s.goal = static_cast<ShootGoal>(pick(7));
    s.ambient = static_cast<Ambient>(pick(6));
    if (pick(4) == 0) s.ambientLuxOverride = std::exp(uni(std::log(2.0), std::log(60000.0)));
    if (pick(4) == 0) s.ambientKOverride = 2600 + 100 * pick(50);
    if (s.goal == ShootGoal::Video) s.videoFps = std::vector<int>{24, 25, 30, 50, 60}[pick(5)];

    // Soggetto davanti alla fotocamera.
    const double dist = s.goal == ShootGoal::Product ? uni(0.4, 2.0) : s.goal == ShootGoal::Landscape ? uni(4, 30) : uni(1.2, 9);
    ElementKind subjectKind = s.goal == ShootGoal::Product ? ElementKind::Product
                              : (s.goal == ShootGoal::Event || s.goal == ShootGoal::Sport) && pick(2) ? ElementKind::Group
                                                                                                    : ElementKind::Person;
    SceneElement& subj = s.add(subjectKind, dist, 0);
    subj.angleDeg = 180;
    static const Motion motions[] = {Motion::Still, Motion::Slow, Motion::Fast, Motion::VeryFast};
    if (s.goal == ShootGoal::Sport) subj.motion = motions[1 + pick(3)];
    else if (s.goal == ShootGoal::Product || s.goal == ShootGoal::Landscape) subj.motion = Motion::Still;
    else subj.motion = motions[pick(4) == 0 ? 1 + pick(2) : 0];
    subj.subjectDepthM = subjectKind == ElementKind::Group ? uni(0.3, 2.0) : uni(0.05, 0.6);
    const double sx = subj.x;

    // Da 0 a 3 luci intorno al soggetto, rivolte verso di lui.
    static const ElementKind lightKinds[] = {ElementKind::LedPanel, ElementKind::Softbox, ElementKind::Umbrella, ElementKind::Flash,
                                             ElementKind::RingLight, ElementKind::Window, ElementKind::Monitor,
                                             ElementKind::FluorescentTube, ElementKind::IncandescentBulb, ElementKind::LedBulb,
                                             ElementKind::LedStrip};
    const int nLights = s.goal == ShootGoal::Landscape ? (pick(4) == 0) : pick(4);
    for (int i = 0; i < nLights; ++i) {
        const ElementKind k = lightKinds[pick(11)];
        const double ang = uni(-3.1, 3.1), r = uni(0.6, 4.0);
        const double lx = sx + std::cos(ang) * r, ly = std::sin(ang) * r;
        SceneElement& l = s.add(k, lx, ly);
        l.angleDeg = std::atan2(-ly, sx - lx) * 180 / 3.14159265358979 + uni(-25, 25);
        l.powerPct = std::round(uni(10, 100));
        if (pick(3) == 0 && !l.info().isFlash) l.colorTempK = 2700 + 100 * pick(40);
    }
    if (pick(5) == 0) s.add(ElementKind::Reflector, sx - 0.8, uni(-1.5, 1.5)).angleDeg = uni(-180, 180);
    if (pick(6) == 0) s.add(ElementKind::Diffuser, sx - 0.9, uni(-1.2, 1.2)).angleDeg = uni(-180, 180);

    // Fotocamera e obiettivo compatibile.
    const auto& db = EquipmentDatabase::instance();
    SceneElement& cam = s.add(ElementKind::ShootPoint, 0, 0);
    cam.cameraIndex = pick(static_cast<int>(db.cameras().size()));
    const auto lenses = db.lensesForCamera(cam.cameraIndex);
    cam.lensIndex = lenses[pick(static_cast<int>(lenses.size()))];
    const Lens& lens = db.lenses()[cam.lensIndex];
    cam.focalMm = std::round(lens.focalMax > lens.focalMin ? uni(lens.focalMin, lens.focalMax) : lens.focalMin);
    cam.tripod = s.goal == ShootGoal::Landscape || s.goal == ShootGoal::Night ? pick(3) != 0 : pick(5) == 0;
    return s;
}
}  // namespace


Scene randomAiScene(unsigned seed) {
    std::mt19937 rng(seed);
    return randomSceneImpl(rng);
}

std::vector<std::pair<std::string, std::string>> aiDatasetExamples(int count, unsigned seed) {
    std::vector<std::pair<std::string, std::string>> out;
    std::mt19937 rng(seed);
    const auto oldMode = ComputeBackend::instance().mode();
    ComputeBackend::instance().setMode(ComputeBackend::Mode::Cpu);  // risultati identici su ogni PC
    SettingsEngine engine;
    for (int tries = 0; static_cast<int>(out.size()) < count && tries < count * 3; ++tries) {
        const Scene s = randomSceneImpl(rng);
        const Recommendation r = engine.compute(s);
        if (!r.valid) continue;
        out.emplace_back(aiChatPrompt(aiScenePrompt(s, r)), aiAnswer(r) + kAiAnswerEnd);
    }
    ComputeBackend::instance().setMode(oldMode);
    return out;
}

void writeAiExample(std::ostream& out, const std::string& prompt, const std::string& answer) {
    out << "{\"prompt\": \"" << jsonEscape(prompt) << "\", \"risposta\": \"" << jsonEscape(answer) << "\"}\n";
}

int writeAiDataset(int count, unsigned seed, std::ostream& out) {
    const auto examples = aiDatasetExamples(count, seed);
    for (const auto& e : examples) writeAiExample(out, e.first, e.second);
    return static_cast<int>(examples.size());
}

}  // namespace ph
