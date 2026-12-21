#include "core/PhotoAnalysis.h"

#include "core/Equipment.h"
#include "core/ShotRender.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>

namespace ph {

namespace {

constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------- TIFF / EXIF

struct TiffReader {
    const std::vector<uint8_t>& d;
    size_t base;  // inizio dell'intestazione TIFF
    bool le = true;

    uint16_t u16(size_t off) const {
        if (base + off + 2 > d.size()) return 0;
        const uint8_t* p = &d[base + off];
        return le ? static_cast<uint16_t>(p[0] | p[1] << 8) : static_cast<uint16_t>(p[0] << 8 | p[1]);
    }
    uint32_t u32(size_t off) const {
        if (base + off + 4 > d.size()) return 0;
        const uint8_t* p = &d[base + off];
        return le ? (uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24)
                  : (uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]));
    }
};

size_t typeSize(uint16_t type) {
    switch (type) {
        case 1: case 2: case 6: case 7: return 1;
        case 3: case 8: return 2;
        case 4: case 9: case 11: return 4;
        case 5: case 10: case 12: return 8;
        default: return 0;
    }
}

void readIfd(const TiffReader& t, uint32_t ifd, ExifInfo& ex, int depth) {
    if (depth > 4 || ifd == 0 || t.base + ifd + 2 > t.d.size()) return;
    const uint16_t n = t.u16(ifd);
    if (n > 1000) return;
    for (uint16_t i = 0; i < n; ++i) {
        const size_t e = ifd + 2 + static_cast<size_t>(i) * 12;
        const uint16_t tag = t.u16(e), type = t.u16(e + 2);
        const uint32_t count = t.u32(e + 4);
        const size_t size = typeSize(type) * count;
        if (size == 0) continue;
        const size_t valOff = size <= 4 ? e + 8 : t.u32(e + 8);
        auto num = [&](uint32_t idx) -> double {
            switch (type) {
                case 3: return t.u16(valOff + idx * 2);
                case 4: return t.u32(valOff + idx * 4);
                case 5: {
                    const uint32_t a = t.u32(valOff + idx * 8), b = t.u32(valOff + idx * 8 + 4);
                    return b ? static_cast<double>(a) / b : 0;
                }
                case 10: {
                    const int32_t a = static_cast<int32_t>(t.u32(valOff + idx * 8));
                    const int32_t b = static_cast<int32_t>(t.u32(valOff + idx * 8 + 4));
                    return b ? static_cast<double>(a) / b : 0;
                }
                case 11: {  // FLOAT
                    const uint32_t bits = t.u32(valOff + idx * 4);
                    float f;
                    std::memcpy(&f, &bits, 4);
                    return f;
                }
                case 12: {  // DOUBLE
                    const uint64_t bits = static_cast<uint64_t>(t.le ? t.u32(valOff + idx * 8 + 4) : t.u32(valOff + idx * 8)) << 32 |
                                          (t.le ? t.u32(valOff + idx * 8) : t.u32(valOff + idx * 8 + 4));
                    double v;
                    std::memcpy(&v, &bits, 8);
                    return v;
                }
                default: return 0;
            }
        };
        auto str = [&]() {
            std::string s;
            for (uint32_t k = 0; k < count && t.base + valOff + k < t.d.size(); ++k) {
                const char c = static_cast<char>(t.d[t.base + valOff + k]);
                if (!c) break;
                s += c;
            }
            while (!s.empty() && s.back() == ' ') s.pop_back();
            return s;
        };
        switch (tag) {
            case 0x010F: if (type == 2) ex.make = str(); break;
            case 0x0110: if (type == 2) ex.model = str(); break;
            case 0x0112: ex.orientation = static_cast<int>(num(0)); break;
            case 0x829A: ex.shutterS = num(0); ex.present = true; break;
            case 0x829D: ex.aperture = num(0); ex.present = true; break;
            case 0x8827: if (!ex.iso) ex.iso = static_cast<int>(num(0)); ex.present = true; break;
            case 0x8833: if (!ex.iso) ex.iso = static_cast<int>(num(0)); break;  // RecommendedExposureIndex
            case 0x920A: ex.focalMm = num(0); break;
            case 0x9204: ex.exposureBiasEv = num(0); break;
            case 0x8769: readIfd(t, t.u32(e + 8), ex, depth + 1); break;  // Exif IFD
            default: break;
        }
    }
}

