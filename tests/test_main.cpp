// Test del motore di calcolo e dei componenti non grafici (nessuna dipendenza esterna).

#include "ai/AiDataset.h"
#include "ai/AiPrompt.h"
#include "ai/ComputeBackend.h"
#include "ai/LocalLlm.h"
#include "ai/LocalTrainer.h"
#include "ai/PersonalDataset.h"
#include "ai/SettingsEngine.h"
#include "core/Equipment.h"
#include "core/Locations.h"
#include "core/PhotoAnalysis.h"
#include "core/Preferences.h"
#include "core/ShotRender.h"
#include "core/Scene.h"
#include "core/Updater.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>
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
    s.guidesX = {1.5, -0.25};
    s.guidesY = {2.0};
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
    CHECK(loaded.guidesX.size() == 2 && loaded.guidesY.size() == 1);
    CHECK(std::fabs(loaded.guidesX[1] + 0.25) < 1e-9 && std::fabs(loaded.guidesY[0] - 2.0) < 1e-9);
    // Il testo della scena serve a capire se ci sono modifiche da salvare.
    CHECK(loaded.toText() == s.toText());
    loaded.guidesX.push_back(3.0);
    CHECK(loaded.toText() != s.toText());
    loaded.clear();
    CHECK(loaded.guidesX.empty() && loaded.guidesY.empty());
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

    // Anteprima dello scatto: la GPU (float) deve dare la stessa immagine della CPU (double).
    s.add(ElementKind::Backdrop, 4.4, 0).angleDeg = 180;
    s.add(ElementKind::MusicStand, 2.4, 0.4);
    s.add(ElementKind::IncandescentBulb, 3.5, 1.2);
    s.add(ElementKind::FluorescentTube, 2.5, 1.5).angleDeg = -90;
    SceneElement& box = s.add(ElementKind::CustomObject, 3.3, -0.9);
    box.objColor = 0x805030;
    ShotSettings st;
    st.aperture = 5.6;  // poco sfocato: il confronto guarda il ray tracing
    st.shutterS = 1.0 / 60;
    st.iso = 800;
    b.setMode(ComputeBackend::Mode::Cpu);
    const LinearShot lc = renderLinear(s, st, 240, 160, 2);
    b.setMode(ComputeBackend::Mode::Gpu);
    const LinearShot lg = renderLinear(s, st, 240, 160, 2);
    b.setMode(ComputeBackend::Mode::Auto);
    CHECK(lc.backend.rfind("CPU", 0) == 0);
    CHECK(lg.backend.rfind("GPU", 0) == 0);
    CHECK(lc.lin.size() == lg.lin.size());
    if (lc.lin.size() == lg.lin.size()) {
        size_t off = 0;
        double sumC = 0, sumG = 0;
        for (size_t i = 0; i < lc.lin.size(); ++i) {
            sumC += lc.lin[i];
            sumG += lg.lin[i];
            if (std::fabs(lc.lin[i] - lg.lin[i]) > 0.02 + 0.05 * lc.lin[i]) ++off;
        }
        CHECK(off < lc.lin.size() / 100);  // solo qualche pixel sui bordi
        CHECK(std::fabs(sumC - sumG) < 0.01 * sumC);
    }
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
void testCustomLibrary() {
    auto& db = EquipmentDatabase::edit();
    const size_t cams = db.cameras().size(), lenses = db.lenses().size();
    Camera c = db.cameras()[0];
    c.brand = "Test";
    c.model = "Cam X";
    c.mount = Mount::SonyE;
    c.photoPath = "/tmp/foto.png";
    const int ci = db.addCamera(c);
    Lens l = db.lenses()[0];
    l.name = "Test 35mm f/2";
    l.mount = Mount::SonyE;
    const int li = db.addLens(l);
    // Modifica di una voce di serie.
    Camera b = db.cameras()[1];
    const std::string key = b.key;
    b.priceEur = 123;
    db.updateCamera(1, b);
    CHECK(db.cameras()[1].modified && db.cameras()[1].key == key);
    std::string err;
    CHECK(db.saveLibrary(&err));
    CHECK(db.reload(&err));
    CHECK(db.cameras().size() == cams + 1);
    CHECK(db.lenses().size() == lenses + 1);
    const int found = db.findCamera("Test Cam X");
    CHECK(found == ci);
    CHECK(found >= 0 && db.cameras()[found].custom && db.cameras()[found].photoPath == "/tmp/foto.png");
    CHECK(db.cameras()[1].priceEur == 123);
    bool hasTestLens = false;
    for (int x : db.lensesForCamera(found)) hasTestLens = hasTestLens || x == li;
    CHECK(hasTestLens);
    // Le voci di serie non si eliminano, si ripristinano.
    CHECK(!db.removeCamera(1));
    db.restoreCamera(1);
    CHECK(db.cameras()[1].priceEur != 123 && !db.cameras()[1].modified);
    CHECK(db.removeCamera(found));
    CHECK(db.removeLens(db.findLens("Test 35mm f/2")));
    CHECK(db.saveLibrary(&err));
    CHECK(db.reload(&err));
    CHECK(db.cameras().size() == cams && db.lenses().size() == lenses);
}
void testLightCatalog() {
    auto& db = EquipmentDatabase::edit();
    std::string err;
    std::remove(EquipmentDatabase::catalogPath().c_str());
    CHECK(db.reload(&err));
    const size_t n = db.lights().size();
    CHECK(n >= 40);
    const auto brands = db.lightBrands();
    CHECK(std::find(brands.begin(), brands.end(), "Godox") != brands.end());
    CHECK(std::find(brands.begin(), brands.end(), "Philips") != brands.end());
    for (const auto& l : db.lights()) {
        CHECK(kindInfoById(l.kindId) != nullptr);
        CHECK(l.isFlash() ? l.guideNumber > 0 : l.outputLux1m > 0);
    }
    // Fonte luminosa personalizzata: salvata nella libreria e riletta.
    LightFixture f = db.lights()[0];
    f.brand = "Marca Test";
    f.model = "Faro 1";
    f.kindId = "softbox";
    f.outputLux1m = 1234;
    const int fi = db.addLight(f);
    CHECK(db.lights()[fi].custom);
    LightFixture m = db.lights()[1];
    m.priceEur = 999;
    db.updateLight(1, m);
    CHECK(db.saveLibrary(&err) && db.reload(&err));
    CHECK(db.lights().size() == n + 1);
    const int found = db.findLight("Marca Test Faro 1");
    CHECK(found >= 0 && db.lights()[found].outputLux1m == 1234 && db.lights()[found].custom);
    CHECK(db.lights()[1].modified && db.lights()[1].priceEur == 999);

    // Luce sul piano con il modello del catalogo: tipo, lux e nome del modello salvati nella scena.
    Scene s;
    SceneElement& e = s.add(ElementKind::LedPanel, 1, 1);
    applyFixture(e, db.lights()[found]);
    CHECK(e.kind == ElementKind::Softbox && e.outputLux1m == 1234 && e.fixture == "Marca Test Faro 1");
    Scene s2;
    const std::string path = (std::filesystem::temp_directory_path() / "photohelper_test_fixture.phs").string();
    CHECK(s.save(path) && s2.load(path));
    CHECK(!s2.elements().empty() && s2.elements()[0].fixture == "Marca Test Faro 1");
    std::remove(path.c_str());

    // Catalogo online: le voci di serie si esportano; una voce nuova del catalogo si aggiunge,
    // le personalizzazioni restano.
    CHECK(db.writeCatalog(EquipmentDatabase::catalogPath()));
    {
        std::ofstream out(EquipmentDatabase::catalogPath(), std::ios::app);
        out << "light\tNuova Marca Lampada X\t0\tNuova Marca\tLampada X\tlampadina_led\t9\t70\t0\t3000\t0\t0\t90\t5\tnota\t\n";
    }
    int cams = 0, lenses = 0, lights = 0;
    CHECK(EquipmentDatabase::inspectCatalog(EquipmentDatabase::catalogPath(), cams, lenses, lights));
    CHECK(cams == static_cast<int>(db.cameras().size()) && lights == static_cast<int>(n) + 1);
    CHECK(db.reload(&err));
    CHECK(db.findLight("Nuova Marca Lampada X") >= 0 && !db.lights()[db.findLight("Nuova Marca Lampada X")].custom);
    CHECK(db.findLight("Marca Test Faro 1") >= 0);
    CHECK(db.lights().size() == n + 2);
    // Pulizia.
    std::remove(EquipmentDatabase::catalogPath().c_str());
    CHECK(db.removeLight(db.findLight("Marca Test Faro 1")));
    db.restoreLight(1);
    CHECK(db.saveLibrary(&err) && db.reload(&err));
    CHECK(db.lights().size() == n && !db.lights()[1].modified);
}

