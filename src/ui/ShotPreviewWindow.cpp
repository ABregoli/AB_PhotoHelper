// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ShotPreviewWindow.h"

#include "Theme.h"
#include "ai/PersonalDataset.h"
#include "core/Equipment.h"
#include "core/ShotRender.h"

#include <FL/Fl.H>
#include <FL/Fl_BMP_Image.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_JPEG_Image.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Text_Display.H>
#include <FL/Fl_Value_Slider.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <functional>
#include <memory>

namespace ph {

namespace {

constexpr int kSideW = 300;  // colonna dei controlli / del referto
constexpr int kTabH = 26;

// Ridimensionamento bilineare di un'immagine RGB.
std::vector<uint8_t> scaleRgb(const std::vector<uint8_t>& src, int sw, int sh, int dw, int dh) {
    std::vector<uint8_t> out(static_cast<size_t>(std::max(0, dw)) * std::max(0, dh) * 3);
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return out;
    if (sw == dw && sh == dh) return src;
    // Riduzioni forti: media a blocchi (niente scalettature), altrimenti bilineare.
    const bool box = sw >= dw * 2 && sh >= dh * 2;
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x) {
            uint8_t* o = &out[(static_cast<size_t>(y) * dw + x) * 3];
            if (box) {
                const int x0 = x * sw / dw, x1 = std::max(x0 + 1, (x + 1) * sw / dw);
                const int y0 = y * sh / dh, y1 = std::max(y0 + 1, (y + 1) * sh / dh);
                unsigned acc[3] = {0, 0, 0}, n = 0;
                for (int yy = y0; yy < y1; ++yy)
                    for (int xx = x0; xx < x1; ++xx) {
                        const uint8_t* p = &src[(static_cast<size_t>(yy) * sw + xx) * 3];
                        acc[0] += p[0];
                        acc[1] += p[1];
                        acc[2] += p[2];
                        ++n;
                    }
                for (int c = 0; c < 3; ++c) o[c] = static_cast<uint8_t>(acc[c] / n);
            } else {
                const double fx = std::max(0.0, (x + 0.5) * sw / dw - 0.5), fy = std::max(0.0, (y + 0.5) * sh / dh - 0.5);
                const int x0 = std::min(sw - 1, static_cast<int>(fx)), y0 = std::min(sh - 1, static_cast<int>(fy));
                const int x1 = std::min(sw - 1, x0 + 1), y1 = std::min(sh - 1, y0 + 1);
                const double ax = fx - x0, ay = fy - y0;
                for (int c = 0; c < 3; ++c) {
                    auto px = [&](int xx, int yy) { return src[(static_cast<size_t>(yy) * sw + xx) * 3 + c]; };
                    const double v = (px(x0, y0) * (1 - ax) + px(x1, y0) * ax) * (1 - ay) + (px(x0, y1) * (1 - ax) + px(x1, y1) * ax) * ay;
                    o[c] = static_cast<uint8_t>(std::lround(v));
                }
            }
        }
    return out;
}

void pill(int x, int y, const char* text, Fl_Color bg) {
    fl_font(FL_HELVETICA_BOLD, 12);
    const int w = static_cast<int>(fl_width(text)) + 16;
    theme::roundedRect(x, y, w, 20, 10, bg);
    fl_color(FL_WHITE);
    fl_draw(text, x + 8, y + 14);
}

std::string escapeMenu(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '/' || c == '\\' || c == '&' || c == '_') out += '\\';
        out += c;
    }
    return out;
}

bool writeBmp(const std::string& path, const std::vector<uint8_t>& rgb, int w, int h) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    const int row = (w * 3 + 3) & ~3;
    const uint32_t dataSize = static_cast<uint32_t>(row) * h, fileSize = 54 + dataSize;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) f.put(static_cast<char>(v >> (8 * i) & 0xFF)); };
    auto u16 = [&](uint16_t v) { f.put(static_cast<char>(v & 0xFF)); f.put(static_cast<char>(v >> 8)); };
    f.put('B');
    f.put('M');
    u32(fileSize);
    u32(0);
    u32(54);
    u32(40);
    u32(static_cast<uint32_t>(w));
    u32(static_cast<uint32_t>(h));
    u16(1);
    u16(24);
    u32(0);
    u32(dataSize);
    u32(2835);
    u32(2835);
    u32(0);
    u32(0);
    std::vector<char> line(static_cast<size_t>(row), 0);
    for (int y = h - 1; y >= 0; --y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = &rgb[(static_cast<size_t>(y) * w + x) * 3];
            line[x * 3] = static_cast<char>(p[2]);
            line[x * 3 + 1] = static_cast<char>(p[1]);
            line[x * 3 + 2] = static_cast<char>(p[0]);
        }
        f.write(line.data(), row);
    }
    return static_cast<bool>(f);
}

// Converte un'immagine FLTK (grigio, grigio+alfa, RGB, RGBA) in RGB a 8 bit.
bool imageToRgb(Fl_Image* img, std::vector<uint8_t>& out, int& w, int& h) {
    if (!img || img->w() <= 0 || img->h() <= 0 || img->count() != 1 || !img->data() || !img->data()[0]) return false;
    w = img->w();
    h = img->h();
    const int d = img->d();
    if (d < 1 || d > 4) return false;
    const int ld = img->ld() ? img->ld() : w * d;
    const auto* src = reinterpret_cast<const uint8_t*>(img->data()[0]);
    out.resize(static_cast<size_t>(w) * h * 3);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = src + static_cast<size_t>(y) * ld + static_cast<size_t>(x) * d;
            uint8_t* o = &out[(static_cast<size_t>(y) * w + x) * 3];
            if (d >= 3) {
                o[0] = p[0];
                o[1] = p[1];
                o[2] = p[2];
            } else {
                o[0] = o[1] = o[2] = p[0];
            }
        }
    return true;
}

void rotateRgb(std::vector<uint8_t>& rgb, int& w, int& h, int orientation) {
    if (orientation != 3 && orientation != 6 && orientation != 8) return;
    const int nw = orientation == 3 ? w : h, nh = orientation == 3 ? h : w;
    std::vector<uint8_t> out(rgb.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int nx, ny;
            if (orientation == 3) nx = w - 1 - x, ny = h - 1 - y;
            else if (orientation == 6) nx = h - 1 - y, ny = x;  // 90° in senso orario
            else nx = y, ny = w - 1 - x;                         // 90° in senso antiorario
            for (int c = 0; c < 3; ++c)
                out[(static_cast<size_t>(ny) * nw + nx) * 3 + c] = rgb[(static_cast<size_t>(y) * w + x) * 3 + c];
        }
    rgb.swap(out);
    w = nw;
    h = nh;
}

}  // namespace