bool parseTiff(const std::vector<uint8_t>& d, size_t base, ExifInfo& ex) {
    if (base + 8 > d.size()) return false;
    TiffReader t{d, base, true};
    if (d[base] == 'I' && d[base + 1] == 'I') t.le = true;
    else if (d[base] == 'M' && d[base + 1] == 'M') t.le = false;
    else return false;
    // Il numero magico è 42 per TIFF, ma ORF ("RO"/"SR") e RW2 (0x55) usano varianti.
    readIfd(t, t.u32(4), ex, 0);
    return ex.present || !ex.make.empty();
}

// Fine di un JPEG che inizia a 'start' (dopo l'ultimo FFD9), 0 se non è valido.
size_t jpegEnd(const std::vector<uint8_t>& d, size_t start) {
    size_t p = start + 2;
    bool sawFrame = false;
    while (p + 4 <= d.size()) {
        if (d[p] != 0xFF) return 0;
        uint8_t m = d[p + 1];
        while (m == 0xFF && p + 2 < d.size()) m = d[++p + 1];
        if (m == 0xD9) return sawFrame ? p + 2 : 0;
        if ((m >= 0xD0 && m <= 0xD7) || m == 0x01) {
            p += 2;
            continue;
        }
        const size_t len = static_cast<size_t>(d[p + 2]) << 8 | d[p + 3];
        if (len < 2) return 0;
        if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) sawFrame = true;
        if (m == 0xDA) {
            // Dati compressi: fino al primo marcatore che non sia riempimento o restart.
            size_t q = p + 2 + len;
            while (q + 1 < d.size()) {
                if (d[q] == 0xFF && d[q + 1] != 0 && !(d[q + 1] >= 0xD0 && d[q + 1] <= 0xD7) && d[q + 1] != 0xFF) break;
                ++q;
            }
            p = q;
            continue;
        }
        p += 2 + len;
    }
    return 0;
}

double srgbToLinear(double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); }

int isoRound(double iso) {
    static const int kIso[] = {50,   64,   80,   100,  125,  160,  200,   250,   320,   400,   500,   640,
                               800,  1000, 1250, 1600, 2000, 2500, 3200,  4000,  5000,  6400,  8000,  10000,
                               12800, 16000, 20000, 25600, 32000, 40000, 51200};
    int best = kIso[0];
    for (int v : kIso)
        if (std::fabs(std::log2(v / iso)) < std::fabs(std::log2(best / iso))) best = v;
    return best;
}

double shutterRound(double s) {
    // Valori a 1/3 di stop come sulle fotocamere.
    static const double kDen[] = {8000, 6400, 5000, 4000, 3200, 2500, 2000, 1600, 1250, 1000, 800, 640, 500, 400,
                                  320,  250,  200,  160,  125,  100,  80,   60,   50,   40,   30,  25,  20,  15,
                                  13,   10,   8,    6,    5,    4,    3,    2.5,  2,    1.6,  1.3, 1};
    double best = 1.0 / kDen[0];
    for (double den : kDen)
        if (std::fabs(std::log2((1 / den) / s)) < std::fabs(std::log2(best / s))) best = 1 / den;
    if (s > 1.2) best = std::round(s * 10) / 10;
    return best;
}

double apertureRound(double n) {
    static const double kN[] = {1.0, 1.2, 1.4, 1.6, 1.8, 2.0, 2.2, 2.5, 2.8, 3.2, 3.5, 4.0, 4.5, 5.0, 5.6, 6.3,
                                7.1, 8.0, 9.0, 10, 11, 13, 14, 16, 18, 20, 22};
    double best = kN[0];
    for (double v : kN)
        if (std::fabs(std::log2(v / n)) < std::fabs(std::log2(best / n))) best = v;
    return best;
}

std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}

std::string evText(double ev) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%+.1f EV", ev);
    return buf;
}

}  // namespace

// ---------------------------------------------------------------- lettura file

