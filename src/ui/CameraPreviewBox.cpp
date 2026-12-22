#include "CameraPreviewBox.h"

#include "Theme.h"
#include "core/Equipment.h"
#include "core/ShotRender.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace ph {

namespace {
constexpr int kTitleH = 26;
constexpr int kPad = 6;
constexpr int kWidths[] = {240, 340, 460};
}  // namespace

CameraPreviewBox::CameraPreviewBox(int X, int Y) : Fl_Widget(X, Y, kWidths[1] + 2 * kPad, 200) {
    size(boxWidth(), boxHeight());
    message_ = "Aggiungi un punto di scatto per vedere l'inquadratura.";
    tooltip("Anteprima leggera dell'inquadratura con le impostazioni consigliate.\n"
            "Clic sulla barra: riduci o espandi  \xC2\xB7  quadrato: dimensione  \xC2\xB7  doppio clic: anteprima completa");
}

CameraPreviewBox::~CameraPreviewBox() {
    Fl::remove_timeout(timerCb, this);
    if (worker_.joinable()) worker_.join();
}

int CameraPreviewBox::imageW() const { return kWidths[std::clamp(sizeLevel_, 0, 2)]; }
int CameraPreviewBox::imageH() const { return static_cast<int>(imageW() / aspect_ + 0.5); }
int CameraPreviewBox::boxWidth() const { return imageW() + 2 * kPad; }
int CameraPreviewBox::boxHeight() const { return collapsed_ ? kTitleH : kTitleH + imageH() + 2 * kPad; }

void CameraPreviewBox::setCollapsed(bool c) {
    if (collapsed_ == c) return;
    collapsed_ = c;
    size(boxWidth(), boxHeight());
    if (onLayoutChange) onLayoutChange();
    if (!collapsed_ && hasPending_) {
        Fl::remove_timeout(timerCb, this);
        Fl::add_timeout(0.05, timerCb, this);
    }
}

void CameraPreviewBox::setSizeLevel(int level) {
    level = std::clamp(level, 0, 2);
    if (level == sizeLevel_) return;
    sizeLevel_ = level;
    size(boxWidth(), boxHeight());
    if (onLayoutChange) onLayoutChange();
    // La nuova dimensione richiede un nuovo calcolo.
    hasPending_ = hasPending_ || !pendingScene_.elements().empty();
    Fl::remove_timeout(timerCb, this);
    Fl::add_timeout(0.05, timerCb, this);
}

void CameraPreviewBox::request(const Scene& scene, const Recommendation& rec) {
    pendingScene_ = scene;
    pendingRec_ = rec;
    hasPending_ = true;
    const SceneElement* sp = scene.shootPoint();
    const auto& db = EquipmentDatabase::instance();
    if (sp && sp->cameraIndex >= 0 && sp->cameraIndex < static_cast<int>(db.cameras().size())) {
        const Camera& cam = db.cameras()[sp->cameraIndex];
        const double a = cam.sensorHeightMm > 0 ? cam.sensorWidthMm / cam.sensorHeightMm : 1.5;
        if (std::abs(a - aspect_) > 1e-3) {
            aspect_ = std::clamp(a, 1.0, 2.4);
            size(boxWidth(), boxHeight());
            if (onLayoutChange) onLayoutChange();
        }
    }
    if (collapsed_) return;
    Fl::remove_timeout(timerCb, this);
    Fl::add_timeout(0.25, timerCb, this);
}

void CameraPreviewBox::timerCb(void* data) { static_cast<CameraPreviewBox*>(data)->startRender(); }

void CameraPreviewBox::startRender() {
    if (!hasPending_ || collapsed_) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (busy_) return;  // alla fine del calcolo in corso si riparte con l'ultima richiesta
    }
    const SceneElement* sp = pendingScene_.shootPoint();
    if (!sp) {
        hasPending_ = false;
        image_.clear();
        message_ = "Aggiungi un punto di scatto per vedere l'inquadratura.";
        caption_.clear();
        timing_.clear();
        redraw();
        return;
    }
    ShotSettings st;
    if (pendingRec_.valid) {
        st.aperture = pendingRec_.aperture;
        st.shutterS = pendingRec_.shutterS;
        st.iso = pendingRec_.iso;
        st.whiteBalanceK = pendingRec_.whiteBalanceK;
    }
    char cap[96];
    std::snprintf(cap, sizeof cap, "%s  %s  ISO %d", SettingsEngine::formatAperture(st.aperture).c_str(),
                  SettingsEngine::formatShutter(st.shutterS).c_str(), st.iso);
    caption_ = cap;
    hasPending_ = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        busy_ = true;
    }
    if (worker_.joinable()) worker_.join();
    const int W = imageW(), H = imageH();
    worker_ = std::thread([this, scene = pendingScene_, st, W, H] {
        const auto t0 = std::chrono::steady_clock::now();
        LinearShot lin = renderLinear(scene, st, W, H, 1);
        RenderedShot r = develop(lin, st);
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            result_ = std::move(r.jpeg);
            resultW_ = W;
            resultH_ = H;
            resultSeconds_ = sec;
            resultBackend_ = lin.backend;
            resultReady_ = true;
            busy_ = false;
        }
        Fl::awake(onAwake, this);
    });
    redraw();
}