// ---------------------------------------------------------------- vista dell'immagine

class ShotView : public Fl_Widget {
public:
    ShotView(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}

    // Immagine singola (b vuota) o confronto affiancato con divisore.
    void set(std::vector<uint8_t> a, std::vector<uint8_t> b, int w, int h, const char* labelA, const char* labelB) {
        a_ = std::move(a);
        b_ = std::move(b);
        iw_ = w;
        ih_ = h;
        labelA_ = labelA ? labelA : "";
        labelB_ = labelB ? labelB : "";
        scaledW_ = -1;
        redraw();
    }
    void clearImage(const char* placeholder) {
        a_.clear();
        b_.clear();
        iw_ = ih_ = 0;
        placeholder_ = placeholder;
        redraw();
    }
    bool split() const { return !b_.empty(); }
    // true = adatta alla finestra, false = 100% (un pixel dell'immagine per pixel dello schermo).
    void setFit(bool fit) {
        fit_ = fit;
        panX_ = panY_ = 0;
        redraw();
    }
    bool fit() const { return fit_; }
    std::function<void()> onZoomToggled;  // doppio clic
    int imageW() const { return iw_; }
    int imageH() const { return ih_; }

    // Immagine come appare (con il divisore applicato) alla risoluzione originale.
    std::vector<uint8_t> composite() const {
        if (!split()) return a_;
        std::vector<uint8_t> out = a_;
        const int sx = static_cast<int>(split_ * iw_);
        for (int y = 0; y < ih_; ++y)
            for (int x = sx; x < iw_; ++x)
                for (int c = 0; c < 3; ++c) out[(static_cast<size_t>(y) * iw_ + x) * 3 + c] = b_[(static_cast<size_t>(y) * iw_ + x) * 3 + c];
        return out;
    }

    int handle(int e) override {
        if (a_.empty()) return Fl_Widget::handle(e);
        auto nearDivider = [&] { return split() && std::abs(Fl::event_x() - (dx_ + static_cast<int>(split_ * dw_))) < 14; };
        switch (e) {
            case FL_ENTER:
            case FL_MOVE:
                fl_cursor(nearDivider() ? FL_CURSOR_WE : !fit_ ? FL_CURSOR_MOVE : split() ? FL_CURSOR_WE : FL_CURSOR_DEFAULT);
                return 1;
            case FL_LEAVE:
                fl_cursor(FL_CURSOR_DEFAULT);
                return 1;
            case FL_PUSH:
                if (Fl::event_clicks() > 0 && onZoomToggled) {
                    Fl::event_clicks(0);
                    onZoomToggled();
                    return 1;
                }
                // In modalità "adatta" tutta l'immagine sposta il divisore; al 100% solo vicino al divisore.
                draggingDivider_ = split() && (fit_ || nearDivider());
                pressX_ = Fl::event_x();
                pressY_ = Fl::event_y();
                pressPanX_ = panX_;
                pressPanY_ = panY_;
                if (draggingDivider_) moveDivider();
                return 1;
            case FL_DRAG:
                if (draggingDivider_) moveDivider();
                else if (!fit_) {
                    panX_ = pressPanX_ + Fl::event_x() - pressX_;
                    panY_ = pressPanY_ + Fl::event_y() - pressY_;
                    redraw();
                }
                return 1;
            case FL_RELEASE:
                draggingDivider_ = false;
                return 1;
            default:
                return Fl_Widget::handle(e);
        }
    }

    void moveDivider() {
        if (dw_ <= 0) return;
        split_ = std::clamp((Fl::event_x() - dx_) / static_cast<double>(dw_), 0.02, 0.98);
        redraw();
    }

    void draw() override {
        fl_push_clip(x(), y(), w(), h());
        theme::verticalGradient(x(), y(), w(), h(), fl_rgb_color(46, 50, 58), fl_rgb_color(30, 33, 38));
        if (iw_ <= 0 || a_.empty()) {
            fl_color(fl_rgb_color(170, 176, 188));
            fl_font(FL_HELVETICA, 14);
            fl_draw(placeholder_.c_str(), x(), y(), w(), h(), FL_ALIGN_CENTER | FL_ALIGN_WRAP);
            fl_pop_clip();
            return;
        }
        int dw, dh;
        if (fit_) {
            // Adatta l'immagine allo spazio mantenendo le proporzioni (riduzione con media: niente scalettature).
            const double s = std::min((w() - 16) / static_cast<double>(iw_), (h() - 16) / static_cast<double>(ih_));
            dw = std::max(1, static_cast<int>(iw_ * std::min(s, 4.0)));
            dh = std::max(1, static_cast<int>(ih_ * std::min(s, 4.0)));
        } else {
            dw = iw_;
            dh = ih_;
        }
        if (dw != scaledW_ || dh != scaledH_) {
            sa_ = scaleRgb(a_, iw_, ih_, dw, dh);
            sb_ = b_.empty() ? std::vector<uint8_t>() : scaleRgb(b_, iw_, ih_, dw, dh);
            scaledW_ = dw;
            scaledH_ = dh;
        }
        // Al 100% l'immagine si sposta trascinandola, senza uscire dalla vista.
        auto place = [](int start, int size, int img, int& pan) {
            int pos = start + (size - img) / 2 + pan;
            if (img > size) pos = std::clamp(pos, start + size - img, start);
            else pos = start + (size - img) / 2;
            pan = pos - (start + (size - img) / 2);
            return pos;
        };
        dx_ = place(x(), w(), dw, panX_);
        dw_ = dw;
        const int dy = place(y(), h(), dh, panY_);
        theme::softShadow(dx_, dy, dw, dh, 4);
        if (!split()) {
            fl_draw_image(sa_.data(), dx_, dy, dw, dh, 3);
            if (!labelA_.empty()) pill(std::max(dx_, x()) + 8, std::max(dy, y()) + 8, labelA_.c_str(), fl_rgb_color(30, 34, 42));
        } else {
            const int sx = dx_ + static_cast<int>(split_ * dw);
            fl_push_clip(dx_, dy, sx - dx_, dh);
            fl_draw_image(sa_.data(), dx_, dy, dw, dh, 3);
            fl_pop_clip();
            fl_push_clip(sx, dy, dx_ + dw - sx, dh);
            fl_draw_image(sb_.data(), dx_, dy, dw, dh, 3);
            fl_pop_clip();
            fl_color(FL_WHITE);
            fl_line_style(FL_SOLID, 2);
            fl_line(sx, dy, sx, dy + dh - 1);
            fl_line_style(0);
            const int cy = dy + dh / 2;
            fl_color(FL_WHITE);
            fl_pie(sx - 11, cy - 11, 22, 22, 0, 360);
            fl_color(fl_rgb_color(60, 64, 72));
            fl_polygon(sx - 3, cy - 5, sx - 8, cy, sx - 3, cy + 5);
            fl_polygon(sx + 3, cy - 5, sx + 8, cy, sx + 3, cy + 5);
            // Etichette agli angoli della parte visibile.
            const int vx0 = std::max(dx_, x()), vx1 = std::min(dx_ + dw, x() + w()), vy = std::max(dy, y());
            pill(vx0 + 8, vy + 8, labelA_.c_str(), fl_rgb_color(150, 90, 30));
            fl_font(FL_HELVETICA_BOLD, 12);
            const int lw = static_cast<int>(fl_width(labelB_.c_str())) + 16;
            pill(vx1 - lw - 8, vy + 8, labelB_.c_str(), theme::accent());
        }
        fl_pop_clip();
    }

private:
    std::vector<uint8_t> a_, b_, sa_, sb_;
    int iw_ = 0, ih_ = 0;
    int scaledW_ = -1, scaledH_ = -1;
    int dx_ = 0, dw_ = 0;
    double split_ = 0.5;
    bool fit_ = true;
    bool draggingDivider_ = false;
    int panX_ = 0, panY_ = 0, pressX_ = 0, pressY_ = 0, pressPanX_ = 0, pressPanY_ = 0;
    std::string labelA_, labelB_;
    std::string placeholder_ = "";
};