ExifInfo parseExif(const std::vector<uint8_t>& d) {
    ExifInfo ex;
    if (d.size() < 12) return ex;
    if (d[0] == 0xFF && d[1] == 0xD8) {
        size_t p = 2;
        while (p + 4 <= d.size() && d[p] == 0xFF) {
            const uint8_t m = d[p + 1];
            const size_t len = static_cast<size_t>(d[p + 2]) << 8 | d[p + 3];
            if (m == 0xDA || m == 0xD9 || len < 2) break;
            if (m == 0xE1 && len >= 8 && p + 10 < d.size() && std::equal(d.begin() + p + 4, d.begin() + p + 8, "Exif")) {
                if (parseTiff(d, p + 10, ex)) return ex;
            }
            p += 2 + len;
        }
        return ex;
    }
    if (parseTiff(d, 0, ex)) return ex;
    // RAW non TIFF (per esempio RAF, CR3): gli EXIF sono nell'anteprima JPEG.
    const auto jpg = extractEmbeddedJpeg(d);
    if (!jpg.empty() && !(jpg.size() == d.size())) return parseExif(jpg);
    return ex;
}

std::vector<uint8_t> extractEmbeddedJpeg(const std::vector<uint8_t>& d) {
    size_t bestStart = 0, bestLen = 0;
    int tried = 0;
    for (size_t i = 0; i + 3 < d.size() && tried < 400; ++i) {
        if (d[i] != 0xFF || d[i + 1] != 0xD8 || d[i + 2] != 0xFF) continue;
        ++tried;
        const size_t end = jpegEnd(d, i);
        if (end > i && end - i > bestLen) {
            bestStart = i;
            bestLen = end - i;
            i = end - 1;  // le miniature annidate stanno dentro: si salta oltre
        }
    }
    if (bestLen < 1024) return {};
    return std::vector<uint8_t>(d.begin() + static_cast<long>(bestStart), d.begin() + static_cast<long>(bestStart + bestLen));
}

bool isRawExtension(const std::string& path) {
    const auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = path.substr(dot + 1);
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    static const char* kRaw[] = {"cr2", "cr3", "nef", "nrw", "arw", "srf", "sr2", "dng", "orf",
                                 "rw2", "raf", "pef", "srw", "x3f", "3fr", "iiq", "rwl"};
    for (const char* r : kRaw)
        if (ext == r) return true;
    return false;
}

// ---------------------------------------------------------------- statistiche

