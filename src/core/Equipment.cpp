#include "Equipment.h"

#include <cmath>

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

const EquipmentDatabase& EquipmentDatabase::instance() {
    static const EquipmentDatabase db;
    return db;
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