// ---------------------------------------------------------------- istogramma

class HistogramView : public Fl_Widget {
public:
    HistogramView(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
    void set(const PhotoStats* s) {
        stats_ = s ? *s : PhotoStats();
        has_ = s != nullptr;
        redraw();
    }
    void draw() override {
        theme::roundedRect(x(), y(), w(), h(), 8, fl_rgb_color(34, 37, 43));
        if (!has_) return;
        const int px = x() + 8, py = y() + 6, pw = w() - 16, ph = h() - 22;
        int maxV = 1;
        for (int i = 2; i < 254; ++i) maxV = std::max({maxV, stats_.histLum[i], stats_.histR[i], stats_.histG[i], stats_.histB[i]});
        auto yOf = [&](int v) { return py + ph - static_cast<int>(std::min(1.0, std::sqrt(v / static_cast<double>(maxV))) * ph); };
        // Luminanza piena, canali come linee.
        fl_color(fl_rgb_color(96, 100, 110));
        for (int i = 0; i < 256; ++i) {
            const int x0 = px + i * pw / 256, x1 = px + (i + 1) * pw / 256;
            const int yy = yOf(stats_.histLum[i]);
            fl_rectf(x0, yy, std::max(1, x1 - x0), py + ph - yy);
        }
        const int* ch[3] = {stats_.histR, stats_.histG, stats_.histB};
        const Fl_Color col[3] = {fl_rgb_color(235, 80, 80), fl_rgb_color(90, 210, 110), fl_rgb_color(90, 150, 255)};
        fl_line_style(FL_SOLID, 1);
        for (int c = 0; c < 3; ++c) {
            fl_color(col[c]);
            fl_begin_line();
            for (int i = 0; i < 256; ++i) fl_vertex(px + (i + 0.5) * pw / 256.0, yOf(ch[c][i]));
            fl_end_line();
        }
        fl_line_style(0);
        // Zone bruciate.
        fl_font(FL_HELVETICA, 10);
        fl_color(fl_rgb_color(170, 176, 188));
        char buf[64];
        std::snprintf(buf, sizeof buf, "ombre chiuse %.1f%%", stats_.clipLowPct);
        fl_draw(buf, px, y() + h() - 4);
        std::snprintf(buf, sizeof buf, "alte luci bruciate %.1f%%", stats_.clipHighPct);
        fl_draw(buf, px + pw - static_cast<int>(fl_width(buf)), y() + h() - 4);
    }

private:
    PhotoStats stats_;
    bool has_ = false;
};

// ---------------------------------------------------------------- finestra

ShotPreviewWindow::ShotPreviewWindow(Scene& scene)
    : Fl_Double_Window(1180, 760, "Anteprima dello scatto e analisi foto"), scene_(scene) {
    size_range(860, 560);
    color(theme::panelBg());
    tabs_ = new Fl_Tabs(0, 0, w(), h());
    buildPreviewTab(0, kTabH, w(), h() - kTabH);
    buildAnalysisTab(0, kTabH, w(), h() - kTabH);
    analysisTab_->hide();
    tabs_->end();
    tabs_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<ShotPreviewWindow*>(d);
        if (self->tabs_->value() == self->previewTab_) self->scheduleRender();
    }, this);
    resizable(tabs_);
    end();
}

ShotPreviewWindow::~ShotPreviewWindow() {
    Fl::remove_timeout(renderTimer, this);
    previewInfoView_->buffer(nullptr);
    reportView_->buffer(nullptr);
    delete previewInfo_;
    delete report_;
}