// Scena di ritratto usata dai test dell'anteprima e dell'analisi.
Scene portraitScene() {
    Scene s;
    s.goal = ShootGoal::Portrait;
    s.ambient = Ambient::DimIndoor;
    s.add(ElementKind::Backdrop, 4.6, 0).angleDeg = 180;
    s.add(ElementKind::Person, 3.2, 0).angleDeg = 180;
    SceneElement& key = s.add(ElementKind::Softbox, 2.2, -1.2);
    key.angleDeg = std::atan2(1.2, 1.0) * 180 / 3.14159265;
    key.powerPct = 70;
    addCamera(s, 0, 0, "Canon EF 50mm f/1.8 STM");
    return s;
}

double meanOf(const std::vector<uint8_t>& v) {
    double sum = 0;
    for (uint8_t b : v) sum += b;
    return v.empty() ? 0 : sum / v.size();
}

void testLocations() {
    const auto& presets = locationPresets();
    CHECK(presets.size() >= 10);
    bool church = false, cellar = false, studio = false;
    for (const auto& p : presets) {
        Scene s;
        loadLocation(s, p);
        CHECK(s.location == p.id);
        CHECK(s.ambientLuxValue() > 0);
        CHECK(s.shootPoint() != nullptr);
        const Recommendation r = SettingsEngine().compute(s);
        CHECK(r.valid);
        church |= std::string(p.id) == "chiesa";
        cellar |= std::string(p.id) == "cantina";
        studio |= std::string(p.id) == "studio";
    }
    CHECK(church && cellar && studio);
}

