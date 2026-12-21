// Prima di qualsiasi include: windows.h non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ImageCache.h"

#include "Icons.h"

#include <FL/Fl.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>
#include <FL/x.H>

#include <algorithm>
#include <map>
#include <memory>
#include <vector>

namespace ph::images {

namespace {
constexpr int kSS = 4;  // fattore di sovracampionamento
int gDrawing = 0;       // > 0 mentre si disegna a 4x

struct Cache {
    std::map<std::string, std::unique_ptr<Fl_RGB_Image>> items;
    int revision = -1;
};
Cache& cache() {
    static Cache c;
    const int rev = EquipmentDatabase::instance().revision();
    if (c.revision != rev) {
        c.items.clear();
        c.revision = rev;
    }
    return c;
}

std::string colorKey(Fl_Color c) {
    unsigned char r, g, b;
    Fl::get_color(c, r, g, b);
    return std::to_string(r) + "," + std::to_string(g) + "," + std::to_string(b);
}

// Riduzione per media d'area di un buffer RGB (sw x sh) in uno dw x dh.
std::vector<unsigned char> downsample(const unsigned char* src, int sw, int sh, int depth, int ld, int dw, int dh,
                                      const unsigned char bg[3]) {
    std::vector<unsigned char> out(static_cast<size_t>(dw) * dh * 3);
    const double fx = double(sw) / dw, fy = double(sh) / dh;
    const int stride = ld ? ld : sw * depth;
    for (int y = 0; y < dh; ++y) {
        const int y0 = static_cast<int>(y * fy), y1 = std::max(y0 + 1, std::min(sh, static_cast<int>((y + 1) * fy)));
        for (int x = 0; x < dw; ++x) {
            const int x0 = static_cast<int>(x * fx), x1 = std::max(x0 + 1, std::min(sw, static_cast<int>((x + 1) * fx)));
            double acc[3] = {0, 0, 0};
            int n = 0;
            for (int yy = y0; yy < y1; ++yy) {
                const unsigned char* row = src + static_cast<size_t>(yy) * stride;
                for (int xx = x0; xx < x1; ++xx) {
                    const unsigned char* p = row + static_cast<size_t>(xx) * depth;
                    double r, g, b, a = 1.0;
                    if (depth >= 3) {
                        r = p[0], g = p[1], b = p[2];
                        if (depth == 4) a = p[3] / 255.0;
                    } else {
                        r = g = b = p[0];
                        if (depth == 2) a = p[1] / 255.0;
                    }
                    acc[0] += r * a + bg[0] * (1 - a);
                    acc[1] += g * a + bg[1] * (1 - a);
                    acc[2] += b * a + bg[2] * (1 - a);
                    ++n;
                }
            }
            unsigned char* o = &out[(static_cast<size_t>(y) * dw + x) * 3];
            for (int c = 0; c < 3; ++c) o[c] = static_cast<unsigned char>(acc[c] / n + 0.5);
        }
    }
    return out;
}

Fl_RGB_Image* store(const std::string& key, std::vector<unsigned char> data, int w, int h) {
    // Fl_RGB_Image non copia i dati: li teniamo in un buffer di proprietà dell'immagine.
    auto* buf = new unsigned char[data.size()];
    std::copy(data.begin(), data.end(), buf);
    auto* img = new Fl_RGB_Image(buf, w, h, 3);
    img->alloc_array = 1;
    cache().items[key].reset(img);
    return img;
}
}  // namespace

void init() { fl_register_images(); }
int superSample() { return gDrawing ? kSS : 1; }
void clear() { cache().items.clear(); }

Fl_RGB_Image* renderSmooth(const std::string& key, int w, int h, Fl_Color background,
                           const std::function<void(int, int, int, int)>& draw) {
    if (w <= 0 || h <= 0) return nullptr;
    const std::string k = key + "|" + std::to_string(w) + "x" + std::to_string(h) + "|" + colorKey(background);
    auto& items = cache().items;
    auto it = items.find(k);
    if (it != items.end()) return it->second.get();
    if (!Fl_Window::current() && !Fl::first_window()) return nullptr;  // serve un display attivo

    const int bw = w * kSS, bh = h * kSS;
    Fl_Offscreen off = fl_create_offscreen(bw, bh);
    fl_begin_offscreen(off);
    fl_color(background);
    fl_rectf(0, 0, bw, bh);
    ++gDrawing;
    draw(0, 0, bw, bh);
    --gDrawing;
    std::vector<unsigned char> big(static_cast<size_t>(bw) * bh * 3);
    fl_read_image(big.data(), 0, 0, bw, bh);
    fl_end_offscreen();
    fl_delete_offscreen(off);

    unsigned char bg[3];
    Fl::get_color(background, bg[0], bg[1], bg[2]);
    return store(k, downsample(big.data(), bw, bh, 3, 0, w, h, bg), w, h);
}

Fl_RGB_Image* photo(const std::string& path, int w, int h, Fl_Color background) {
    if (path.empty() || w <= 0 || h <= 0) return nullptr;
    const std::string k = "photo|" + path + "|" + std::to_string(w) + "x" + std::to_string(h) + "|" + colorKey(background);
    auto& items = cache().items;
    auto it = items.find(k);
    if (it != items.end()) return it->second.get();
    Fl_Shared_Image* src = Fl_Shared_Image::get(path.c_str());
    if (!src || src->w() <= 0 || src->h() <= 0 || src->count() != 1 || src->d() < 1) {
        if (src) src->release();
        return nullptr;
    }
    const unsigned char* data = reinterpret_cast<const unsigned char*>(src->data()[0]);
    // Adatta mantenendo le proporzioni, centrata su sfondo.
    const double s = std::min(double(w) / src->w(), double(h) / src->h());
    const int dw = std::max(1, static_cast<int>(src->w() * s)), dh = std::max(1, static_cast<int>(src->h() * s));
    unsigned char bg[3];
    Fl::get_color(background, bg[0], bg[1], bg[2]);
    std::vector<unsigned char> scaled = downsample(data, src->w(), src->h(), src->d(), src->ld(), dw, dh, bg);
    src->release();
    std::vector<unsigned char> out(static_cast<size_t>(w) * h * 3);
    for (size_t i = 0; i < out.size(); i += 3) std::copy(bg, bg + 3, &out[i]);
    const int ox = (w - dw) / 2, oy = (h - dh) / 2;
    for (int y = 0; y < dh; ++y)
        std::copy(&scaled[static_cast<size_t>(y) * dw * 3], &scaled[static_cast<size_t>(y) * dw * 3] + dw * 3,
                  &out[(static_cast<size_t>(y + oy) * w + ox) * 3]);
    return store(k, std::move(out), w, h);
}

Fl_RGB_Image* kindIcon(ElementKind kind, int size, Fl_Color background) {
    return renderSmooth("kind" + std::to_string(static_cast<int>(kind)), size, size, background,
                        [kind](int x, int y, int w, int h) { drawKindIcon(kind, x, y, w, h); });
}

Fl_RGB_Image* cameraImage(int ci, int li, double focal, int w, int h, Fl_Color background) {
    const auto& db = EquipmentDatabase::instance();
    if (ci < 0 || ci >= static_cast<int>(db.cameras().size()) || li < 0 || li >= static_cast<int>(db.lenses().size()))
        return nullptr;
    if (Fl_RGB_Image* p = photo(db.cameras()[ci].photoPath, w, h, background)) return p;
    const std::string key = "cam" + std::to_string(ci) + "/" + std::to_string(li) + "/" + std::to_string(static_cast<int>(focal));
    return renderSmooth(key, w, h, background, [ci, li, focal](int x, int y, int bw, int bh) {
        const auto& d = EquipmentDatabase::instance();
        drawCameraWithLens(d.cameras()[ci], d.lenses()[li], focal, x, y, bw, bh);
    });
}

Fl_RGB_Image* lensImage(int li, int ci, int w, int h, Fl_Color background) {
    const auto& db = EquipmentDatabase::instance();
    if (li < 0 || li >= static_cast<int>(db.lenses().size())) return nullptr;
    if (Fl_RGB_Image* p = photo(db.lenses()[li].photoPath, w, h, background)) return p;
    if (ci < 0 || ci >= static_cast<int>(db.cameras().size())) return nullptr;
    const std::string key = "lens" + std::to_string(li) + "/" + std::to_string(ci);
    return renderSmooth(key, w, h, background, [ci, li](int x, int y, int bw, int bh) {
        const auto& d = EquipmentDatabase::instance();
        drawCameraWithLens(d.cameras()[ci], d.lenses()[li], d.lenses()[li].focalMin, x, y, bw, bh);
    });
}

}  // namespace ph::images