void ShotPreviewWindow::buildPreviewTab(int X, int Y, int W, int H) {
    previewTab_ = new Fl_Group(X, Y, W, H, "Anteprima dello scatto");
    previewTab_->labelsize(13);
    shot_ = new ShotView(X + 8, Y + 8, W - kSideW - 24, H - 16);
    shot_->clearImage("Aggiungi un punto di scatto e un soggetto alla scena per vedere l'anteprima.");
    shot_->onZoomToggled = [this] {
        zoom_->value(zoom_->value() == 0 ? 1 : 0);
        shot_->setFit(zoom_->value() == 0);
    };

    auto* side = new Fl_Group(X + W - kSideW - 8, Y + 8, kSideW, H - 16);
    int sx = side->x() + 4, sy = side->y() + 4, sw = kSideW - 8;
    auto label = [&](const char* text, bool header) {
        auto* b = new Fl_Box(sx, sy, sw, header ? 22 : 18, text);
        b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        b->labelsize(header ? 13 : 12);
        b->labelfont(header ? FL_HELVETICA_BOLD : FL_HELVETICA);
        b->labelcolor(header ? theme::text() : theme::mutedText());
        sy += header ? 24 : 18;
    };
    label("Vista", true);
    viewMode_ = new Fl_Choice(sx, sy, sw, 26);
    viewMode_->add("Confronto affiancato RAW e JPEG");
    viewMode_->add("JPEG della fotocamera");
    viewMode_->add("RAW (sviluppo neutro)");
    viewMode_->value(0);
    viewMode_->callback(controlCb, this);
    sy += 32;
    {
        const int hw = (sw - 8) / 2;
        auto* lr = new Fl_Box(sx, sy, hw, 16, "Risoluzione");
        auto* lz = new Fl_Box(sx + hw + 8, sy, hw, 16, "Zoom");
        for (auto* b : {lr, lz}) {
            b->labelsize(11);
            b->labelcolor(theme::mutedText());
            b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        }
        sy += 16;
        resolution_ = new Fl_Choice(sx, sy, hw, 26);
        resolution_->add("Finestra");
        resolution_->add("Full HD 1920");
        resolution_->add("2880 px");
        resolution_->add("4K 3840");
        resolution_->value(1);
        resolution_->tooltip("Risoluzione del rendering e dell'immagine salvata");
        resolution_->callback(controlCb, this);
        zoom_ = new Fl_Choice(sx + hw + 8, sy, hw, 26);
        zoom_->add("Adatta");
        zoom_->add("100%");
        zoom_->value(0);
        zoom_->tooltip("Al 100% trascina l'immagine per spostarla (anche doppio clic)");
        zoom_->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<ShotPreviewWindow*>(d);
            self->shot_->setFit(self->zoom_->value() == 0);
        }, this);
        sy += 36;
    }

    label("Impostazioni dello scatto", true);
    const int half = (sw - 8) / 2;
    auto* la = new Fl_Box(sx, sy, half, 16, "Diaframma");
    auto* ls = new Fl_Box(sx + half + 8, sy, half, 16, "Tempo");
    for (auto* b : {la, ls}) {
        b->labelsize(11);
        b->labelcolor(theme::mutedText());
        b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    }
    sy += 16;
    aperture_ = new Fl_Choice(sx, sy, half, 26);
    shutter_ = new Fl_Choice(sx + half + 8, sy, half, 26);
    sy += 32;
    auto* li = new Fl_Box(sx, sy, half, 16, "ISO");
    li->labelsize(11);
    li->labelcolor(theme::mutedText());
    li->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    sy += 16;
    iso_ = new Fl_Choice(sx, sy, half, 26);
    for (Fl_Choice* c : {aperture_, shutter_, iso_}) c->callback(controlCb, this);
    resetBtn_ = new Fl_Button(sx + half + 8, sy, half, 26, "Valori consigliati");
    resetBtn_->labelsize(12);
    resetBtn_->tooltip("Torna alle impostazioni calcolate dal motore");
    resetBtn_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<ShotPreviewWindow*>(d);
        self->userEdited_ = false;
        self->settingsFromRecommendation();
        self->linearDirty_ = true;
        self->scheduleRender();
    }, this);
    sy += 34;
    auto slider = [&](const char* text, double lo, double hi, double step) {
        auto* s = new Fl_Value_Slider(sx, sy + 16, sw, 22, text);
        s->type(FL_HOR_NICE_SLIDER);
        s->bounds(lo, hi);
        s->step(step);
        s->labelsize(11);
        s->textsize(11);
        s->labelcolor(theme::mutedText());
        s->align(FL_ALIGN_TOP_LEFT);
        s->callback(controlCb, this);
        s->when(FL_WHEN_CHANGED);
        sy += 46;
        return s;
    };
    wb_ = slider("Bilanciamento del bianco (K)", 2500, 10000, 100);
    sy += 4;
    label("Sviluppo del RAW (senza perdite)", true);
    rawEv_ = slider("Esposizione (EV)", -3, 3, 0.1);
    rawWb_ = slider("Bilanciamento del bianco in sviluppo (K)", 2500, 10000, 100);
    saveBtn_ = new Fl_Button(sx, sy, sw, 28, "Salva l'anteprima come immagine...");
    saveBtn_->labelsize(12);
    saveBtn_->callback([](Fl_Widget*, void* d) { static_cast<ShotPreviewWindow*>(d)->saveImage(); }, this);
    sy += 36;
    previewInfo_ = new Fl_Text_Buffer();
    previewInfoView_ = new Fl_Text_Display(sx, sy, sw, side->y() + side->h() - sy - 4);
    previewInfoView_->buffer(previewInfo_);
    previewInfoView_->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
    previewInfoView_->textsize(12);
    previewInfoView_->box(FL_DOWN_BOX);
    previewInfoView_->color(fl_rgb_color(250, 251, 253));
    side->end();
    side->resizable(previewInfoView_);
    previewTab_->end();
    previewTab_->resizable(shot_);
}