void testCommercialLightsAndProps() {
    // Tabella dei tipi: luci commerciali e oggetti di scena.
    CHECK(kindInfo(ElementKind::FluorescentTube).emitsLight && kindInfo(ElementKind::FluorescentTube).commercial);
    CHECK(kindInfo(ElementKind::IncandescentBulb).omnidirectional);
    CHECK(kindInfo(ElementKind::LedBulb).omnidirectional && kindInfo(ElementKind::LedStrip).commercial);
    CHECK(kindInfo(ElementKind::IncandescentBulb).colorTempK < 3000);
    CHECK(kindInfo(ElementKind::MusicStand).category == ElementCategory::Prop);
    CHECK(kindInfo(ElementKind::CustomObject).category == ElementCategory::Prop);
    CHECK(!kindInfo(ElementKind::MusicStand).emitsLight);

    // Lampadina nuda: illumina anche alle spalle; softbox no.
    Scene d;
    d.add(ElementKind::IncandescentBulb, 0, 0).angleDeg = 0;
    d.add(ElementKind::Softbox, 0, 0).angleDeg = 0;
    const SceneElement& bulb = d.elements()[0];
    const SceneElement& box = d.elements()[1];
    CHECK(std::fabs(bulb.directionFactor(-1.0) - 1.0) < 1e-9);
    CHECK(box.directionFactor(-1.0) < 0.5);

    // Oggetto personalizzato: misure e colore salvati e ricaricati.
    Scene s = portraitScene();
    s.add(ElementKind::CustomObject, 2.8, 0.9);
    s.add(ElementKind::MusicStand, 2.9, -0.5);
    SceneElement& obj = s.elements()[s.elements().size() - 2];
    const SceneElement& stand = s.elements().back();
    obj.shape = 1;
    obj.objWidthM = 0.45;
    obj.objDepthM = 0.45;
    obj.objHeightM = 1.05;
    obj.objColor = 0x336699;
    obj.name = "Colonna";
    CHECK(std::fabs(stand.objHeightM - 1.1) < 1e-9);
    CHECK(std::fabs(obj.widthM() - 0.45) < 1e-9 && std::fabs(stand.widthM() - kindInfo(ElementKind::MusicStand).widthM) < 1e-9);
    CHECK(obj.kind == ElementKind::CustomObject && stand.kind == ElementKind::MusicStand);
    s.add(ElementKind::FluorescentTube, 2.0, 1.5).angleDeg = -60;
    s.add(ElementKind::LedBulb, 3.6, 1.2);
    const std::string path = "photohelper_test_props.phs";
    CHECK(s.save(path));
    Scene l;
    CHECK(l.load(path));
    std::remove(path.c_str());
    const SceneElement* lo = nullptr;
    for (const auto& e : l.elements())
        if (e.kind == ElementKind::CustomObject) lo = &e;
    CHECK(lo != nullptr);
    if (lo) {
        CHECK(lo->shape == 1 && lo->objColor == 0x336699u && lo->name == "Colonna");
        CHECK(std::fabs(lo->objWidthM - 0.45) < 1e-6 && std::fabs(lo->objHeightM - 1.05) < 1e-6);
    }
    CHECK(l.toText() == s.toText());

    // Consigli del motore: neon -> dominante verde e resa cromatica; sfarfallio se il tempo è rapido.
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(r.valid);
    bool green = false, cri = false, flicker = false;
    for (const auto& n : r.notes) {
        if (n.find("verde") != std::string::npos) green = true;
        if (n.find("CRI") != std::string::npos) cri = true;
        if (n.find("sfarfallio") != std::string::npos) flicker = true;
    }
    CHECK(green && cri);
    CHECK(flicker == (r.shutterS < 1.0 / 100 * 0.95));

    // Anteprima: la scena con oggetti e lampadine si renderizza e la lampadina accesa schiarisce.
    ShotSettings st;
    st.aperture = r.aperture;
    st.shutterS = r.shutterS;
    st.iso = r.iso;
    st.whiteBalanceK = r.whiteBalanceK;
    const RenderedShot a = renderShot(s, st, 200, 134);
    CHECK(a.jpeg.size() == 200u * 134 * 3);
    Scene off = s;
    for (auto& e : off.elements())
        if (e.info().commercial) e.powerPct = 1;
    const RenderedShot b = renderShot(off, st, 200, 134);
    CHECK(meanOf(a.raw) > meanOf(b.raw));
}

