#include "Equipment.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#ifdef _WIN32
#  include <direct.h>
#endif

namespace ph {

const char* mountName(Mount m) {
    switch (m) {
        case Mount::CanonEF: return "Canon EF/EF-S";
        case Mount::CanonRF: return "Canon RF/RF-S";
        case Mount::NikonF: return "Nikon F";
        case Mount::NikonZ: return "Nikon Z";
        case Mount::SonyE: return "Sony E/FE";
        case Mount::FujiX: return "Fujifilm X";
        case Mount::MFT: return "Micro 4/3";
        case Mount::LMount: return "L-Mount";
    }
    return "?";
}

double Camera::cropFactor() const {
    const double fullFrameDiagonal = std::sqrt(36.0 * 36.0 + 24.0 * 24.0);
    const double diag = std::sqrt(sensorWidthMm * sensorWidthMm + sensorHeightMm * sensorHeightMm);
    return fullFrameDiagonal / diag;
}

double Camera::pixelPitchUm() const {
    const double pixels = megapixels * 1e6;
    const double area = sensorWidthMm * sensorHeightMm;  // mm^2
    return std::sqrt(area / pixels) * 1000.0;
}

double Lens::maxApertureAt(double focal) const {
    if (isPrime() || focal <= focalMin) return apertureWide;
    if (focal >= focalMax) return apertureTele;
    const double t = (focal - focalMin) / (focalMax - focalMin);
    return apertureWide + t * (apertureTele - apertureWide);
}

namespace {
constexpr double S4000 = 1.0 / 4000.0;
constexpr double S8000 = 1.0 / 8000.0;
}  // namespace

EquipmentDatabase::EquipmentDatabase() {
    loadBuiltins();
    for (auto& c : cameras_) c.key = c.displayName();
    for (auto& l : lenses_) l.key = l.name;
    builtinCameras_ = cameras_;
    builtinLenses_ = lenses_;
    loadBuiltinLights();
    mergeCatalog();
    cameras_ = builtinCameras_;
    lenses_ = builtinLenses_;
    lights_ = builtinLights_;
}

void EquipmentDatabase::loadBuiltinLights() {
    // Valori indicativi dalle schede dei produttori. Luci continue: lux a 1 m alla massima potenza con
    // il modificatore tipico del tipo (softbox, ombrello...); lampadine nude: flusso / 4 pi.
    // marca, modello, tipo, W, lux a 1 m, numero guida, K, K min, K max, CRI, prezzo, note
    builtinLights_ = {
        // Pannelli LED
        {"Godox", "LED500LR", "led", 34, 2600, 0, 5600, 3300, 5600, 96, 120, "Pannello bicolore con alette"},
        {"Neewer", "660 PRO II", "led", 50, 4800, 0, 5600, 3200, 5600, 97, 150, "Pannello RGB con app"},
        {"Aputure", "amaran P60x", "led", 60, 4400, 0, 5600, 3200, 6500, 95, 300, "Pannello morbido bicolore"},
        {"Nanlite", "Lumipad 25", "led", 25, 1300, 0, 5600, 3200, 5600, 95, 90, "Pannello sottile da tavolo"},
        {"Elgato", "Key Light", "led", 45, 1500, 0, 5600, 2900, 7000, 94, 180, "Pannello per streaming"},
        {"Ulanzi", "VL49", "led", 5, 450, 0, 5500, 2500, 6500, 95, 25, "Mini LED da slitta"},
        // Luci COB con softbox
        {"Godox", "SL60W + softbox 60x90", "softbox", 60, 1500, 0, 5600, 0, 0, 95, 160, "COB daylight"},
        {"Godox", "SL150W II + softbox", "softbox", 150, 3500, 0, 5600, 0, 0, 96, 280, "COB daylight"},
        {"Aputure", "amaran 100d S + Light Dome Mini", "softbox", 130, 3000, 0, 5600, 0, 0, 95, 330, "COB daylight"},
        {"Aputure", "amaran 200x S + Light Dome", "softbox", 200, 4500, 0, 5600, 2700, 6500, 95, 450, "COB bicolore"},
        {"Aputure", "LS 300d II + Light Dome II", "softbox", 350, 7500, 0, 5600, 0, 0, 96, 1100, "COB professionale"},
        {"Nanlite", "Forza 60 + softbox", "softbox", 88, 1800, 0, 5600, 0, 0, 96, 300, "COB compatto"},
        {"Neewer", "CB60 + softbox", "softbox", 70, 1500, 0, 5600, 0, 0, 97, 120, "COB economico"},
        // Ombrelli
        {"Godox", "SL60W + ombrello", "umbrella", 60, 1200, 0, 5600, 0, 0, 95, 140, "Ombrello diffusore 85 cm"},
        {"Aputure", "amaran 200d S + ombrello", "umbrella", 200, 3500, 0, 5600, 0, 0, 95, 380, "Ombrello profondo"},
        // Flash (numero guida a ISO 100 in metri, testa a circa 50 mm)
        {"Godox", "V1", "flash", 76, 0, 45, 5600, 0, 0, 0, 230, "Testa tonda, batteria al litio"},
        {"Godox", "TT600", "flash", 60, 0, 36, 5600, 0, 0, 0, 70, "Speedlite manuale"},
        {"Godox", "AD200 Pro", "flash", 200, 0, 52, 5600, 0, 0, 0, 350, "Flash tascabile 200 Ws"},
        {"Godox", "AD600 Pro", "flash", 600, 0, 87, 5600, 0, 0, 0, 800, "Flash da esterno 600 Ws"},
        {"Profoto", "A10", "flash", 76, 0, 50, 5600, 0, 0, 0, 1100, "Testa tonda"},
        {"Profoto", "B10X", "flash", 250, 0, 58, 5600, 0, 0, 0, 1900, "Flash compatto 250 Ws"},
        {"Elinchrom", "ELC 500", "flash", 500, 0, 64, 5500, 0, 0, 0, 900, "Flash da studio"},
        {"Yongnuo", "YN560 IV", "flash", 60, 0, 38, 5600, 0, 0, 0, 70, "Speedlite manuale"},
        {"Canon", "Speedlite EL-100", "flash", 26, 0, 24, 5600, 0, 0, 0, 200, "Speedlite compatto"},
        {"Nikon", "SB-700", "flash", 28, 0, 28, 5600, 0, 0, 0, 330, "Speedlite"},
        {"Sony", "HVL-F60RM2", "flash", 60, 0, 40, 5600, 0, 0, 0, 550, "Speedlite"},
        // Ring light
        {"Neewer", "Ring light 18\"", "ringlight", 55, 1500, 0, 5600, 3200, 5600, 95, 90, "Anello bicolore"},
        {"Godox", "LR160", "ringlight", 20, 700, 0, 5600, 3200, 5600, 95, 70, "Anello 16\""},
        {"Elgato", "Ring Light", "ringlight", 45, 1100, 0, 5600, 2900, 7000, 94, 200, "Anello per streaming"},
        // Tubi fluorescenti
        {"Philips", "MASTER TL-D Super 80 36W/840", "neon", 36, 420, 0, 4000, 0, 0, 85, 6, "T8 120 cm, 3350 lm"},
        {"Philips", "MASTER TL-D Super 80 58W/840", "neon", 58, 650, 0, 4000, 0, 0, 85, 8, "T8 150 cm, 5200 lm"},
        {"Osram", "Lumilux T8 L 36W/865", "neon", 36, 400, 0, 6500, 0, 0, 80, 6, "T8 120 cm, luce fredda"},
        {"Osram", "L 18W/830", "neon", 18, 170, 0, 3000, 0, 0, 80, 5, "T8 60 cm, luce calda"},
        {"Ledvance", "Tubo LED T8 18W/840", "neon", 18, 350, 0, 4000, 0, 0, 80, 9, "Sostituto LED del tubo da 36 W"},
        // Lampadine a incandescenza e alogene
        {"Osram", "Classic A 60W", "incandescenza", 60, 55, 0, 2700, 0, 0, 100, 2, "710 lm"},
        {"Philips", "Standard 100W", "incandescenza", 100, 105, 0, 2700, 0, 0, 100, 2, "1340 lm"},
        {"Philips", "Standard 40W", "incandescenza", 40, 33, 0, 2700, 0, 0, 100, 2, "415 lm"},
        {"Osram", "Halogen Classic 46W", "incandescenza", 46, 56, 0, 2800, 0, 0, 100, 3, "Alogena, 700 lm"},
        {"Segula", "Vintage 40W", "incandescenza", 40, 22, 0, 2200, 0, 0, 100, 8, "Filamento decorativo, 280 lm"},
        // Lampadine LED
        {"Philips", "LED Classic E27 8.5W", "lampadina_led", 8.5, 64, 0, 2700, 0, 0, 80, 4, "806 lm"},
        {"Philips", "Hue White and Color E27", "lampadina_led", 9, 85, 0, 4000, 2000, 6500, 80, 45, "1100 lm, colori"},
        {"Ledvance", "LED Classic E27 13W", "lampadina_led", 13, 120, 0, 4000, 0, 0, 80, 6, "1521 lm"},
        {"IKEA", "TRADFRI E27 806 lm", "lampadina_led", 8.9, 64, 0, 2700, 2200, 4000, 80, 12, "Regolabile"},
        {"Xiaomi", "Mi Smart LED Bulb Essential", "lampadina_led", 9, 75, 0, 4000, 1700, 6500, 80, 12, "950 lm"},
        {"Osram", "Parathom Pro E27 14W", "lampadina_led", 14, 120, 0, 2700, 0, 0, 95, 15, "1521 lm, CRI 95"},
        // Strisce LED (per metro)
        {"Philips", "Hue Lightstrip Plus (1 m)", "striscia_led", 10, 130, 0, 4000, 2000, 6500, 80, 30, "Prolunga da 1 m"},
        {"Govee", "Striscia RGBIC (1 m)", "striscia_led", 7, 80, 0, 4000, 2700, 6500, 80, 10, "RGB"},
        {"Ledvance", "LED Strip Performance (1 m)", "striscia_led", 14, 160, 0, 4000, 0, 0, 90, 12, "14 W/m"},
        {"Nanlite", "PavoTube II 6C", "striscia_led", 7, 160, 0, 5600, 2700, 7500, 96, 150, "Tubo RGB per video"},
    };
    for (auto& l : builtinLights_) l.key = l.displayName();
}

std::vector<std::string> EquipmentDatabase::lightBrands() const {
    std::vector<std::string> b;
    for (const auto& l : lights_)
        if (std::find(b.begin(), b.end(), l.brand) == b.end()) b.push_back(l.brand);
    std::sort(b.begin(), b.end());
    return b;
}

int EquipmentDatabase::findLight(const std::string& displayName) const {
    for (int i = 0; i < static_cast<int>(lights_.size()); ++i)
        if (lights_[i].displayName() == displayName) return i;
    return -1;
}

void EquipmentDatabase::loadBuiltins() {
    // brand, modello, innesto, formato, larghezza, altezza, MP, ISO base, ISO max, ISO usabile,
    // IBIS, stop IBIS, tempo min, sincro flash, video, prezzo
    cameras_ = {
        {"Canon", "EOS 2000D", Mount::CanonEF, "APS-C", 22.3, 14.9, 24.1, 100, 6400, 1600, false, 0, S4000, 1.0 / 200, "Full HD 30p", 400},
        {"Canon", "EOS 250D", Mount::CanonEF, "APS-C", 22.3, 14.9, 24.1, 100, 25600, 3200, false, 0, S4000, 1.0 / 200, "4K 25p", 600},
        {"Canon", "EOS R100", Mount::CanonRF, "APS-C", 22.3, 14.9, 24.1, 100, 12800, 3200, false, 0, S4000, 1.0 / 200, "4K 25p (crop)", 480},
        {"Canon", "EOS R50", Mount::CanonRF, "APS-C", 22.3, 14.9, 24.2, 100, 32000, 6400, false, 0, S4000, 1.0 / 200, "4K 30p", 700},
        {"Canon", "EOS R10", Mount::CanonRF, "APS-C", 22.2, 14.8, 24.2, 100, 32000, 6400, false, 0, S8000, 1.0 / 200, "4K 60p", 900},
        {"Nikon", "D3500", Mount::NikonF, "APS-C", 23.5, 15.6, 24.2, 100, 25600, 3200, false, 0, S4000, 1.0 / 200, "Full HD 60p", 450},
        {"Nikon", "D5600", Mount::NikonF, "APS-C", 23.5, 15.6, 24.2, 100, 25600, 3200, false, 0, S4000, 1.0 / 200, "Full HD 60p", 550},
        {"Nikon", "Z30", Mount::NikonZ, "APS-C", 23.5, 15.7, 20.9, 100, 51200, 6400, false, 0, S4000, 1.0 / 200, "4K 30p", 650},
        {"Nikon", "Z50", Mount::NikonZ, "APS-C", 23.5, 15.7, 20.9, 100, 51200, 6400, false, 0, S4000, 1.0 / 200, "4K 30p", 800},
        {"Nikon", "Z fc", Mount::NikonZ, "APS-C", 23.5, 15.7, 20.9, 100, 51200, 6400, false, 0, S4000, 1.0 / 200, "4K 30p", 850},
        {"Sony", "A6100", Mount::SonyE, "APS-C", 23.5, 15.6, 24.2, 100, 32000, 6400, false, 0, S4000, 1.0 / 160, "4K 30p", 700},
        {"Sony", "A6400", Mount::SonyE, "APS-C", 23.5, 15.6, 24.2, 100, 32000, 6400, false, 0, S4000, 1.0 / 160, "4K 30p", 850},
        {"Sony", "ZV-E10", Mount::SonyE, "APS-C", 23.5, 15.6, 24.2, 100, 32000, 6400, false, 0, S4000, 1.0 / 160, "4K 30p", 600},
        {"Sony", "A7 III (usata)", Mount::SonyE, "Full Frame", 35.6, 23.8, 24.2, 100, 51200, 12800, true, 5.0, S8000, 1.0 / 250, "4K 30p", 1100},
        {"Fujifilm", "X-T30 II", Mount::FujiX, "APS-C", 23.5, 15.6, 26.1, 160, 12800, 6400, false, 0, S4000, 1.0 / 180, "4K 30p", 850},
        {"Fujifilm", "X-S10", Mount::FujiX, "APS-C", 23.5, 15.6, 26.1, 160, 12800, 6400, true, 6.0, S4000, 1.0 / 180, "4K 30p", 900},
        {"Panasonic", "Lumix G7", Mount::MFT, "MFT", 17.3, 13.0, 16.0, 200, 25600, 1600, false, 0, S4000, 1.0 / 160, "4K 30p", 400},
        {"Panasonic", "Lumix G80/G85", Mount::MFT, "MFT", 17.3, 13.0, 16.0, 200, 25600, 1600, true, 5.0, S4000, 1.0 / 160, "4K 30p", 550},
        {"OM System", "OM-D E-M10 Mark IV", Mount::MFT, "MFT", 17.3, 13.0, 20.3, 200, 25600, 3200, true, 4.5, S4000, 1.0 / 250, "4K 30p", 650},
        {"Panasonic", "Lumix S5", Mount::LMount, "Full Frame", 35.6, 23.8, 24.2, 100, 51200, 12800, true, 5.0, S8000, 1.0 / 200, "4K 60p (crop)", 1200},
    };

    // nome, innesto, focale min, focale max, f/ wide, f/ tele, f/ min, stabilizzato, stop IS, MFD, prezzo
    lenses_ = {
        // Canon EF / EF-S
        {"Canon EF-S 18-55mm f/4-5.6 IS STM", Mount::CanonEF, 18, 55, 4.0, 5.6, 22, true, 4.0, 0.25, 200},
        {"Canon EF 50mm f/1.8 STM", Mount::CanonEF, 50, 50, 1.8, 1.8, 22, false, 0, 0.35, 130},
        {"Canon EF-S 24mm f/2.8 STM", Mount::CanonEF, 24, 24, 2.8, 2.8, 22, false, 0, 0.16, 150},
        {"Canon EF-S 55-250mm f/4-5.6 IS STM", Mount::CanonEF, 55, 250, 4.0, 5.6, 32, true, 3.5, 0.85, 300},
        {"Sigma 18-35mm f/1.8 DC HSM Art (EF)", Mount::CanonEF, 18, 35, 1.8, 1.8, 16, false, 0, 0.28, 650},
        // Canon RF / RF-S
        {"Canon RF-S 18-45mm f/4.5-6.3 IS STM", Mount::CanonRF, 18, 45, 4.5, 6.3, 22, true, 4.0, 0.20, 250},
        {"Canon RF 50mm f/1.8 STM", Mount::CanonRF, 50, 50, 1.8, 1.8, 22, false, 0, 0.30, 200},
        {"Canon RF 16mm f/2.8 STM", Mount::CanonRF, 16, 16, 2.8, 2.8, 22, false, 0, 0.13, 300},
        {"Canon RF-S 55-210mm f/5-7.1 IS STM", Mount::CanonRF, 55, 210, 5.0, 7.1, 32, true, 4.5, 0.70, 400},
        {"Canon RF 85mm f/2 Macro IS STM", Mount::CanonRF, 85, 85, 2.0, 2.0, 29, true, 5.0, 0.35, 600},
        // Nikon F
        {"Nikon AF-P DX 18-55mm f/3.5-5.6G VR", Mount::NikonF, 18, 55, 3.5, 5.6, 22, true, 4.0, 0.25, 180},
        {"Nikon AF-S DX 35mm f/1.8G", Mount::NikonF, 35, 35, 1.8, 1.8, 22, false, 0, 0.30, 200},
        {"Nikon AF-S 50mm f/1.8G", Mount::NikonF, 50, 50, 1.8, 1.8, 16, false, 0, 0.45, 220},
        {"Nikon AF-P DX 70-300mm f/4.5-6.3G VR", Mount::NikonF, 70, 300, 4.5, 6.3, 32, true, 4.0, 1.10, 350},
        // Nikon Z
        {"Nikon Z DX 16-50mm f/3.5-6.3 VR", Mount::NikonZ, 16, 50, 3.5, 6.3, 22, true, 4.5, 0.20, 300},
        {"Nikon Z 40mm f/2", Mount::NikonZ, 40, 40, 2.0, 2.0, 16, false, 0, 0.29, 280},
        {"Nikon Z 28mm f/2.8", Mount::NikonZ, 28, 28, 2.8, 2.8, 16, false, 0, 0.19, 280},
        {"Nikon Z DX 50-250mm f/4.5-6.3 VR", Mount::NikonZ, 50, 250, 4.5, 6.3, 32, true, 5.0, 0.50, 350},
        {"Nikon Z DX 24mm f/1.7", Mount::NikonZ, 24, 24, 1.7, 1.7, 16, false, 0, 0.18, 300},
        // Sony E / FE
        {"Sony E PZ 16-50mm f/3.5-5.6 OSS", Mount::SonyE, 16, 50, 3.5, 5.6, 22, true, 3.0, 0.25, 250},
        {"Sigma 30mm f/1.4 DC DN Contemporary (E)", Mount::SonyE, 30, 30, 1.4, 1.4, 16, false, 0, 0.30, 300},
        {"Sony FE 50mm f/1.8", Mount::SonyE, 50, 50, 1.8, 1.8, 22, false, 0, 0.45, 220},
        {"Sony E 55-210mm f/4.5-6.3 OSS", Mount::SonyE, 55, 210, 4.5, 6.3, 32, true, 3.0, 1.00, 300},
        {"Viltrox AF 23mm f/1.4 (E)", Mount::SonyE, 23, 23, 1.4, 1.4, 16, false, 0, 0.30, 280},
        {"Sony FE 28-70mm f/3.5-5.6 OSS", Mount::SonyE, 28, 70, 3.5, 5.6, 22, true, 3.0, 0.30, 400},
        // Fujifilm X
        {"Fujifilm XC 15-45mm f/3.5-5.6 OIS PZ", Mount::FujiX, 15, 45, 3.5, 5.6, 22, true, 3.0, 0.13, 250},
        {"Fujifilm XF 35mm f/2 R WR", Mount::FujiX, 35, 35, 2.0, 2.0, 16, false, 0, 0.35, 400},
        {"Fujifilm XF 18-55mm f/2.8-4 R LM OIS", Mount::FujiX, 18, 55, 2.8, 4.0, 22, true, 4.0, 0.30, 650},
        {"Viltrox AF 33mm f/1.4 (X)", Mount::FujiX, 33, 33, 1.4, 1.4, 16, false, 0, 0.40, 280},
        {"Fujifilm XC 50-230mm f/4.5-6.7 OIS II", Mount::FujiX, 50, 230, 4.5, 6.7, 22, true, 3.5, 1.10, 350},
        // Micro 4/3
        {"Panasonic Lumix G Vario 14-42mm f/3.5-5.6 II", Mount::MFT, 14, 42, 3.5, 5.6, 22, true, 3.0, 0.20, 150},
        {"Panasonic Lumix G 25mm f/1.7", Mount::MFT, 25, 25, 1.7, 1.7, 16, false, 0, 0.25, 180},
        {"Olympus M.Zuiko 45mm f/1.8", Mount::MFT, 45, 45, 1.8, 1.8, 22, false, 0, 0.50, 250},
        {"Olympus M.Zuiko 40-150mm f/4-5.6 R", Mount::MFT, 40, 150, 4.0, 5.6, 22, false, 0, 0.90, 200},
        {"Panasonic Lumix G Vario 12-60mm f/3.5-5.6", Mount::MFT, 12, 60, 3.5, 5.6, 22, true, 3.0, 0.20, 350},
        // L-Mount
        {"Panasonic Lumix S 20-60mm f/3.5-5.6", Mount::LMount, 20, 60, 3.5, 5.6, 22, false, 0, 0.15, 450},
        {"Panasonic Lumix S 50mm f/1.8", Mount::LMount, 50, 50, 1.8, 1.8, 22, false, 0, 0.45, 400},
        {"Sigma 85mm f/1.4 DG DN Art (L)", Mount::LMount, 85, 85, 1.4, 1.4, 16, false, 0, 0.85, 1000},
    };
}

EquipmentDatabase& EquipmentDatabase::edit() {
    static EquipmentDatabase db;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        db.loadLibrary();
    }
    return db;
}