void ShotPreviewWindow::buildAnalysisTab(int X, int Y, int W, int H) {
    analysisTab_ = new Fl_Group(X, Y, W, H, "Analizza una foto scattata");
    analysisTab_->labelsize(13);
    auto* bar = new Fl_Group(X + 8, Y + 8, W - 16, 30);
    auto* load = new Fl_Button(X + 8, Y + 8, 150, 30, "Carica foto...");
    load->color(theme::accent());
    load->labelcolor(FL_WHITE);
    load->labelsize(13);
    load->tooltip("JPEG, PNG, BMP o RAW (CR2, CR3, NEF, ARW, DNG, ORF, RW2, RAF, PEF...)");
    load->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<ShotPreviewWindow*>(d);
        Fl_Native_File_Chooser fc;
        fc.title("Scegli la foto scattata");
        fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
        fc.filter("Foto e RAW\t*.{jpg,jpeg,png,bmp,cr2,cr3,nef,nrw,arw,dng,orf,rw2,raf,pef,srw,JPG,JPEG,PNG,BMP,CR2,CR3,NEF,NRW,ARW,DNG,ORF,RW2,RAF,PEF,SRW}");
        if (fc.show() != 0) return;
        self->loadPhoto(fc.filename());
    }, this);
    photoName_ = new Fl_Box(X + 166, Y + 8, W - 166 - 2 * 250 - 24, 30, "Nessuna foto caricata");
    photoName_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    photoName_->labelsize(12);
    photoName_->labelcolor(theme::mutedText());
    usePhotoSettingsBtn_ = new Fl_Button(X + W - 8 - 2 * 250 - 8, Y + 8, 250, 30, "Simula con le impostazioni della foto");
    usePhotoSettingsBtn_->labelsize(12);
    usePhotoSettingsBtn_->tooltip("Apre l'anteprima della scena con diaframma, tempo e ISO letti dagli EXIF");
    usePhotoSettingsBtn_->deactivate();
    usePhotoSettingsBtn_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<ShotPreviewWindow*>(d);
        const ExifInfo& ex = self->exif_;
        auto nearest = [](const auto& list, double v) {
            int best = 0;
            for (size_t i = 0; i < list.size(); ++i)
                if (std::fabs(std::log2(list[i] / v)) < std::fabs(std::log2(list[best] / v))) best = static_cast<int>(i);
            return best;
        };
        if (!self->apertures_.empty()) self->aperture_->value(nearest(self->apertures_, ex.aperture));
        if (!self->shutters_.empty()) self->shutter_->value(nearest(self->shutters_, ex.shutterS));
        if (!self->isos_.empty()) self->iso_->value(nearest(self->isos_, static_cast<double>(ex.iso)));
        self->userEdited_ = true;
        self->linearDirty_ = true;
        self->tabs_->value(self->previewTab_);
        self->scheduleRender();
    }, this);
    applyBtn_ = new Fl_Button(X + W - 8 - 250, Y + 8, 250, 30, "Applica le modifiche alla scena");
    applyBtn_->labelsize(12);
    applyBtn_->tooltip("Cambia potenza e posizione della luce principale come suggerito");
    applyBtn_->deactivate();
    applyBtn_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<ShotPreviewWindow*>(d);
        const int n = applyChanges(self->scene_, self->analysis_.changes);
        self->applyBtn_->deactivate();
        if (n && self->onSceneModified) self->onSceneModified();
    }, this);
    bar->end();
    bar->resizable(photoName_);

    const int top = Y + 46;
    photo_ = new ShotView(X + 8, top, W - kSideW - 120 - 24, H - 46 - 150);
    photo_->clearImage("Carica la foto scattata (JPEG o RAW): photoHelper legge gli EXIF, misura esposizione, colore, "
                       "nitidezza e rumore e propone le modifiche alle impostazioni e alla scena.");
    histogram_ = new HistogramView(X + 8, top + photo_->h() + 8, photo_->w(), 134);
    const int sideX = X + W - kSideW - 120 - 8;
    ratingLabel_ = new Fl_Box(sideX, top, 90, 26, "Gradimento");
    ratingLabel_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    ratingLabel_->labelsize(12);
    ratingLabel_->labelfont(FL_HELVETICA_BOLD);
    rating_ = new Fl_Choice(sideX + 90, top, kSideW + 120 - 90, 26);
    rating_->textsize(12);
    rating_->add("Non valutata|1 - Da rifare|2 - Scarsa|3 - Discreta|4 - Buona|5 - Ottima");
    rating_->value(0);
    rating_->tooltip("Quanto ti piace il risultato della foto. Le foto gradite insegnano al modello le impostazioni "
                     "usate; quelle non gradite le impostazioni corrette dall'analisi.");
    rating_->deactivate();
    rating_->callback([](Fl_Widget* w, void* d) {
        static_cast<ShotPreviewWindow*>(d)->setRating(static_cast<Fl_Choice*>(w)->value());
    }, this);
    datasetInfo_ = new Fl_Box(sideX, top + 28, kSideW + 120, 34);
    datasetInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    datasetInfo_->labelsize(11);
    datasetInfo_->labelcolor(theme::mutedText());
    datasetInfo_->copy_label("Le foto analizzate entrano nel dataset personale per riaddestrare il modello locale.");
    report_ = new Fl_Text_Buffer();
    reportView_ = new Fl_Text_Display(sideX, top + 66, kSideW + 120, H - 46 - 8 - 66);
    reportView_->buffer(report_);
    reportView_->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
    reportView_->textsize(12);
    reportView_->box(FL_DOWN_BOX);
    reportView_->color(fl_rgb_color(250, 251, 253));
    report_->text("Referto dell'analisi.\n\nCarica una foto per confrontarla con la scena e con le impostazioni consigliate.");
    analysisTab_->end();
    analysisTab_->resizable(photo_);
}

void ShotPreviewWindow::resize(int X, int Y, int W, int H) {
    Fl_Double_Window::resize(X, Y, W, H);
    // L'istogramma resta alto 134 px sotto la foto.
    histogram_->resize(photo_->x(), photo_->y() + photo_->h() + 8, photo_->w(), 134);
    layoutAnalysisSide();
    if (resolution_->value() == 0) linearDirty_ = true;  // la risoluzione segue la finestra
    if (tabs_->value() == previewTab_) scheduleRender();
}

void ShotPreviewWindow::layoutAnalysisSide() {
    // Voto e stato del dataset hanno altezza fissa sopra il referto, che prende il resto della colonna.
    const int top = analysisTab_->y() + 46;
    const int sx = reportView_->x(), sw = reportView_->w();
    ratingLabel_->resize(sx, top, 90, 26);
    rating_->resize(sx + 90, top, sw - 90, 26);
    datasetInfo_->resize(sx, top + 28, sw, 34);
    reportView_->resize(sx, top + 66, sw, analysisTab_->y() + analysisTab_->h() - 8 - (top + 66));
}

void ShotPreviewWindow::open(const Recommendation& rec, int tab) {
    rec_ = rec;
    linearDirty_ = true;
    fillSettingChoices();
    if (!userEdited_) settingsFromRecommendation();
    tabs_->value(tab == 1 ? analysisTab_ : previewTab_);
    show();
    if (tab == 1 && hasPhoto_) analyze();
    scheduleRender();
}

void ShotPreviewWindow::sceneChanged(const Recommendation& rec) {
    rec_ = rec;
    linearDirty_ = true;
    fillSettingChoices();
    if (!userEdited_) settingsFromRecommendation();
    if (!shown()) return;
    if (hasPhoto_) analyze();
    scheduleRender();
}