PhotoStats computeStats(const uint8_t* rgb, int W, int H) {
    PhotoStats s;
    if (!rgb || W < 3 || H < 3) return s;
    double lut[256];
    for (int i = 0; i < 256; ++i) lut[i] = srgbToLinear(i / 255.0);
    const size_t n = static_cast<size_t>(W) * H;
    std::vector<uint8_t> lum(n);
    double wsum = 0, lsum = 0, nr = 0, ng = 0, nb = 0;
    size_t clipH = 0, clipL = 0, neutral = 0;
    const double cx = W / 2.0, cy = H / 2.0, rad2 = 0.25 * (cx * cx + cy * cy);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const size_t i = static_cast<size_t>(y) * W + x;
            const uint8_t r = rgb[i * 3], g = rgb[i * 3 + 1], b = rgb[i * 3 + 2];
            ++s.histR[r];
            ++s.histG[g];
            ++s.histB[b];
            const double lr = lut[r], lg = lut[g], lb = lut[b];
            const double ll = 0.2126 * lr + 0.7152 * lg + 0.0722 * lb;
            const int l8 = std::clamp(static_cast<int>(std::lround(0.2126 * r + 0.7152 * g + 0.0722 * b)), 0, 255);
            lum[i] = static_cast<uint8_t>(l8);
            ++s.histLum[l8];
            // Media pesata al centro, come la misurazione della fotocamera.
            const double dx = x - cx, dy = y - cy;
            const double w = 1 + 2 * std::exp(-(dx * dx + dy * dy) / rad2);
            wsum += w;
            lsum += w * ll;
            if (r >= 254 || g >= 254 || b >= 254) ++clipH;
            if (l8 <= 4) ++clipL;
            if (l8 > 30 && std::max({r, g, b}) < 235) {
                nr += lr;
                ng += lg;
                nb += lb;
                ++neutral;
            }
        }
    s.meanLinear = lsum / wsum;
    s.clipHighPct = 100.0 * clipH / n;
    s.clipLowPct = 100.0 * clipL / n;
    auto percentile = [&](double q) {
        const double target = q * n;
        double acc = 0;
        for (int i = 0; i < 256; ++i) {
            acc += s.histLum[i];
            if (acc >= target) return static_cast<double>(i);
        }
        return 255.0;
    };
    s.p5 = percentile(0.05);
    s.p95 = percentile(0.95);
    s.p98 = percentile(0.98);
    s.medianLum = percentile(0.5);
    // Dominante: prima la media dei mezzitoni ("mondo grigio"), poi solo i pixel che, tolta quella
    // dominante, risultano quasi neutri (così i colori saturi della scena non falsano la misura).
    if (neutral > n / 200 && nb > 0 && nr > 0 && ng > 0) {
        double sr = 0, sg = 0, sb = 0;
        size_t cnt = 0;
        // Se nella foto c'è abbastanza grigio/bianco "vero" si usa quello (fondali, muri chiari).
        for (size_t i = 0; i < n; ++i) {
            const uint8_t r = rgb[i * 3], g = rgb[i * 3 + 1], b = rgb[i * 3 + 2];
            const int mx = std::max({r, g, b}), mn = std::min({r, g, b});
            if (lum[i] > 30 && mx < 235 && mx - mn < 0.12 * mx) {
                sr += lut[r];
                sg += lut[g];
                sb += lut[b];
                ++cnt;
            }
        }
        const bool strictNeutral = cnt > n / 20;
        const double gr = ng / nr, gb = ng / nb;
        if (!strictNeutral) sr = sg = sb = 0, cnt = 0;
        for (size_t i = 0; i < n && !strictNeutral; ++i) {
            const uint8_t r = rgb[i * 3], g = rgb[i * 3 + 1], b = rgb[i * 3 + 2];
            if (lum[i] <= 30 || std::max({r, g, b}) >= 235) continue;
            const double lr = lut[r] * gr, lg = lut[g], lb = lut[b] * gb;
            const double mx = std::max({lr, lg, lb}), mn = std::min({lr, lg, lb});
            if (mx - mn < 0.25 * mx) {
                sr += lut[r];
                sg += lut[g];
                sb += lut[b];
                ++cnt;
            }
        }
        if (cnt > n / 100 && sb > 0 && sr > 0) nr = sr, ng = sg, nb = sb;
        s.redBlueRatio = nr / nb;
        s.greenTint = ng / ((nr + nb) / 2) - 1;
    }

    // Nitidezza (varianza del laplaciano) e rumore (Immerkær, solo sulle zone uniformi).
    const int step = std::max(1, std::max(W, H) / 1200);
    double lapSum = 0, lapSq = 0, noiseSum = 0;
    size_t lapN = 0, noiseN = 0;
    for (int y = 1; y < H - 1; y += step)
        for (int x = 1; x < W - 1; x += step) {
            auto L = [&](int xx, int yy) { return static_cast<double>(lum[static_cast<size_t>(yy) * W + xx]); };
            const double c = L(x, y);
            const double lap = L(x - 1, y) + L(x + 1, y) + L(x, y - 1) + L(x, y + 1) - 4 * c;
            lapSum += lap;
            lapSq += lap * lap;
            ++lapN;
            const double gx = (L(x + 1, y - 1) + 2 * L(x + 1, y) + L(x + 1, y + 1)) - (L(x - 1, y - 1) + 2 * L(x - 1, y) + L(x - 1, y + 1));
            const double gy = (L(x - 1, y + 1) + 2 * L(x, y + 1) + L(x + 1, y + 1)) - (L(x - 1, y - 1) + 2 * L(x, y - 1) + L(x + 1, y - 1));
            if (std::hypot(gx, gy) < 24 && c > 8 && c < 247) {
                const double m = L(x - 1, y - 1) - 2 * L(x, y - 1) + L(x + 1, y - 1) - 2 * L(x - 1, y) + 4 * c - 2 * L(x + 1, y) +
                                 L(x - 1, y + 1) - 2 * L(x, y + 1) + L(x + 1, y + 1);
                noiseSum += std::fabs(m);
                ++noiseN;
            }
        }
    if (lapN) {
        const double mean = lapSum / lapN;
        s.sharpness = lapSq / lapN - mean * mean;
    }
    if (noiseN > 50) s.noiseSigma = std::sqrt(kPi / 2) * noiseSum / (6.0 * noiseN);
    return s;
}

