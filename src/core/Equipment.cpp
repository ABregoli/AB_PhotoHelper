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
    try {
        while (std::getline(in, line)) {
            const auto p = split(line);
            if (p[0] == "camera" && p.size() >= 20) {
                Camera c{p[3], p[4], static_cast<Mount>(std::clamp(std::stoi(p[5]), 0, kMountCount - 1)), p[6],
                         std::stod(p[7]), std::stod(p[8]), std::stod(p[9]), std::stoi(p[10]), std::stoi(p[11]),
                         std::stoi(p[12]), p[13] == "1", std::stod(p[14]), std::stod(p[15]), std::stod(p[16]), p[17],
                         std::stoi(p[18])};
                c.photoPath = p[19];
                c.key = p[1];
                c.custom = p[2] == "1";
                if (c.custom) {
                    cameras_.push_back(c);
                } else {
                    for (auto& b : cameras_)
                        if (b.key == c.key) {
                            c.modified = true;
                            b = c;
                        }
                }
            } else if (p[0] == "lens" && p.size() >= 15) {
                Lens l{p[3], static_cast<Mount>(std::clamp(std::stoi(p[4]), 0, kMountCount - 1)), std::stod(p[5]),
                       std::stod(p[6]), std::stod(p[7]), std::stod(p[8]), std::stod(p[9]), p[10] == "1",
                       std::stod(p[11]), std::stod(p[12]), std::stoi(p[13])};
                l.photoPath = p[14];
                l.key = p[1];
                l.custom = p[2] == "1";
                if (l.custom) {
                    lenses_.push_back(l);
                } else {
                    for (auto& b : lenses_)
                        if (b.key == l.key) {
                            l.modified = true;
                            b = l;
                        }
                }
            }
        }
    } catch (const std::exception&) {
        if (error) *error = "dati non validi nella libreria";
        return false;
    }
    ++revision_;
    return true;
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
    cameras_ = builtinCameras_;
    lenses_ = builtinLenses_;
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