void ShotPreviewWindow::fillSettingChoices() {
    const SceneElement* sp = scene_.shootPoint();
    const auto& db = EquipmentDatabase::instance();
    // Valori attuali da mantenere se ancora disponibili.
    const double curN = aperture_->value() >= 0 && aperture_->value() < static_cast<int>(apertures_.size()) ? apertures_[aperture_->value()] : 0;
    const double curT = shutter_->value() >= 0 && shutter_->value() < static_cast<int>(shutters_.size()) ? shutters_[shutter_->value()] : 0;
    const int curIso = iso_->value() >= 0 && iso_->value() < static_cast<int>(isos_.size()) ? isos_[iso_->value()] : 0;
    double maxAp = 1.4, minAp = 22, fastest = 1.0 / 4000;
    int baseIso = 100, maxIso = 25600;
    if (sp) {
        const Camera& cam = db.cameras()[sp->cameraIndex];
        const Lens& lens = db.lenses()[sp->lensIndex];
        maxAp = lens.maxApertureAt(sp->focalMm);
        minAp = lens.apertureMin;
        fastest = cam.maxShutter;
        baseIso = cam.baseIso;
        maxIso = cam.maxIso;
    }
    static const double kN[] = {0.95, 1.0, 1.2, 1.4, 1.6, 1.8, 2.0, 2.2, 2.5, 2.8, 3.2, 3.5, 4.0, 4.5, 5.0, 5.6,
                                6.3,  7.1, 8.0, 9.0, 10,  11,  13,  14,  16,  18,  20,  22,  25,  29,  32};
    apertures_.clear();
    for (double n : kN)
        if (n >= maxAp - 0.05 && n <= minAp + 0.05) apertures_.push_back(n);
    if (apertures_.empty() || apertures_.front() > maxAp + 0.05) apertures_.insert(apertures_.begin(), maxAp);
    static const double kT[] = {30, 25, 20, 15, 13, 10, 8, 6, 5, 4, 3.2, 2.5, 2, 1.6, 1.3, 1};
    static const double kDen[] = {1.3,  1.6,  2,    2.5,  3,    4,    5,    6,    8,    10,   13,   15,   20,  25,
                                  30,   40,   50,   60,   80,   100,  125,  160,  200,  250,  320,  400,  500, 640,
                                  800,  1000, 1250, 1600, 2000, 2500, 3200, 4000, 5000, 6400, 8000, 10000, 12800, 16000};
    shutters_.clear();
    for (double t : kT) shutters_.push_back(t);
    for (double den : kDen)
        if (1.0 / den >= fastest * 0.99) shutters_.push_back(1.0 / den);
    static const int kIso[] = {50,   64,   80,   100,  125,  160,  200,   250,   320,   400,   500,   640,
                               800,  1000, 1250, 1600, 2000, 2500, 3200,  4000,  5000,  6400,  8000,  10000,
                               12800, 16000, 20000, 25600, 32000, 40000, 51200, 64000, 80000, 102400};
    isos_.clear();
    for (int v : kIso)
        if (v >= baseIso && v <= maxIso) isos_.push_back(v);
    if (isos_.empty()) isos_.push_back(baseIso);

    aperture_->clear();
    for (double n : apertures_) aperture_->add(escapeMenu(SettingsEngine::formatAperture(n)).c_str());
    shutter_->clear();
    for (double t : shutters_) shutter_->add(escapeMenu(SettingsEngine::formatShutter(t)).c_str());
    iso_->clear();
    for (int v : isos_) iso_->add(std::to_string(v).c_str());
    auto nearest = [](const auto& list, double v) {
        int best = 0;
        if (v <= 0) return best;
        for (size_t i = 0; i < list.size(); ++i)
            if (std::fabs(std::log2(list[i] / v)) < std::fabs(std::log2(list[best] / v))) best = static_cast<int>(i);
        return best;
    };
    aperture_->value(nearest(apertures_, curN));
    shutter_->value(nearest(shutters_, curT));
    iso_->value(nearest(isos_, static_cast<double>(curIso)));
}

void ShotPreviewWindow::settingsFromRecommendation() {
    auto nearest = [](const auto& list, double v) {
        int best = 0;
        for (size_t i = 0; i < list.size(); ++i)
            if (std::fabs(std::log2(list[i] / v)) < std::fabs(std::log2(list[best] / v))) best = static_cast<int>(i);
        return best;
    };
    if (rec_.valid) {
        aperture_->value(nearest(apertures_, rec_.aperture));
        shutter_->value(nearest(shutters_, rec_.shutterS));
        iso_->value(nearest(isos_, static_cast<double>(rec_.iso)));
        wb_->value(rec_.whiteBalanceK);
        rawWb_->value(rec_.whiteBalanceK);
    } else {
        wb_->value(5500);
        rawWb_->value(5500);
    }
    rawEv_->value(0);
}

void ShotPreviewWindow::controlCb(Fl_Widget* w, void* d) {
    auto* self = static_cast<ShotPreviewWindow*>(d);
    if (w == self->aperture_ || w == self->shutter_ || w == self->iso_ || w == self->wb_) self->userEdited_ = true;
    if (w == self->wb_) self->rawWb_->value(self->wb_->value());
    // Bilanciamento, sviluppo del RAW e vista non cambiano l'immagine del sensore: basta svilupparla.
    if (w != self->wb_ && w != self->rawEv_ && w != self->rawWb_ && w != self->viewMode_) self->linearDirty_ = true;
    self->scheduleRender();
}

void ShotPreviewWindow::scheduleRender() {
    if (renderPending_) return;
    renderPending_ = true;
    Fl::add_timeout(0.06, renderTimer, this);
}

void ShotPreviewWindow::renderTimer(void* d) {
    auto* self = static_cast<ShotPreviewWindow*>(d);
    self->renderPending_ = false;
    if (self->shown() && self->tabs_->value() == self->previewTab_) self->render();
}