void testAiPromptAndDataset() {
    // Risposta del motore -> testo -> impostazioni lette di nuovo.
    Scene s = portraitScene();
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(r.valid);
    const std::string prompt = aiScenePrompt(s, r);
    CHECK(prompt.find("Scatto: ritratto") != std::string::npos);
    CHECK(prompt.find("Luce: softbox") != std::string::npos);
    CHECK(prompt.find("Luce totale sul soggetto") != std::string::npos);
    CHECK(prompt.find("Canon") == std::string::npos);  // niente marche: solo capacità in numeri
    AiSettings a;
    CHECK(parseAiAnswer(aiAnswer(r), a));
    CHECK(std::fabs(a.aperture - r.aperture) < 0.051 && a.iso == r.iso && a.whiteBalanceK == r.whiteBalanceK);
    CHECK(std::fabs(std::log2(a.shutterS / r.shutterS)) < 0.05);
    CHECK(parseAiAnswer("Diaframma f/8 | Tempo 2\" | ISO 100 | Bianco 5600 K", a) && std::fabs(a.shutterS - 2) < 1e-9);
    CHECK(!parseAiAnswer("non so", a));

    // Dataset: righe JSON riproducibili con lo stesso seme.
    std::ostringstream d1, d2;
    CHECK(writeAiDataset(20, 5, d1) == 20);
    writeAiDataset(20, 5, d2);
    CHECK(d1.str() == d2.str());
    CHECK(d1.str().find("{\"prompt\": \"<scena>\\n") == 0);
    CHECK(d1.str().find("<fine>\"}") != std::string::npos);

    // Modello locale (se c'è il modello mini nel repository): deve dare impostazioni sensate.
    std::string model = PHOTOHELPER_SOURCE_DIR "/models/photohelper-mini.gguf";
    if (const char* env = std::getenv("PHOTOHELPER_TEST_MODEL")) model = env;
    std::FILE* f = std::fopen(model.c_str(), "rb");
    if (!LocalLlm::available() || !f) {
        std::printf("Modello locale non disponibile: test llama.cpp saltati\n");
        if (f) std::fclose(f);
        return;
    }
    std::fclose(f);
    LocalLlm llm;
    std::string err, out;
    CHECK(llm.load(model, err));
    CHECK(llm.isPhotoHelperModel());
    CHECK(llm.generate(aiChatPrompt(prompt), 120, kAiAnswerEnd, out, err));
    AiSettings m;
    CHECK(parseAiAnswer(out, m));
    const double evModel = std::log2(m.aperture * m.aperture / std::max(1e-6, m.shutterS)) - std::log2(std::max(1, m.iso) / 100.0);
    const double evEngine = std::log2(r.aperture * r.aperture / r.shutterS) - std::log2(r.iso / 100.0);
    CHECK(std::fabs(evModel - evEngine) < 1.5);
    std::printf("Modello locale: %s\n", out.substr(0, out.find('\n')).c_str());
}