void CameraPreviewBox::onAwake(void* data) {
    auto* self = static_cast<CameraPreviewBox*>(data);
    {
        std::lock_guard<std::mutex> lock(self->mutex_);
        if (!self->resultReady_) return;
        self->resultReady_ = false;
        self->image_ = std::move(self->result_);
        self->imgW_ = self->resultW_;
        self->imgH_ = self->resultH_;
        char buf[96];
        const std::string& b = self->resultBackend_;
        std::snprintf(buf, sizeof buf, "%.2f s  %s", self->resultSeconds_, b.rfind("GPU", 0) == 0 ? "GPU" : "CPU");
        self->timing_ = buf;
    }
    if (self->worker_.joinable()) self->worker_.join();
    self->message_.clear();
    self->redraw();
    if (self->hasPending_) {
        Fl::remove_timeout(timerCb, self);
        Fl::add_timeout(0.05, timerCb, self);
    }
}

void CameraPreviewBox::draw() {
    const int X = x(), Y = y(), W = w(), H = h();
    theme::softShadow(X, Y, W, H, 10);
    theme::roundedRect(X, Y, W, H, 10, fl_rgb_color(30, 33, 40));
    theme::verticalGradient(X, Y, W, kTitleH, theme::headerTop(), theme::headerBottom(), 10);
    if (!collapsed_) {
        // Angoli inferiori della barra: squadrati sopra l'immagine.
        fl_color(theme::headerBottom());
        fl_rectf(X, Y + kTitleH - 10, W, 10);
    }
    fl_font(FL_HELVETICA_BOLD, 12);
    fl_color(FL_WHITE);
    fl_draw("Inquadratura", X + 10, Y, 120, kTitleH, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    fl_font(FL_HELVETICA, 11);
    fl_color(fl_rgb_color(215, 225, 245));
    fl_draw(caption_.c_str(), X + 100, Y, W - 100 - 60, kTitleH, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);

    // Pulsanti: dimensione e riduci.
    const int by = Y + kTitleH / 2;
    const int sx = X + W - 46, cx = X + W - 20;
    fl_color(FL_WHITE);
    fl_line_style(FL_SOLID, 1);
    const int s = 3 + sizeLevel_ * 2;
    fl_rect(sx - s, by - s, 2 * s, 2 * s);
    fl_line_style(FL_SOLID | FL_CAP_ROUND, 2);
    fl_line(cx - 5, by, cx + 5, by);
    if (collapsed_) fl_line(cx, by - 5, cx, by + 5);
    fl_line_style(0);
    if (collapsed_) return;

    const int ix = X + kPad, iy = Y + kTitleH + kPad;
    const int iw = W - 2 * kPad, ih = H - kTitleH - 2 * kPad;
    fl_color(fl_rgb_color(18, 20, 24));
    fl_rectf(ix, iy, iw, ih);
    if (!message_.empty() || image_.empty()) {
        fl_font(FL_HELVETICA, 12);
        fl_color(fl_rgb_color(190, 195, 205));
        const std::string m = message_.empty() ? std::string("Calcolo dell'inquadratura...") : message_;
        fl_draw(m.c_str(), ix + 10, iy, iw - 20, ih, FL_ALIGN_CENTER | FL_ALIGN_WRAP | FL_ALIGN_INSIDE);
        return;
    }
    fl_push_clip(ix, iy, iw, ih);
    fl_draw_image(image_.data(), ix + (iw - imgW_) / 2, iy + (ih - imgH_) / 2, imgW_, imgH_, 3);
    fl_pop_clip();
    bool busy;
    {
        std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(mutex_));
        busy = busy_;
    }
    fl_font(FL_HELVETICA, 10);
    const std::string t = busy ? std::string("aggiornamento...") : timing_;
    int tw = 0, th = 0;
    fl_measure(t.c_str(), tw, th);
    fl_color(fl_rgb_color(0, 0, 0));
    fl_draw(t.c_str(), ix + iw - tw - 5, iy + ih - 4);
    fl_color(fl_rgb_color(235, 238, 245));
    fl_draw(t.c_str(), ix + iw - tw - 6, iy + ih - 5);
}

int CameraPreviewBox::handle(int event) {
    switch (event) {
        case FL_PUSH: {
            const int ex = Fl::event_x(), ey = Fl::event_y();
            if (ey < y() + kTitleH) {
                if (ex >= x() + w() - 32) setCollapsed(!collapsed_);
                else if (ex >= x() + w() - 58) setSizeLevel((sizeLevel_ + 1) % 3);
                else setCollapsed(!collapsed_);
                return 1;
            }
            if (Fl::event_clicks() > 0 && onOpenPreview) onOpenPreview();
            return 1;
        }
        case FL_ENTER:
        case FL_MOVE:
            return Fl::event_inside(this) ? 1 : 0;
        case FL_LEAVE:
            return 1;
        default:
            return 0;
    }
}

}  // namespace ph