void ShotPreviewWindow::render() {
    const SceneElement* sp = scene_.shootPoint();
    if (!sp) {
        shot_->clearImage("Aggiungi un punto di scatto alla scena (trascinalo dall'elenco elementi) per vedere l'anteprima.");
        previewInfo_->text("");
        return;
    }
    ShotSettings st;
    st.aperture = apertures_.empty() ? 4.0 : apertures_[std::max(0, aperture_->value())];
    st.shutterS = shutters_.empty() ? 1.0 / 125 : shutters_[std::max(0, shutter_->value())];
    st.iso = isos_.empty() ? 100 : isos_[std::max(0, iso_->value())];
    st.whiteBalanceK = static_cast<int>(wb_->value());
    st.rawExposureEv = rawEv_->value();
    st.rawWhiteBalanceK = static_cast<int>(rawWb_->value());
    // Proporzioni del sensore della fotocamera montata.
    const Camera& cam = EquipmentDatabase::instance().cameras()[sp->cameraIndex];
    const double aspect = cam.sensorHeightMm > 0 ? cam.sensorWidthMm / cam.sensorHeightMm : 1.5;
    int W, H, ss = 1;
    static const int kLongSide[] = {0, 1920, 2880, 3840};
    const int res = std::clamp(resolution_->value(), 0, 3);
    if (res == 0) {
        // Dimensione della vista con 2x2 campioni per pixel.
        const int availW = std::max(64, shot_->w() - 16), availH = std::max(48, shot_->h() - 16);
        W = availW;
        H = static_cast<int>(W / aspect);
        if (H > availH) H = availH, W = static_cast<int>(H * aspect);
        ss = 2;
    } else {
        // Lato lungo fisso; ridotta nella vista con la media dei pixel, quindi già senza scalettature.
        W = kLongSide[res];
        H = static_cast<int>(std::lround(W / aspect));
    }
    if (linearDirty_ || linear_.width != W || linear_.height != H) {
        fl_cursor(FL_CURSOR_WAIT);
        Fl::flush();
        const auto t0 = std::chrono::steady_clock::now();
        linear_ = renderLinear(scene_, st, W, H, ss);
        renderSeconds_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        linearDirty_ = false;
    }
    RenderedShot r = develop(linear_, st);
    fl_cursor(FL_CURSOR_DEFAULT);
    const int mode = viewMode_->value();
    if (mode == 0) shot_->set(std::move(r.raw), std::move(r.jpeg), W, H, "RAW", "JPEG fotocamera");
    else if (mode == 1) shot_->set(std::move(r.jpeg), {}, W, H, "JPEG della fotocamera", nullptr);
    else shot_->set(std::move(r.raw), {}, W, H, "RAW, sviluppo neutro", nullptr);

    std::string t;
    char buf[256];
    std::snprintf(buf, sizeof buf, "%s  ·  %s  ·  ISO %d  ·  %d K\n", SettingsEngine::formatAperture(st.aperture).c_str(),
                  SettingsEngine::formatShutter(st.shutterS).c_str(), st.iso, st.whiteBalanceK);
    t += buf;
    if (rec_.valid) {
        const double evSet = std::log2(st.aperture * st.aperture / st.shutterS) - std::log2(st.iso / 100.0);
        const double evRec = std::log2(rec_.aperture * rec_.aperture / rec_.shutterS) - std::log2(rec_.iso / 100.0);
        const double diff = evRec - evSet;
        if (std::fabs(diff) < 0.15) t += "Impostazioni consigliate dal motore.\n";
        else {
            std::snprintf(buf, sizeof buf, "%+.1f EV rispetto al consiglio del motore.\n", diff);
            t += buf;
        }
    }
    std::snprintf(buf, sizeof buf, "Immagine %d × %d px, calcolata in %.1f s su %s.\n", W, H, renderSeconds_,
                  linear_.backend.c_str());
    t += buf;
    std::snprintf(buf, sizeof buf, "\nAlte luci bruciate: JPEG %.1f%%, RAW %.1f%%\n", r.clippedJpegPct, r.clippedRawPct);
    t += buf;
    for (const auto& n : r.notes) t += "• " + n + "\n";
    t += "\nJPEG: bilanciamento, contrasto, saturazione, riduzione rumore e nitidezza applicati dalla fotocamera; "
         "le alte luci oltre il bianco sono perse.\n"
         "RAW: dati del sensore con sviluppo neutro, circa 1 stop in più nelle alte luci; esposizione e bianco "
         "si correggono dopo lo scatto senza perdite.\n"
         "\nNel confronto trascina il divisore per spostarlo. Doppio clic: zoom al 100% e ritorno.";
    previewInfo_->text(t.c_str());
}

void ShotPreviewWindow::applyPrefs(const Preferences& p) {
    viewMode_->value(std::clamp(p.getInt("anteprima.vista", viewMode_->value()), 0, viewMode_->size() - 2));
    resolution_->value(std::clamp(p.getInt("anteprima.risoluzione", resolution_->value()), 0, resolution_->size() - 2));
    zoom_->value(std::clamp(p.getInt("anteprima.zoom", zoom_->value()), 0, zoom_->size() - 2));
    shot_->setFit(zoom_->value() == 0);
    if (p.has("anteprima.w")) {
        const int W = std::max(860, p.getInt("anteprima.w", w())), H = std::max(560, p.getInt("anteprima.h", h()));
        size(W, H);
    }
    linearDirty_ = true;
}

void ShotPreviewWindow::storePrefs(Preferences& p) const {
    p.set("anteprima.vista", viewMode_->value());
    p.set("anteprima.risoluzione", resolution_->value());
    p.set("anteprima.zoom", zoom_->value());
    p.set("anteprima.w", w());
    p.set("anteprima.h", h());
}