void testPersonalDataset() {
    Scene s = portraitScene();
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(r.valid);
    // Foto senza EXIF: non entra nel dataset.
    PhotoAnalysis a;
    bool ok = true;
    std::string why;
    PersonalDataset::fromAnalysis("/foto/IMG_1.JPG", a, s, r, ok, why);
    CHECK(!ok && !why.empty());
    // Foto con EXIF e correzione di uno stop di ISO.
    a.exif.aperture = 4;
    a.exif.shutterS = 1.0 / 125;
    a.exif.iso = 400;
    a.hasNewSettings = true;
    a.newAperture = 4;
    a.newShutterS = 1.0 / 125;
    a.newIso = 800;
    PersonalExample e = PersonalDataset::fromAnalysis("/foto/IMG_1.JPG", a, s, r, ok, why);
    CHECK(ok && e.photo == "IMG_1.JPG" && e.shot.iso == 400 && e.corrected.iso == 800);

    const std::string path = (std::filesystem::temp_directory_path() / "photohelper_test_dataset.jsonl").string();
    std::remove(path.c_str());
    PersonalDataset d;
    d.load(path);
    CHECK(d.upsert(e) == 0);
    CHECK(d.upsert(e) == 0);  // stessa foto: aggiornata, non duplicata
    CHECK(d.examples().size() == 1 && d.untrainedCount() == 1);
    // Non valutata: impara le impostazioni corrette.
    CHECK(PersonalDataset::target(d.examples()[0]).iso == 800 && PersonalDataset::copies(d.examples()[0]) == 1);
    // Gradita: impara quelle usate, con più peso.
    CHECK(d.setRating(e.id, 5));
    CHECK(PersonalDataset::target(d.examples()[0]).iso == 400 && PersonalDataset::copies(d.examples()[0]) == 3);
    CHECK(PersonalDataset::targetAnswer(d.examples()[0]).find("ISO 400") != std::string::npos);
    // Non gradita ma senza correzioni: non usata.
    PersonalExample bad = e;
    bad.id = "altra";
    bad.corrected = bad.shot;
    bad.rating = 1;
    d.upsert(bad);
    CHECK(d.examples().size() == 2 && d.usableCount() == 1);
    // Salvataggio e rilettura.
    d.markAllTrained();
    CHECK(d.untrainedCount() == 0);
    CHECK(d.save());
    PersonalDataset d2;
    CHECK(d2.load(path));
    CHECK(d2.examples().size() == 2);
    const PersonalExample* back = d2.find(e.id);
    CHECK(back && back->rating == 5 && back->trained && back->scenePrompt == e.scenePrompt &&
          back->answerRest == e.answerRest && back->corrected.iso == 800 &&
          std::fabs(back->shot.shutterS - 1.0 / 125) < 1e-7);
    d2.setRating(e.id, 4);
    CHECK(d2.untrainedCount() == 1);
    // Testi per l'addestramento: 2 copie della foto gradita + 10 scene del motore.
    const auto texts = d2.trainingTexts(10, 3);
    CHECK(texts.size() == 12);
    CHECK(texts[0].rfind("<scena>\n", 0) == 0 && texts[0].find("<fine>") != std::string::npos);
    std::ostringstream js;
    CHECK(d2.exportJsonl(js, 5, 3) == 7);
    CHECK(js.str().find("{\"prompt\": \"<scena>") == 0);
    CHECK(d2.remove("altra") && d2.examples().size() == 1);
    std::remove(path.c_str());

    // Addestramento in-app (se c'è il modello mini): breve, solo per verificare che funzioni.
    std::string model = PHOTOHELPER_SOURCE_DIR "/models/photohelper-mini.gguf";
    std::FILE* f = std::fopen(model.c_str(), "rb");
    if (!localTrainingAvailable() || !f) {
        if (f) std::fclose(f);
        return;
    }
    std::fclose(f);
    TrainOptions opt;
    opt.epochs = 1;
    opt.context = 128;
    const std::string out = (std::filesystem::temp_directory_path() / "photohelper_test_personale.gguf").string();
    int calls = 0;
    std::string err;
    const bool trained = trainLocalModel(model, d2.trainingTexts(16, 9), out, opt, [&](const TrainProgress& p) {
        ++calls;
        return p.fraction <= 1.0;
    }, err);
    CHECK(trained);
    if (!trained) std::printf("addestramento: %s\n", err.c_str());
    CHECK(calls > 0);
    LocalLlm llm;
    CHECK(llm.load(out, err) && llm.isPhotoHelperModel());
    std::string answer;
    CHECK(llm.generate(aiChatPrompt(e.scenePrompt), 120, kAiAnswerEnd, answer, err));
    AiSettings got;
    CHECK(parseAiAnswer(answer, got));
    std::printf("Modello personale (1 epoca): %s\n", answer.substr(0, answer.find('\n')).c_str());
    std::remove(out.c_str());
}

