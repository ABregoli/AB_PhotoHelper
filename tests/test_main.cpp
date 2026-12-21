// Test del motore di calcolo e dei componenti non grafici (nessuna dipendenza esterna).

#include "ai/ComputeBackend.h"
#include "ai/SettingsEngine.h"
#include "core/Equipment.h"
#include "core/Scene.h"
#include "core/Updater.h"

#include <cmath>
#include <algorithm>
#include <cstdio>
#include <vector>
#include <string>

namespace {
int failures = 0;
int checks = 0;

void check(bool cond, const char* what, int line) {
    ++checks;
    if (!cond) {
        ++failures;
        std::printf("FALLITO (riga %d): %s\n", line, what);
    }
}
#define CHECK(c) check((c), #c, __LINE__)

using namespace ph;

ph::SceneElement& addCamera(Scene& s, double x, double y, const std::string& lensName) {
    auto& db = EquipmentDatabase::instance();
    SceneElement& cam = s.add(ElementKind::ShootPoint, x, y);
    const int li = db.findLens(lensName);
    if (li >= 0) {
        cam.lensIndex = li;
        cam.focalMm = db.lenses()[li].focalMin;
    }
    return cam;
}

void testDatabase() {
    const auto& db = EquipmentDatabase::instance();
    CHECK(db.cameras().size() >= 15);
    CHECK(db.lenses().size() >= 30);
    for (int i = 0; i < static_cast<int>(db.cameras().size()); ++i) {
        CHECK(!db.lensesForCamera(i).empty());  // ogni fotocamera ha almeno un obiettivo
        const Camera& c = db.cameras()[i];
        CHECK(c.cropFactor() > 0.9 && c.cropFactor() < 2.1);
        CHECK(c.usableIso <= c.maxIso);
    }
    for (const auto& l : db.lenses()) {
        CHECK(l.focalMax >= l.focalMin);
        CHECK(l.apertureTele >= l.apertureWide);
    }
    const int canon = db.findCamera("Canon EOS 250D");
    CHECK(canon >= 0);
    CHECK(std::fabs(db.cameras()[canon].cropFactor() - 1.6) < 0.05);
}

void testOptics() {
    // Iperfocale 50 mm f/8 CoC 0.03 = circa 10.4 m.
    CHECK(std::fabs(SettingsEngine::hyperfocal(50, 8, 0.03) - 10.47) < 0.1);
    double n, f;
    SettingsEngine::depthOfField(50, 8, 0.03, 20, n, f);
    CHECK(f < 0);  // oltre l'iperfocale: fino all'infinito
    SettingsEngine::depthOfField(50, 1.8, 0.02, 2, n, f);
    CHECK(n < 2 && f > 2 && f - n < 0.15);
    CHECK(std::fabs(SettingsEngine::horizontalFov(50, 36) - 39.6) < 0.2);
    CHECK(SettingsEngine::formatShutter(1.0 / 125) == "1/125");
    CHECK(SettingsEngine::formatShutter(2) == "2\"");
    CHECK(SettingsEngine::formatAperture(2.8) == "f/2.8");
    CHECK(SettingsEngine::formatAperture(11) == "f/11");
}

void testNoCamera() {
    Scene s;
    s.add(ElementKind::Person, 3, 0);
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(!r.valid);
    CHECK(!r.error.empty());
}

void testSunnyLandscape() {
    // Regola del "sunny 16": sole pieno, ISO 100 -> f/16 a 1/100 circa (EV 15).
    Scene s;
    s.goal = ShootGoal::Landscape;
    s.ambient = Ambient::Sunny;
    SceneElement& cam = addCamera(s, 0, 0, "Canon EF-S 18-55mm f/4-5.6 IS STM");
    cam.tripod = true;
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(r.valid);
    CHECK(r.iso <= 200);
    CHECK(r.aperture >= 5.6 && r.aperture <= 11);
    CHECK(std::fabs(r.exposureErrorEv) < 0.5);
    CHECK(r.ev100 > 14 && r.ev100 < 16);
    CHECK(r.dofFarM < 0);  // fuoco fino all'infinito
}

void testStudioPortrait() {
    Scene s;
    s.goal = ShootGoal::Portrait;
    s.ambient = Ambient::Dark;
    s.add(ElementKind::Person, 3, 0);
    SceneElement& light = s.add(ElementKind::Softbox, 2, -1);
    light.angleDeg = std::atan2(1.0, 1.0) * 180 / 3.14159265;  // verso il soggetto
    addCamera(s, 0, 0, "Canon EF 50mm f/1.8 STM");
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(r.valid);
    CHECK(r.subjectLux > 500);
    CHECK(std::fabs(r.exposureErrorEv) < 0.5);
    CHECK(r.shutterS <= 1.0 / 60 + 1e-9);  // persona a mano libera
    CHECK(r.aperture <= 5.6);              // sfocato per il ritratto
    CHECK(r.whiteBalanceK >= 5000 && r.whiteBalanceK <= 5800);
    CHECK(r.focusMode.find("occhi") != std::string::npos);
}

void testFlash() {
    Scene s;
    s.goal = ShootGoal::Portrait;
    s.ambient = Ambient::DimIndoor;
    s.add(ElementKind::Person, 2, 0);
    SceneElement& flash = s.add(ElementKind::Flash, 1, 0);
    flash.angleDeg = 0;
    flash.powerPct = 25;
    addCamera(s, 0, 0, "Canon EF 50mm f/1.8 STM");
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(r.valid);
    CHECK(r.flashMode);
    const auto& cam = EquipmentDatabase::instance().cameras()[0];
    CHECK(r.shutterS >= cam.flashSync - 1e-9);  // mai più rapido del sincro
    CHECK(std::fabs(r.exposureErrorEv) < 0.6);
}

void testSportNeedsFastShutter() {
    Scene s;
    s.goal = ShootGoal::Sport;
    s.ambient = Ambient::Overcast;
    SceneElement& p = s.add(ElementKind::Person, 10, 0);
    p.motion = Motion::VeryFast;
    auto& db = EquipmentDatabase::instance();
    SceneElement& cam = s.add(ElementKind::ShootPoint, 0, 0);
    cam.cameraIndex = db.findCamera("Sony A6400");
    cam.lensIndex = db.findLens("Sony E 55-210mm f/4.5-6.3 OSS");
    cam.focalMm = 200;
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(r.valid);
    CHECK(r.shutterS <= 1.0 / 1000 + 1e-9);
    CHECK(r.driveMode.find("Raffica") != std::string::npos);
}

void testVideo180() {
    Scene s;
    s.goal = ShootGoal::Video;
    s.ambient = Ambient::BrightIndoor;
    s.videoFps = 25;
    s.add(ElementKind::Person, 2, 0);
    SceneElement& led = s.add(ElementKind::LedPanel, 1.2, -0.8);
    led.angleDeg = 45;
    addCamera(s, 0, 0, "Canon EF-S 24mm f/2.8 STM");
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(r.valid);
    CHECK(std::fabs(r.shutterS - 1.0 / 50) < 1e-6);
}

void testMixedColorWarning() {
    Scene s;
    s.ambient = Ambient::Dark;
    s.add(ElementKind::Person, 2, 0);
    SceneElement& a = s.add(ElementKind::LedPanel, 1, -1);
    a.angleDeg = 45;
    a.colorTempK = 3200;
    SceneElement& b = s.add(ElementKind::LedPanel, 1, 1);
    b.angleDeg = -45;
    b.colorTempK = 6500;
    addCamera(s, 0, 0, "Canon EF 50mm f/1.8 STM");
    const Recommendation r = SettingsEngine().compute(s);
    bool warned = false;
    for (const auto& n : r.notes) warned = warned || n.find("CTO") != std::string::npos;
    CHECK(warned);
    CHECK(r.whiteBalanceK > 3500 && r.whiteBalanceK < 6000);
}

void testInverseSquare() {
    auto luxAt = [](double d) {
        Scene s;
        s.ambient = Ambient::Dark;
        s.add(ElementKind::Product, d, 0);
        SceneElement& l = s.add(ElementKind::LedPanel, 0, 0);
        l.angleDeg = 0;
        addCamera(s, d, 2, "Canon EF 50mm f/1.8 STM").angleDeg = -90;
        return SettingsEngine().compute(s).subjectLux;
    };
    const double near = luxAt(1.0), far = luxAt(2.0);
    CHECK(std::fabs(near / far - 4.0) < 0.1);
}

void testSaveLoad() {
    Scene s;
    s.goal = ShootGoal::Product;
    s.ambient = Ambient::Shade;
    SceneElement& p = s.add(ElementKind::Product, 1.5, -0.5);
    p.subjectDepthM = 0.4;
    SceneElement& cam = addCamera(s, 0, 0, "Canon EF 50mm f/1.8 STM");
    cam.tripod = true;
    const std::string path = "photohelper_test_scene.phs";
    CHECK(s.save(path));
    Scene loaded;
    CHECK(loaded.load(path));
    std::remove(path.c_str());
    CHECK(loaded.elements().size() == 2);
    CHECK(loaded.goal == ShootGoal::Product);
    CHECK(loaded.ambient == Ambient::Shade);
    const SceneElement* sp = loaded.shootPoint();
    CHECK(sp && sp->tripod && sp->lensIndex == cam.lensIndex);
    CHECK(std::fabs(loaded.elements()[0].subjectDepthM - 0.4) < 1e-9);
}

void testUpdater() {
    CHECK(Version::parse("v1.2.3").str() == "1.2.3");
    CHECK(Version::parse("2.0").str() == "2.0.0");
    CHECK(Version::parse("v1.2.3") < Version::parse("v1.10.0"));
    CHECK(!(Version::parse("1.0.0") < Version::parse("1.0.0")));
    const std::string json = std::string(R"({"tag_name": "v1.4.0", "html_url": "https://github.com/x/y/releases/tag/v1.4.0",
        "body": "Novit\u00e0\r\n- fix", "assets": [
        {"name": "photoHelper-linux-x64", "browser_download_url": "https://example.com/dl/photoHelper-linux-x64"},
        {"name": "photoHelper-windows-x64.exe", "browser_download_url": "https://example.com/dl/photoHelper-windows-x64.exe"}]})");
    const ReleaseInfo info = Updater::parseRelease(json);
    CHECK(info.ok);
    CHECK(info.version.str() == "1.4.0");
    CHECK(info.assetUrl == std::string("https://example.com/dl/") + Updater::platformAssetName());
    const ReleaseInfo bad = Updater::parseRelease(R"({"message": "Not Found"})");
    CHECK(!bad.ok);
    CHECK(bad.error.find("Not Found") != std::string::npos);
}
void testGpuMatchesCpu() {
    ComputeBackend& b = ComputeBackend::instance();
    if (!b.gpuAvailable()) {
        std::printf("OpenCL non disponibile (%s): test GPU saltati\n", b.gpuError().c_str());
        return;
    }
    std::printf("OpenCL: %s%s\n", b.gpuDeviceName().c_str(), b.gpuIsRealGpu() ? "" : " (dispositivo CPU)");
    Scene s;
    s.goal = ShootGoal::Portrait;
    s.ambient = Ambient::DimIndoor;
    s.add(ElementKind::Person, 3, 0);
    SceneElement& light = s.add(ElementKind::Softbox, 2, -1);
    light.angleDeg = 45;
    addCamera(s, 0, 0, "Canon EF 50mm f/1.8 STM");
    b.setMode(ComputeBackend::Mode::Cpu);
    const Recommendation cpu = SettingsEngine().compute(s);
    b.setMode(ComputeBackend::Mode::Gpu);
    const Recommendation gpu = SettingsEngine().compute(s);
    b.setMode(ComputeBackend::Mode::Auto);
    CHECK(gpu.computeBackend.rfind("GPU", 0) == 0);
    CHECK(cpu.computeBackend == "CPU");
    CHECK(std::fabs(cpu.aperture - gpu.aperture) < 1e-9);
    CHECK(std::fabs(cpu.shutterS - gpu.shutterS) < 1e-9);
    CHECK(cpu.iso == gpu.iso);

    const std::vector<double> lights = {0, 0, 0, 4000, 0, 2, 1, 3.14159, 1500, 0};
    std::vector<float> mc, mg;
    b.setMode(ComputeBackend::Mode::Cpu);
    b.lightMap(lights, 80, -2, -2, 0.02, 200, 200, mc);
    b.setMode(ComputeBackend::Mode::Gpu);
    b.lightMap(lights, 80, -2, -2, 0.02, 200, 200, mg);
    b.setMode(ComputeBackend::Mode::Auto);
    double maxDiff = 0;
    for (size_t i = 0; i < mc.size(); ++i) maxDiff = std::max(maxDiff, static_cast<double>(std::fabs(mc[i] - mg[i])));
    CHECK(maxDiff < 0.01);
}

void testLightMapCpu() {
    ComputeBackend& b = ComputeBackend::instance();
    b.setMode(ComputeBackend::Mode::Cpu);
    std::vector<float> m;
    // Luce a (0,0) verso destra: a 1 m frontale ~4000 lux -> EV100 ~ log2(4000/2.5) = 10.6
    b.lightMap({0, 0, 0, 4000, 0}, 0, 1.0, 0.0, 1.0, 1, 1, m);
    b.setMode(ComputeBackend::Mode::Auto);
    CHECK(m.size() == 1 && std::fabs(m[0] - std::log2(4000 / 2.5)) < 0.01);
}
}  // namespace

int main() {
    testDatabase();
    testOptics();
    testNoCamera();
    testSunnyLandscape();
    testStudioPortrait();
    testFlash();
    testSportNeedsFastShutter();
    testVideo180();
    testMixedColorWarning();
    testInverseSquare();
    testSaveLoad();
    testUpdater();
    testLightMapCpu();
    testGpuMatchesCpu();
    std::printf("%d controlli, %d falliti\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