bool ShotPreviewWindow::loadPhoto(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        fl_alert("Impossibile aprire %s", path.c_str());
        return false;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    exif_ = parseExif(bytes);
    const bool raw = isRawExtension(path);
    std::unique_ptr<Fl_Image> img;
    std::vector<uint8_t> jpeg;
    photoSourceNote_.clear();
    if (raw) {
        jpeg = extractEmbeddedJpeg(bytes);
        if (jpeg.empty()) {
            fl_alert("Il file RAW non contiene un'anteprima JPEG leggibile.");
            return false;
        }
        img.reset(new Fl_JPEG_Image("raw", jpeg.data()));
        photoSourceNote_ = "RAW: analizzo l'anteprima JPEG sviluppata dalla fotocamera, incorporata nel file.";
    } else if (bytes.size() > 3 && bytes[0] == 0xFF && bytes[1] == 0xD8) {
        img.reset(new Fl_JPEG_Image("jpeg", bytes.data()));
    } else if (bytes.size() > 8 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G') {
        img.reset(new Fl_PNG_Image("png", bytes.data(), static_cast<int>(bytes.size())));
    } else if (bytes.size() > 2 && bytes[0] == 'B' && bytes[1] == 'M') {
        img.reset(new Fl_BMP_Image(path.c_str()));
    }
    std::vector<uint8_t> rgb;
    int w = 0, h = 0;
    if (!img || !imageToRgb(img.get(), rgb, w, h)) {
        fl_alert("Formato non riconosciuto o immagine danneggiata:\n%s", path.c_str());
        return false;
    }
    rotateRgb(rgb, w, h, exif_.orientation);
    // Le misure si fanno a una risoluzione fissa (lato lungo 1600 px), così nitidezza e rumore
    // sono confrontabili tra foto di dimensioni diverse.
    const int longSide = std::max(w, h);
    if (longSide > 1600) {
        const int nw = std::max(1, w * 1600 / longSide), nh = std::max(1, h * 1600 / longSide);
        rgb = scaleRgb(rgb, w, h, nw, nh);
        w = nw;
        h = nh;
    }
    photoRgb_ = std::move(rgb);
    photoW_ = w;
    photoH_ = h;
    hasPhoto_ = true;
    const auto slash = path.find_last_of("/\\");
    photoName_->copy_label((slash == std::string::npos ? path : path.substr(slash + 1)).c_str());
    photo_->set(photoRgb_, {}, w, h, raw ? "anteprima del RAW" : nullptr, nullptr);
    photoPath_ = path;
    addPending_ = true;
    exampleId_.clear();
    analyze();
    return true;
}

void ShotPreviewWindow::analyze() {
    if (!hasPhoto_) return;
    analysis_ = analyzePhoto(photoRgb_.data(), photoW_, photoH_, exif_, scene_, rec_);
    histogram_->set(&analysis_.stats);
    if (analysis_.changes.empty()) applyBtn_->deactivate();
    else applyBtn_->activate();
    if (exif_.aperture > 0 && exif_.shutterS > 0 && exif_.iso > 0 && scene_.shootPoint()) usePhotoSettingsBtn_->activate();
    else usePhotoSettingsBtn_->deactivate();
    showReport();
    // La foto entra nel dataset una volta, con la scena com'era al caricamento (non dopo
    // "Applica le modifiche alla scena", che descrive già il prossimo scatto).
    if (addPending_) {
        addPending_ = false;
        addToDataset();
    }
}

void ShotPreviewWindow::addToDataset() {
    if (!dataset_) return;
    bool ok = false;
    std::string why;
    const PersonalExample e = PersonalDataset::fromAnalysis(photoPath_, analysis_, scene_, rec_, ok, why);
    if (!ok) {
        rating_->value(0);
        rating_->deactivate();
        datasetInfo_->copy_label(("Non aggiunta al dataset personale: " + why + ".").c_str());
        redraw();
        return;
    }
    const bool existed = dataset_->find(e.id) != nullptr;
    dataset_->upsert(e);
    dataset_->save();
    exampleId_ = e.id;
    const PersonalExample* stored = dataset_->find(e.id);
    rating_->value(stored ? stored->rating : 0);
    rating_->activate();
    updateDatasetInfo(existed ? "Foto già nel dataset personale, aggiornata." : "Aggiunta al dataset personale.");
    if (onDatasetChanged) onDatasetChanged();
}

void ShotPreviewWindow::setRating(int rating) {
    if (!dataset_ || exampleId_.empty()) return;
    rating_->value(std::clamp(rating, 0, 5));
    dataset_->setRating(exampleId_, rating);
    dataset_->save();
    const PersonalExample* e = dataset_->find(exampleId_);
    std::string what;
    if (e && !PersonalDataset::usable(*e))
        what = "Voto salvato: senza correzioni proposte questa foto non viene usata per l'addestramento.";
    else if (e && e->rating >= 4)
        what = "Voto salvato: il modello imparerà le impostazioni di questa foto.";
    else
        what = "Voto salvato: il modello imparerà le impostazioni corrette dall'analisi.";
    updateDatasetInfo(what);
    if (onDatasetChanged) onDatasetChanged();
}

void ShotPreviewWindow::updateDatasetInfo(const std::string& prefix) {
    if (!dataset_) return;
    char buf[160];
    std::snprintf(buf, sizeof buf, " %d foto, %d nuove da addestrare.", static_cast<int>(dataset_->examples().size()),
                  dataset_->untrainedCount());
    datasetInfo_->copy_label((prefix + buf).c_str());
    redraw();
}

void ShotPreviewWindow::showReport() {
    std::string t;
    if (!photoSourceNote_.empty()) t += photoSourceNote_ + "\n\n";
    t += "COSA SI VEDE NELLA FOTO\n";
    for (const auto& s : analysis_.findings) t += "• " + s + "\n";
    t += "\nIMPOSTAZIONI DELLA FOTOCAMERA\n";
    for (const auto& s : analysis_.settingSuggestions) t += "• " + s + "\n";
    t += "\nATTREZZATURA E SCENA\n";
    for (const auto& s : analysis_.assetSuggestions) t += "• " + s + "\n";
    char buf[200];
    std::snprintf(buf, sizeof buf,
                  "\nMISURE\nLuminanza mediana %.0f/255 · contrasto %.0f livelli (5%%–95%%)\nNitidezza %.0f · rumore σ %.1f · "
                  "rapporto R/B %.2f\n",
                  analysis_.stats.medianLum, analysis_.stats.p95 - analysis_.stats.p5, analysis_.stats.sharpness,
                  analysis_.stats.noiseSigma, analysis_.stats.redBlueRatio);
    t += buf;
    if (!analysis_.changes.empty())
        t += "\n«Applica le modifiche alla scena» cambia la luce principale sul piano; il motore ricalcola le impostazioni.";
    report_->text(t.c_str());
}

void ShotPreviewWindow::saveImage() {
    if (shot_->imageW() <= 0) return;
    Fl_Native_File_Chooser fc;
    fc.title("Salva l'anteprima");
    fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
    fc.filter("Immagine BMP\t*.bmp");
    fc.preset_file("anteprima.bmp");
    fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM);
    if (fc.show() != 0) return;
    std::string path = fc.filename();
    if (path.size() < 4 || (path.substr(path.size() - 4) != ".bmp" && path.substr(path.size() - 4) != ".BMP")) path += ".bmp";
    if (!writeBmp(path, shot_->composite(), shot_->imageW(), shot_->imageH())) fl_alert("Impossibile salvare %s", path.c_str());
}

}  // namespace ph