void testShotRender() {
    Scene s = portraitScene();
    const Recommendation r = SettingsEngine().compute(s);
    CHECK(r.valid);
    ShotSettings st;
    st.aperture = r.aperture;
    st.shutterS = r.shutterS;
    st.iso = r.iso;
    st.whiteBalanceK = r.whiteBalanceK;
    const RenderedShot ok = renderShot(s, st, 240, 160);
    CHECK(ok.width == 240 && ok.height == 160);
    CHECK(ok.jpeg.size() == 240u * 160 * 3 && ok.raw.size() == ok.jpeg.size());
    CHECK(ok.clippedJpegPct < 3);
    const double mOk = meanOf(ok.jpeg);
    CHECK(mOk > 40 && mOk < 200);
    // Tre stop in più: il JPEG brucia molte alte luci, il RAW meno.
    ShotSettings over = st;
    over.shutterS *= 8;
    const RenderedShot o = renderShot(s, over, 240, 160);
    CHECK(meanOf(o.jpeg) > mOk + 30);
    CHECK(o.clippedJpegPct > o.clippedRawPct);
    // Sviluppo del RAW: -2 EV scurisce senza cambiare lo scatto.
    over.rawExposureEv = -2;
    const RenderedShot o2 = renderShot(s, over, 240, 160);
    CHECK(meanOf(o2.raw) < meanOf(o.raw) - 20);
    CHECK(o2.jpeg == o.jpeg);
    // Bilanciamento: colore di una sorgente calda rispetto a una fredda.
    double warm[3], cold[3];
    kelvinToRgb(3000, warm);
    kelvinToRgb(8000, cold);
    CHECK(warm[0] / warm[2] > 1.5 && cold[0] / cold[2] < 1.0);
    // Sovracampionamento e sviluppo separato: stesso risultato di renderShot, esposizione simile.
    const LinearShot lin = renderLinear(s, st, 240, 160, 2);
    CHECK(lin.width == 240 && lin.lin.size() == 240u * 160 * 3);
    const RenderedShot dev = develop(lin, st);
    CHECK(std::fabs(meanOf(dev.jpeg) - mOk) < 6);
    const RenderedShot big = renderShot(s, st, 960, 640);
    CHECK(big.jpeg.size() == 960u * 640 * 3 && std::fabs(meanOf(big.jpeg) - mOk) < 8);
    // Senza punto di scatto non c'è immagine.
    Scene empty;
    CHECK(renderShot(empty, st, 100, 100).jpeg.empty());
}