// ---------------------------------------------------------------- analisi

PhotoAnalysis analyzePhoto(const uint8_t* rgb, int W, int H, const ExifInfo& exif, const Scene& scene,
                           const Recommendation& rec) {
    PhotoAnalysis a;
    a.exif = exif;
    a.stats = computeStats(rgb, W, H);
    const PhotoStats& s = a.stats;
    if (W < 3 || H < 3) {
        a.findings.push_back("Immagine non valida.");
        return a;
    }

    // Esposizione.
    // Due stime: la media pesata al centro (come l'esposimetro) e le alte luci (il 98° percentile
    // dovrebbe arrivare vicino al bianco). Se concordano si prende la più prudente, se sono in
    // disaccordo la foto è "a basso o alto contrasto" ma esposta bene.
    const double evMean = std::clamp(std::log2(0.18 / std::max(1e-4, s.meanLinear)), -4.0, 4.0);
    const double p98lin = std::max(1e-4, srgbToLinear(std::max(1.0, s.p98) / 255.0));
    const double evHigh = std::clamp(std::log2(srgbToLinear(0.88) / p98lin), -4.0, 4.0);
    double ev = 0;
    if (evMean > 0 && evHigh > 0) ev = std::min(evMean, evHigh);
    else if (evMean < 0 && evHigh < 0) ev = std::max(evMean, evHigh);
    if (s.clipHighPct > 1) ev = std::min(ev, -0.3 - std::log2(1 + s.clipHighPct / 10));
    if (s.clipLowPct > 15 && s.clipHighPct < 0.5) ev = std::max(ev, 0.5);
    if (std::fabs(ev) < 0.3) ev = 0;
    a.exposureCorrectionEv = std::round(ev * 3) / 3;
    if (a.exposureCorrectionEv > 0)
        a.findings.push_back("Foto sottoesposta: serve circa " + evText(a.exposureCorrectionEv) + " di luce.");
    else if (a.exposureCorrectionEv < 0)
        a.findings.push_back("Foto sovraesposta: serve circa " + evText(a.exposureCorrectionEv) + ".");
    else
        a.findings.push_back("Esposizione corretta (luminanza media " + fmt("%.0f", s.medianLum) + "/255).");
    if (s.clipHighPct > 0.5) a.findings.push_back("Alte luci bruciate sul " + fmt("%.1f", s.clipHighPct) + "% dell'immagine.");
    if (s.clipLowPct > 5) a.findings.push_back("Ombre chiuse (nere) sul " + fmt("%.1f", s.clipLowPct) + "% dell'immagine.");

    // Contrasto.
    const double range = s.p95 - s.p5;
    const bool flat = range < 70;
    const bool harsh = range > 215 && s.clipLowPct > 8;
    if (flat) a.findings.push_back("Contrasto basso: immagine piatta (" + fmt("%.0f", range) + " livelli tra 5% e 95%).");
    if (harsh) a.findings.push_back("Contrasto molto alto: le ombre sono troppo profonde.");

    // Colore. Si cerca la temperatura che spiega la dominante sui pixel neutri.
    const int wbUsed = rec.valid ? rec.whiteBalanceK : 5500;
    if (std::fabs(std::log(s.redBlueRatio)) > 0.15) {
        double cw[3];
        kelvinToRgb(wbUsed, cw);
        const double target = s.redBlueRatio * (cw[0] / cw[2]);
        int bestK = wbUsed;
        double bestErr = 1e9;
        for (int k = 2000; k <= 12000; k += 100) {
            double c[3];
            kelvinToRgb(k, c);
            const double err = std::fabs(std::log(c[0] / c[2]) - std::log(target));
            if (err < bestErr) bestErr = err, bestK = k;
        }
        a.suggestedWhiteBalanceK = bestK;
        a.findings.push_back(std::string(s.redBlueRatio > 1 ? "Dominante calda (arancione)" : "Dominante fredda (blu)") +
                             ": la luce sembra intorno a " + std::to_string(bestK) + " K.");
        a.settingSuggestions.push_back("Bilanciamento del bianco: imposta " + std::to_string(bestK) +
                                       " K (o correggi il RAW in sviluppo).");
    }
    if (s.greenTint > 0.07) {
        a.findings.push_back("Dominante verde: tipica di fluorescenti o LED economici.");
        a.assetSuggestions.push_back("Usa luci con CRI alto (95+) o una gelatina magenta (minus green) sulle luci.");
    } else if (s.greenTint < -0.07) {
        a.findings.push_back("Dominante magenta.");
        a.settingSuggestions.push_back("Correggi la tinta del bilanciamento verso il verde.");
    }

    // Fotocamera e obiettivo della scena (per tempi di sicurezza e limiti).
    const SceneElement* sp = scene.shootPoint();
    const auto& db = EquipmentDatabase::instance();
    const Camera* cam = sp ? &db.cameras()[sp->cameraIndex] : nullptr;
    const Lens* lens = sp ? &db.lenses()[sp->lensIndex] : nullptr;
    const double crop = cam ? cam->cropFactor() : 1.5;
    const double focal = exif.focalMm > 0 ? exif.focalMm : (sp ? sp->focalMm : 50);
    const bool tripod = sp && sp->tripod;
    const SceneElement* subject = nullptr;
    double best = 1e30;
    for (const auto& e : scene.elements())
        if (e.info().category == ElementCategory::Subject && sp) {
            const double d = std::hypot(e.x - sp->x, e.y - sp->y);
            if (d < best) best = d, subject = &e;
        }
    double stab = 0;
    if (cam && cam->ibis) stab = cam->ibisStops;
    if (lens && lens->stabilized) stab = std::max(stab, lens->isStops);
    const double handheld = 1.0 / (focal * crop) * std::pow(2.0, std::min(stab, 3.0));

    // Nitidezza e rumore.
    const bool exifOk = exif.aperture > 0 && exif.shutterS > 0 && exif.iso > 0;
    if (s.sharpness < 35) {
        if (exifOk && !tripod && exif.shutterS > handheld) {
            a.findings.push_back("Foto poco nitida, probabilmente mossa: " + SettingsEngine::formatShutter(exif.shutterS) +
                                 " è lento a mano libera a " + fmt("%.0f", focal) + " mm.");
            a.assetSuggestions.push_back("Usa il treppiede o un obiettivo stabilizzato, oppure aggiungi luce per un tempo più rapido.");
        } else {
            a.findings.push_back("Foto poco nitida: controlla la messa a fuoco (AF sull'occhio) e la profondità di campo.");
        }
    }
    const bool noisy = s.noiseSigma > 3.2;
    if (noisy) {
        a.findings.push_back("Rumore evidente (σ ≈ " + fmt("%.1f", s.noiseSigma) + " livelli)" +
                             (exif.iso ? " a ISO " + std::to_string(exif.iso) : std::string()) + ".");
    }

    // Confronto con il consiglio del motore.
    if (exifOk) {
        // "NIKON CORPORATION" + "NIKON Z 50" -> "NIKON Z 50".
        std::string cam_ = exif.model;
        const std::string brand = exif.make.substr(0, exif.make.find(' '));
        if (!brand.empty() && cam_.rfind(brand, 0) != 0) cam_ = brand + " " + cam_;
        if (!cam_.empty()) cam_ += ": ";
        a.findings.insert(a.findings.begin(), "Scatto: " + cam_ + "f/" + fmt("%.1f", exif.aperture) + ", " +
                                                  SettingsEngine::formatShutter(exif.shutterS) + ", ISO " + std::to_string(exif.iso) +
                                                  (exif.focalMm > 0 ? ", " + fmt("%.0f", exif.focalMm) + " mm" : std::string()) + ".");
        if (rec.valid) {
            const double evShot = std::log2(exif.aperture * exif.aperture / exif.shutterS) - std::log2(exif.iso / 100.0);
            const double evRec = std::log2(rec.aperture * rec.aperture / rec.shutterS) - std::log2(rec.iso / 100.0);
            const double diff = evRec - evShot;  // > 0: la foto ha ricevuto più luce del consigliato
            if (std::fabs(diff) >= 0.3)
                a.findings.push_back("Rispetto al consiglio del motore (f/" + fmt("%.1f", rec.aperture) + ", " +
                                     SettingsEngine::formatShutter(rec.shutterS) + ", ISO " + std::to_string(rec.iso) +
                                     ") la foto ha " + fmt("%.1f", std::fabs(diff)) + " stop di luce " +
                                     (diff > 0 ? "in più." : "in meno."));
            else
                a.findings.push_back("Le impostazioni corrispondono al consiglio del motore.");
        }

        // Nuove impostazioni: prima il tempo (entro il limite di sicurezza), poi ISO, poi diaframma.
        double t = exif.shutterS, n = exif.aperture, iso = exif.iso, rem = a.exposureCorrectionEv;
        const int isoMax = cam ? cam->usableIso : 6400, isoMin = cam ? cam->baseIso : 100;
        const double maxAp = lens ? lens->maxApertureAt(focal) : 1.8;
        if (rem > 0) {
            // Tempo più lungo possibile: limite a mano libera e limite del soggetto (le persone si muovono).
            double subjectLimit = 30.0;
            if (subject && subject->kind != ElementKind::Product) {
                switch (subject->motion) {
                    case Motion::Still: subjectLimit = 1.0 / 60; break;
                    case Motion::Slow: subjectLimit = 1.0 / 250; break;
                    case Motion::Fast: subjectLimit = 1.0 / 500; break;
                    default: subjectLimit = 1.0 / 1000; break;
                }
            }
            const double limit = std::max(t, std::min(tripod ? 30.0 : handheld, subjectLimit));
            const double tNew = std::min(limit, t * std::pow(2.0, rem));
            rem -= std::log2(tNew / t);
            t = tNew;
            const double isoNew = std::min<double>(std::max<double>(iso, isoMax), iso * std::pow(2.0, rem));
            rem -= std::log2(isoNew / iso);
            iso = isoNew;
            const double nNew = std::min(n, std::max(maxAp, n / std::pow(2.0, rem / 2)));
            rem -= 2 * std::log2(n / nNew);
            n = nNew;
            if (rem > 0.3)
                a.settingSuggestions.push_back("Anche con queste impostazioni mancano " + fmt("%.1f", rem) +
                                               " stop: serve più luce sulla scena.");
        } else if (rem < 0) {
            const double isoNew = std::max<double>(isoMin, iso * std::pow(2.0, rem));
            rem -= std::log2(isoNew / iso);
            iso = isoNew;
            const double minT = cam ? cam->maxShutter : 1.0 / 4000;
            const double tNew = std::max(minT, t * std::pow(2.0, rem));
            rem -= std::log2(tNew / t);
            t = tNew;
            const double nNew = std::min(lens ? lens->apertureMin : 16.0, n * std::pow(2.0, -rem / 2));
            rem += 2 * std::log2(nNew / n);
            n = nNew;
        }
        if (a.exposureCorrectionEv != 0 || (noisy && exif.iso > isoMax)) {
            a.hasNewSettings = true;
            a.newAperture = apertureRound(n);
            a.newShutterS = shutterRound(t);
            a.newIso = isoRound(iso);
            a.settingSuggestions.insert(a.settingSuggestions.begin(),
                                        "Prossimo scatto: f/" + fmt("%.1f", a.newAperture) + ", " +
                                            SettingsEngine::formatShutter(a.newShutterS) + ", ISO " + std::to_string(a.newIso) + ".");
        }
        if (noisy && exif.iso > isoMax)
            a.settingSuggestions.push_back("ISO " + std::to_string(exif.iso) + " oltre la soglia pulita della fotocamera (" +
                                           std::to_string(isoMax) + "): aggiungi luce invece di alzare gli ISO.");
        if (s.clipHighPct > 1)
            a.settingSuggestions.push_back("Scatta in RAW: conserva circa 1 stop in più nelle alte luci.");
    } else {
        a.findings.insert(a.findings.begin(), "Dati EXIF non trovati: valuto solo l'immagine.");
        if (a.exposureCorrectionEv != 0)
            a.settingSuggestions.push_back("Compensa l'esposizione di " + evText(a.exposureCorrectionEv) + ".");
    }

    // Attrezzatura: la luce principale è quella che dà più luce al soggetto.
    const SceneElement* key = nullptr;
    double keyLux = 0;
    bool hasReflector = false;
    for (const auto& e : scene.elements()) {
        if (e.kind == ElementKind::Reflector) hasReflector = true;
        const auto& info = e.info();
        if (!info.emitsLight || !subject || e.kind == ElementKind::Window) continue;
        const double d = std::max(0.3, std::hypot(subject->x - e.x, subject->y - e.y));
        const double ang = e.angleDeg * kPi / 180;
        const double f = ((subject->x - e.x) * std::cos(ang) + (subject->y - e.y) * std::sin(ang)) / d;
        const double p = std::clamp(e.powerPct, 1.0, 100.0) / 100.0;
        const double lux = (info.isFlash ? e.guideNumber * e.guideNumber * 2.5 * 125 : e.outputLux1m) * p *
                           (f > 0 ? 0.25 + 0.75 * f : 0.03) / (d * d);
        if (lux > keyLux) keyLux = lux, key = &e;
    }
    const double evLight = a.exposureCorrectionEv;
    if (key && std::fabs(evLight) >= 0.5) {
        SceneChange ch;
        ch.elementId = key->id;
        const double want = key->powerPct * std::pow(2.0, evLight);
        const std::string name = key->name.empty() ? std::string(key->info().label) : key->name;
        if (want <= 100 && want >= 5) {
            ch.newPowerPct = std::round(want);
            ch.description = name + ": potenza dal " + fmt("%.0f", key->powerPct) + "% al " + fmt("%.0f", ch.newPowerPct) + "%.";
        } else {
            // Oltre i limiti della potenza: si sposta la luce lungo la linea verso il soggetto.
            const double powerNew = std::clamp(want, 5.0, 100.0);
            const double rest = want / powerNew;  // fattore di luce ancora da ottenere
            const double d = std::hypot(subject->x - key->x, subject->y - key->y);
            const double dNew = std::clamp(d / std::sqrt(rest), 0.6, 8.0);
            ch.newPowerPct = powerNew;
            ch.move = true;
            ch.newX = subject->x + (key->x - subject->x) * dNew / d;
            ch.newY = subject->y + (key->y - subject->y) * dNew / d;
            ch.description = name + ": potenza al " + fmt("%.0f", powerNew) + "% e distanza dal soggetto da " + fmt("%.1f", d) +
                             " m a " + fmt("%.1f", dNew) + " m.";
            if (evLight > 0 && d / std::sqrt(rest) < 0.6)
                a.assetSuggestions.push_back("La luce principale non basta: aggiungi una seconda luce o usa un flash.");
        }
        a.assetSuggestions.insert(a.assetSuggestions.begin(), ch.description);
        a.changes.push_back(ch);
    } else if (!key && evLight >= 0.5) {
        a.assetSuggestions.push_back("Nessuna luce artificiale nella scena: aggiungi un pannello LED, un softbox o un flash.");
    }
    if (harsh && !hasReflector)
        a.assetSuggestions.push_back("Aggiungi un riflettore o una luce di schiarita sul lato in ombra del soggetto.");
    else if (harsh)
        a.assetSuggestions.push_back("Avvicina il riflettore al soggetto per aprire le ombre.");
    if (flat)
        a.assetSuggestions.push_back("Per dare profondità: luce principale più laterale, una luce di taglio o una bandiera nera sul lato opposto.");
    if (s.clipHighPct > 3 && key && key->info().category == ElementCategory::Light)
        a.assetSuggestions.push_back("Ammorbidisci la luce principale con un diffusore per ridurre i riflessi bruciati.");
    if (a.assetSuggestions.empty()) a.assetSuggestions.push_back("L'attrezzatura e la posizione delle luci vanno bene.");
    if (a.settingSuggestions.empty()) a.settingSuggestions.push_back("Le impostazioni vanno bene.");
    return a;
}

int applyChanges(Scene& scene, const std::vector<SceneChange>& changes) {
    int applied = 0;
    for (const auto& c : changes) {
        SceneElement* e = scene.find(c.elementId);
        if (!e) continue;
        if (c.newPowerPct >= 0) e->powerPct = c.newPowerPct;
        if (c.move) {
            // Si sposta lungo la linea verso il soggetto: l'orientamento resta lo stesso.
            e->x = c.newX;
            e->y = c.newY;
        }
        ++applied;
    }
    return applied;
}

}  // namespace ph