const EquipmentDatabase& EquipmentDatabase::instance() { return edit(); }

// ------------------------------------------------------------------ libreria personalizzata

std::string EquipmentDatabase::libraryDir() {
    if (const char* env = std::getenv("PHOTOHELPER_LIBRARY_DIR")) return env;
#ifdef _WIN32
    const char* base = std::getenv("APPDATA");
    return std::string(base ? base : ".") + "\\photoHelper";
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return std::string(xdg) + "/photoHelper";
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.config/photoHelper";
#endif
}

namespace {
std::string clean(std::string s) {
    for (auto& c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> parts;
    std::string cur;
    for (char c : line) {
        if (c == '\t') {
            parts.push_back(cur);
            cur.clear();
        } else if (c != '\r') {
            cur += c;
        }
    }
    parts.push_back(cur);
    return parts;
}

bool makeDirs(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/' || path[i] == '\\') {
            if (!cur.empty() && cur.back() != ':') {
#ifdef _WIN32
                _mkdir(cur.c_str());
#else
                mkdir(cur.c_str(), 0755);
#endif
            }
        }
        if (i < path.size()) cur += path[i];
    }
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

std::string cameraLine(const Camera& c) {
    std::ostringstream o;
    o.precision(10);
    o << "camera\t" << clean(c.key) << '\t' << (c.custom ? 1 : 0) << '\t' << clean(c.brand) << '\t' << clean(c.model)
      << '\t' << static_cast<int>(c.mount) << '\t' << clean(c.sensorFormat) << '\t' << c.sensorWidthMm << '\t'
      << c.sensorHeightMm << '\t' << c.megapixels << '\t' << c.baseIso << '\t' << c.maxIso << '\t' << c.usableIso << '\t'
      << (c.ibis ? 1 : 0) << '\t' << c.ibisStops << '\t' << c.maxShutter << '\t' << c.flashSync << '\t' << clean(c.video)
      << '\t' << c.priceEur << '\t' << clean(c.photoPath);
    return o.str();
}

std::string lensLine(const Lens& l) {
    std::ostringstream o;
    o.precision(10);
    o << "lens\t" << clean(l.key) << '\t' << (l.custom ? 1 : 0) << '\t' << clean(l.name) << '\t' << static_cast<int>(l.mount)
      << '\t' << l.focalMin << '\t' << l.focalMax << '\t' << l.apertureWide << '\t' << l.apertureTele << '\t'
      << l.apertureMin << '\t' << (l.stabilized ? 1 : 0) << '\t' << l.isStops << '\t' << l.minFocusM << '\t' << l.priceEur
      << '\t' << clean(l.photoPath);
    return o.str();
}
std::string lightLine(const LightFixture& l) {
    std::ostringstream o;
    o.precision(10);
    o << "light\t" << clean(l.key) << '\t' << (l.custom ? 1 : 0) << '\t' << clean(l.brand) << '\t' << clean(l.model)
      << '\t' << clean(l.kindId) << '\t' << l.powerW << '\t' << l.outputLux1m << '\t' << l.guideNumber << '\t' << l.kelvin
      << '\t' << l.kelvinMin << '\t' << l.kelvinMax << '\t' << l.cri << '\t' << l.priceEur << '\t' << clean(l.notes) << '\t'
      << clean(l.photoPath);
    return o.str();
}
}  // namespace