// Costruisce un finto RAW TIFF (big endian) con EXIF e un JPEG incorporato.
std::vector<uint8_t> fakeRaw() {
    std::vector<uint8_t> f;
    auto u16 = [&](uint16_t v) { f.push_back(v >> 8); f.push_back(v & 0xFF); };
    auto u32 = [&](uint32_t v) { u16(v >> 16); u16(v & 0xFFFF); };
    auto entry = [&](uint16_t tag, uint16_t type, uint32_t count, uint32_t value) { u16(tag); u16(type); u32(count); u32(value); };
    f = {'M', 'M', 0, 42};
    u32(8);
    // IFD0 a 8: Make, Model, puntatore Exif IFD.
    u16(3);
    entry(0x010F, 2, 6, 100);
    entry(0x0110, 2, 9, 110);
    entry(0x8769, 4, 1, 130);
    u32(0);
    f.resize(100, 0);
    for (char c : std::string("Canon")) f.push_back(c);
    f.push_back(0);
    f.resize(110, 0);
    for (char c : std::string("EOS 250D")) f.push_back(c);
    f.push_back(0);
    f.resize(130, 0);
    // Exif IFD a 130: tempo 1/200, f/5.6, ISO 800, focale 35 mm.
    u16(4);
    entry(0x829A, 5, 1, 200);
    entry(0x829D, 5, 1, 208);
    entry(0x8827, 3, 1, 800u << 16);
    entry(0x920A, 5, 1, 216);
    u32(0);
    f.resize(200, 0);
    u32(1); u32(200);
    u32(56); u32(10);
    u32(35); u32(1);
    f.resize(512, 0);
    // JPEG minimale (SOI, SOF0, SOS, dati, EOI) di più di 1 KB.
    const size_t start = f.size();
    const uint8_t head[] = {0xFF, 0xD8, 0xFF, 0xC0, 0x00, 0x0B, 8, 0, 16, 0, 16, 1, 1, 0x11, 0, 0xFF, 0xDA, 0x00, 0x08, 1, 1, 0, 0, 0x3F, 0};
    f.insert(f.end(), std::begin(head), std::end(head));
    for (int i = 0; i < 1500; ++i) f.push_back(static_cast<uint8_t>(i % 200));
    f.push_back(0xFF); f.push_back(0x00);  // byte di riempimento nei dati compressi
    f.push_back(0xFF); f.push_back(0xD9);
    (void)start;
    f.resize(f.size() + 64, 0);
    return f;
}

void testExifAndEmbeddedJpeg() {
    const std::vector<uint8_t> raw = fakeRaw();
    const ExifInfo ex = parseExif(raw);
    CHECK(ex.present);
    CHECK(ex.make == "Canon");
    CHECK(ex.model == "EOS 250D");
    CHECK(std::fabs(ex.shutterS - 1.0 / 200) < 1e-9);
    CHECK(std::fabs(ex.aperture - 5.6) < 1e-9);
    CHECK(ex.iso == 800);
    CHECK(std::fabs(ex.focalMm - 35) < 1e-9);
    const auto jpg = extractEmbeddedJpeg(raw);
    CHECK(jpg.size() == 25 + 1500 + 4);
    CHECK(jpg.size() > 4 && jpg[0] == 0xFF && jpg[1] == 0xD8 && jpg[jpg.size() - 2] == 0xFF && jpg[jpg.size() - 1] == 0xD9);
    // EXIF dentro un JPEG (APP1).
    std::vector<uint8_t> jpeg = {0xFF, 0xD8, 0xFF, 0xE1};
    const std::vector<uint8_t> tiff(raw.begin(), raw.begin() + 230);
    const size_t len = 2 + 6 + tiff.size();
    jpeg.push_back(static_cast<uint8_t>(len >> 8));
    jpeg.push_back(static_cast<uint8_t>(len & 0xFF));
    for (char c : std::string("Exif")) jpeg.push_back(c);
    jpeg.push_back(0);
    jpeg.push_back(0);
    jpeg.insert(jpeg.end(), tiff.begin(), tiff.end());
    jpeg.push_back(0xFF);
    jpeg.push_back(0xD9);
    const ExifInfo ej = parseExif(jpeg);
    CHECK(ej.iso == 800 && ej.model == "EOS 250D");
    CHECK(isRawExtension("foto.CR2") && isRawExtension("a/b.nef") && !isRawExtension("foto.jpg"));
}

void testPhotoAnalysis() {
    Scene s = portraitScene();
    const Recommendation r = SettingsEngine().compute(s);
    ShotSettings st;
    st.aperture = r.aperture;
    st.shutterS = r.shutterS;
    st.iso = r.iso;
    st.whiteBalanceK = r.whiteBalanceK;
    const int W = 300, H = 200;
    auto analyze = [&](double factor, PhotoAnalysis& out) {
        ShotSettings x = st;
        x.shutterS *= factor;
        const RenderedShot shot = renderShot(s, x, W, H);
        ExifInfo ex;
        ex.present = true;
        ex.aperture = x.aperture;
        ex.shutterS = x.shutterS;
        ex.iso = x.iso;
        ex.focalMm = 50;
        out = analyzePhoto(shot.jpeg.data(), W, H, ex, s, r);
    };
    PhotoAnalysis under, over;
    analyze(1.0 / 8, under);
    analyze(8, over);
    CHECK(under.exposureCorrectionEv >= 1.5);
    CHECK(over.exposureCorrectionEv <= -0.5);
    CHECK(over.stats.clipHighPct > under.stats.clipHighPct);
    // Sottoesposta: la luce principale va potenziata o avvicinata.
    CHECK(!under.changes.empty());
    Scene fixed = s;
    const SceneElement* keyBefore = nullptr;
    for (const auto& e : s.elements())
        if (e.kind == ElementKind::Softbox) keyBefore = &e;
    CHECK(applyChanges(fixed, under.changes) == 1);
    const SceneElement* keyAfter = fixed.find(keyBefore->id);
    const double dBefore = std::hypot(keyBefore->x - 3.2, keyBefore->y);
    const double dAfter = std::hypot(keyAfter->x - 3.2, keyAfter->y);
    CHECK(keyAfter->powerPct > keyBefore->powerPct || dAfter < dBefore - 0.1);
    // Sovraesposta: potenza ridotta e nuove impostazioni più scure.
    CHECK(!over.changes.empty() && over.changes[0].newPowerPct < 70);
    CHECK(over.hasNewSettings);
    const double evOld = std::log2(st.aperture * st.aperture / (st.shutterS * 8)) - std::log2(st.iso / 100.0);
    const double evNew = std::log2(over.newAperture * over.newAperture / over.newShutterS) - std::log2(over.newIso / 100.0);
    CHECK(evNew > evOld + 0.3);
    // Dominante calda: immagine grigia tinta di arancione.
    std::vector<uint8_t> warm(static_cast<size_t>(W) * H * 3);
    for (size_t i = 0; i < warm.size(); i += 3) {
        warm[i] = 170;
        warm[i + 1] = 128;
        warm[i + 2] = 95;
    }
    const PhotoAnalysis w = analyzePhoto(warm.data(), W, H, ExifInfo(), s, r);
    CHECK(w.stats.redBlueRatio > 1.5);
    CHECK(w.suggestedWhiteBalanceK > 0 && w.suggestedWhiteBalanceK < r.whiteBalanceK);
    CHECK(w.stats.sharpness < 1);  // immagine uniforme
    // Rumore: grigio con rumore casuale.
    std::vector<uint8_t> noisy(static_cast<size_t>(W) * H * 3);
    unsigned seed = 1;
    for (size_t i = 0; i < noisy.size(); i += 3) {
        seed = seed * 1103515245 + 12345;
        const int n = static_cast<int>((seed >> 16) % 25) - 12;
        noisy[i] = noisy[i + 1] = noisy[i + 2] = static_cast<uint8_t>(120 + n);
    }
    const PhotoAnalysis nz = analyzePhoto(noisy.data(), W, H, ExifInfo(), s, r);
    CHECK(nz.stats.noiseSigma > 3);
}

void testPreferences() {
    const std::string path = EquipmentDatabase::libraryDir() + "/prefs_test/preferenze.txt";
    Preferences p;
    p.set("finestra.w", 1280);
    p.set("piano.righelli", false);
    p.set("nome", std::string("a=b c"));
    CHECK(p.save(path));
    Preferences q;
    CHECK(q.load(path));
    CHECK(q.getInt("finestra.w", 0) == 1280);
    CHECK(!q.getBool("piano.righelli", true));
    CHECK(q.getString("nome") == "a=b c");
    CHECK(q.getInt("mancante", 7) == 7 && !q.has("mancante"));
    Preferences missing;
    CHECK(!missing.load(path + ".non_esiste"));
    std::remove(path.c_str());
}

}  // namespace

int main() {
    // La libreria personalizzata dei test va in una cartella temporanea, non in quella dell'utente.
#ifdef _WIN32
    _putenv("PHOTOHELPER_LIBRARY_DIR=photohelper_test_library");
#else
    setenv("PHOTOHELPER_LIBRARY_DIR", "/tmp/photohelper_test_library", 1);
#endif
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
    testCustomLibrary();
    testLightCatalog();
    testPreferences();
    testLocations();
    testShotRender();
    testCommercialLightsAndProps();
    testAiPromptAndDataset();
    testPersonalDataset();
    testExifAndEmbeddedJpeg();
    testPhotoAnalysis();
    testGpuMatchesCpu();
    std::printf("%d controlli, %d falliti\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