bool EquipmentDatabase::saveLibrary(std::string* error) const {
    const std::string dir = libraryDir();
    if (!makeDirs(dir)) {
        if (error) *error = "impossibile creare la cartella " + dir;
        return false;
    }
    const std::string path = dir + "/library.txt";
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp);
        if (!out) {
            if (error) *error = "impossibile scrivere " + path;
            return false;
        }
        out << "photoHelper-library\t1\n";
        for (const auto& c : cameras_)
            if (c.custom || c.modified) out << cameraLine(c) << '\n';
        for (const auto& l : lenses_)
            if (l.custom || l.modified) out << lensLine(l) << '\n';
        for (const auto& l : lights_)
            if (l.custom || l.modified) out << lightLine(l) << '\n';
        if (!out) {
            if (error) *error = "errore di scrittura";
            return false;
        }
    }
    std::remove(path.c_str());
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        if (error) *error = "impossibile salvare " + path;
        return false;
    }
    return true;
}

bool EquipmentDatabase::loadLibrary(std::string* error) {
    std::ifstream in(libraryDir() + "/library.txt");
    if (!in) return true;  // nessuna personalizzazione
    std::string line;
    if (!std::getline(in, line) || line.rfind("photoHelper-library", 0) != 0) {
        if (error) *error = "file della libreria non valido";
        return false;
    }
    if (!readEntries(in, false)) {
        if (error) *error = "dati non validi nella libreria";
        return false;
    }
    ++revision_;
    return true;
}

// Voci di una libreria (personalizzazioni dell'utente) o del catalogo (voci di serie aggiornate).
// Nel catalogo una voce con lo stesso nome di una di serie la sostituisce, le altre si aggiungono.
bool EquipmentDatabase::readEntries(std::istream& in, bool catalog) {
    auto apply = [catalog](auto& builtins, auto& current, auto item) {
        if (catalog) {
            item.custom = false;
            item.modified = false;
            for (auto& b : builtins)
                if (b.key == item.key) {
                    b = item;
                    return;
                }
            builtins.push_back(item);
            return;
        }
        if (item.custom) {
            current.push_back(item);
            return;
        }
        for (auto& b : current)
            if (b.key == item.key) {
                item.modified = true;
                b = item;
            }
    };
    std::string line;
    try {
        while (std::getline(in, line)) {
            const auto p = split(line);
            if (p[0] == "camera" && p.size() >= 20) {
                Camera c{p[3], p[4], static_cast<Mount>(std::clamp(std::stoi(p[5]), 0, kMountCount - 1)), p[6],
                         std::stod(p[7]), std::stod(p[8]), std::stod(p[9]), std::stoi(p[10]), std::stoi(p[11]),
                         std::stoi(p[12]), p[13] == "1", std::stod(p[14]), std::stod(p[15]), std::stod(p[16]), p[17],
                         std::stoi(p[18])};
                c.photoPath = catalog ? std::string() : p[19];
                c.key = p[1].empty() ? c.displayName() : p[1];
                c.custom = p[2] == "1";
                apply(builtinCameras_, cameras_, c);
            } else if (p[0] == "lens" && p.size() >= 15) {
                Lens l{p[3], static_cast<Mount>(std::clamp(std::stoi(p[4]), 0, kMountCount - 1)), std::stod(p[5]),
                       std::stod(p[6]), std::stod(p[7]), std::stod(p[8]), std::stod(p[9]), p[10] == "1",
                       std::stod(p[11]), std::stod(p[12]), std::stoi(p[13])};
                l.photoPath = catalog ? std::string() : p[14];
                l.key = p[1].empty() ? l.name : p[1];
                l.custom = p[2] == "1";
                apply(builtinLenses_, lenses_, l);
            } else if (p[0] == "light" && p.size() >= 16) {
                LightFixture f;
                f.brand = p[3];
                f.model = p[4];
                f.kindId = p[5];
                f.powerW = std::stod(p[6]);
                f.outputLux1m = std::stod(p[7]);
                f.guideNumber = std::stod(p[8]);
                f.kelvin = std::stoi(p[9]);
                f.kelvinMin = std::stoi(p[10]);
                f.kelvinMax = std::stoi(p[11]);
                f.cri = std::stoi(p[12]);
                f.priceEur = std::stoi(p[13]);
                f.notes = p[14];
                f.photoPath = catalog ? std::string() : p[15];
                f.key = p[1].empty() ? f.displayName() : p[1];
                f.custom = p[2] == "1";
                apply(builtinLights_, lights_, f);
            }
        }
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

std::string EquipmentDatabase::catalogPath() { return libraryDir() + "/catalogo.txt"; }

const char* EquipmentDatabase::catalogUrl() {
    return "https://raw.githubusercontent.com/" PHOTOHELPER_UPDATE_REPO "/main/catalog/catalogo.txt";
}

void EquipmentDatabase::mergeCatalog() {
    std::ifstream in(catalogPath());
    std::string line;
    if (!in || !std::getline(in, line) || line.rfind("photoHelper-catalog", 0) != 0) return;
    // Su una copia: un catalogo rovinato non deve lasciare i dati di serie a metà.
    const auto cams = builtinCameras_;
    const auto lens = builtinLenses_;
    const auto lights = builtinLights_;
    if (!readEntries(in, true)) {
        builtinCameras_ = cams;
        builtinLenses_ = lens;
        builtinLights_ = lights;
    }
}

bool EquipmentDatabase::writeCatalog(const std::string& path) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out << "photoHelper-catalog\t1\n";
    for (auto c : builtinCameras_) {
        c.photoPath.clear();
        out << cameraLine(c) << '\n';
    }
    for (auto l : builtinLenses_) {
        l.photoPath.clear();
        out << lensLine(l) << '\n';
    }
    for (auto l : builtinLights_) {
        l.photoPath.clear();
        out << lightLine(l) << '\n';
    }
    return static_cast<bool>(out);
}

bool EquipmentDatabase::inspectCatalog(const std::string& path, int& cameras, int& lenses, int& lights) {
    cameras = lenses = lights = 0;
    std::ifstream in(path);
    std::string line;
    if (!in || !std::getline(in, line) || line.rfind("photoHelper-catalog", 0) != 0) return false;
    while (std::getline(in, line)) {
        const auto p = split(line);
        if (p[0] == "camera" && p.size() >= 20) ++cameras;
        else if (p[0] == "lens" && p.size() >= 15) ++lenses;
        else if (p[0] == "light" && p.size() >= 16) ++lights;
    }
    return cameras + lenses + lights > 0;
}

std::string EquipmentDatabase::importPhoto(const std::string& source, const std::string& baseName, std::string* error) {
    const std::string dir = libraryDir() + "/photos";
    if (!makeDirs(dir)) {
        if (error) *error = "impossibile creare " + dir;
        return "";
    }
    std::string ext = source.substr(source.find_last_of('.') == std::string::npos ? source.size() : source.find_last_of('.'));
    for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    std::string name;
    for (char ch : baseName) name += std::isalnum(static_cast<unsigned char>(ch)) ? ch : '_';
    const std::string dest = dir + "/" + name + "_" + std::to_string(std::time(nullptr)) + ext;
    std::ifstream in(source, std::ios::binary);
    std::ofstream out(dest, std::ios::binary);
    if (!in || !out) {
        if (error) *error = "impossibile copiare la foto";
        return "";
    }
    out << in.rdbuf();
    return dest;
}

bool EquipmentDatabase::reload(std::string* error) {
    // Dati di serie da capo, più il catalogo aggiornato (che può essere appena stato scaricato).
    loadBuiltins();
    for (auto& c : cameras_) c.key = c.displayName();
    for (auto& l : lenses_) l.key = l.name;
    builtinCameras_ = cameras_;
    builtinLenses_ = lenses_;
    loadBuiltinLights();
    mergeCatalog();
    cameras_ = builtinCameras_;
    lenses_ = builtinLenses_;
    lights_ = builtinLights_;
    ++revision_;
    return loadLibrary(error);
}

int EquipmentDatabase::addCamera(Camera c) {
    c.custom = true;
    c.modified = false;
    c.key = c.displayName();
    cameras_.push_back(c);
    ++revision_;
    return static_cast<int>(cameras_.size()) - 1;
}

int EquipmentDatabase::addLens(Lens l) {
    l.custom = true;
    l.modified = false;
    l.key = l.name;
    lenses_.push_back(l);
    ++revision_;
    return static_cast<int>(lenses_.size()) - 1;
}

void EquipmentDatabase::updateCamera(int i, const Camera& c) {
    if (i < 0 || i >= static_cast<int>(cameras_.size())) return;
    Camera n = c;
    n.custom = cameras_[i].custom;
    n.key = n.custom ? n.displayName() : cameras_[i].key;
    n.modified = !n.custom;
    cameras_[i] = n;
    ++revision_;
}

void EquipmentDatabase::updateLens(int i, const Lens& l) {
    if (i < 0 || i >= static_cast<int>(lenses_.size())) return;
    Lens n = l;
    n.custom = lenses_[i].custom;
    n.key = n.custom ? n.name : lenses_[i].key;
    n.modified = !n.custom;
    lenses_[i] = n;
    ++revision_;
}

int EquipmentDatabase::addLight(LightFixture l) {
    l.custom = true;
    l.modified = false;
    l.key = l.displayName();
    lights_.push_back(l);
    ++revision_;
    return static_cast<int>(lights_.size()) - 1;
}

void EquipmentDatabase::updateLight(int i, const LightFixture& l) {
    if (i < 0 || i >= static_cast<int>(lights_.size())) return;
    LightFixture n = l;
    n.custom = lights_[i].custom;
    n.key = n.custom ? n.displayName() : lights_[i].key;
    n.modified = !n.custom;
    lights_[i] = n;
    ++revision_;
}

bool EquipmentDatabase::removeLight(int i) {
    if (i < 0 || i >= static_cast<int>(lights_.size()) || !lights_[i].custom) return false;
    lights_.erase(lights_.begin() + i);
    ++revision_;
    return true;
}

void EquipmentDatabase::restoreLight(int i) {
    if (i < 0 || i >= static_cast<int>(lights_.size()) || lights_[i].custom) return;
    for (const auto& b : builtinLights_)
        if (b.key == lights_[i].key) lights_[i] = b;
    ++revision_;
}

bool EquipmentDatabase::removeCamera(int i) {
    if (i < 0 || i >= static_cast<int>(cameras_.size()) || !cameras_[i].custom) return false;
    cameras_.erase(cameras_.begin() + i);
    ++revision_;
    return true;
}

bool EquipmentDatabase::removeLens(int i) {
    if (i < 0 || i >= static_cast<int>(lenses_.size()) || !lenses_[i].custom) return false;
    lenses_.erase(lenses_.begin() + i);
    ++revision_;
    return true;
}

void EquipmentDatabase::restoreCamera(int i) {
    if (i < 0 || i >= static_cast<int>(cameras_.size()) || cameras_[i].custom) return;
    for (const auto& b : builtinCameras_)
        if (b.key == cameras_[i].key) cameras_[i] = b;
    ++revision_;
}

void EquipmentDatabase::restoreLens(int i) {
    if (i < 0 || i >= static_cast<int>(lenses_.size()) || lenses_[i].custom) return;
    for (const auto& b : builtinLenses_)
        if (b.key == lenses_[i].key) lenses_[i] = b;
    ++revision_;
}

std::vector<int> EquipmentDatabase::lensesForCamera(int cameraIndex) const {
    std::vector<int> out;
    if (cameraIndex < 0 || cameraIndex >= static_cast<int>(cameras_.size())) return out;
    const Mount m = cameras_[cameraIndex].mount;
    for (int i = 0; i < static_cast<int>(lenses_.size()); ++i)
        if (lenses_[i].mount == m) out.push_back(i);
    return out;
}

int EquipmentDatabase::findCamera(const std::string& displayName) const {
    for (int i = 0; i < static_cast<int>(cameras_.size()); ++i)
        if (cameras_[i].displayName() == displayName) return i;
    return -1;
}

int EquipmentDatabase::findLens(const std::string& name) const {
    for (int i = 0; i < static_cast<int>(lenses_.size()); ++i)
        if (lenses_[i].name == name) return i;
    return -1;
}

}  // namespace ph
