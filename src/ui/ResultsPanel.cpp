// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ResultsPanel.h"

#include <FL/fl_draw.H>

#include "Theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace ph {

namespace {
std::string fmt(const char* f, double v) {
    char buf[128];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}
constexpr int kTilesW = 360;
}  // namespace

void SettingsTiles::draw() {
    fl_push_clip(x(), y(), w(), h());
    fl_color(theme::panelBg());
    fl_rectf(x(), y(), w(), h());
    if (!rec_.valid) {
        fl_color(fl_rgb_color(120, 60, 60));
        fl_font(FL_HELVETICA, 13);
        fl_draw(rec_.error.c_str(), x() + 10, y() + 10, w() - 20, h() - 20, FL_ALIGN_WRAP | FL_ALIGN_TOP_LEFT);
        fl_pop_clip();
        return;
    }
    struct Tile {
        const char* label;
        std::string value;
    } tiles[] = {
        {"DIAFRAMMA", SettingsEngine::formatAperture(rec_.aperture)},
        {"TEMPO", SettingsEngine::formatShutter(rec_.shutterS)},
        {"ISO", std::to_string(rec_.iso)},
        {"BIL. BIANCO", std::to_string(rec_.whiteBalanceK) + "K"},
    };
    const int gap = 8;
    const int tw = (w() - gap * 5) / 4;
    const int th = std::min(80, h() - 40);
    for (int i = 0; i < 4; ++i) {
        const int tx = x() + gap + i * (tw + gap), ty = y() + gap;
        theme::softShadow(tx, ty, tw, th, 10);
        theme::verticalGradient(tx, ty, tw, th, theme::headerTop(), theme::headerBottom(), 10);
        fl_color(theme::accent());
        fl_rectf(tx + 10, ty + th - 5, tw - 20, 2);
        fl_color(fl_rgb_color(150, 170, 200));
        fl_font(FL_HELVETICA_BOLD, 10);
        fl_draw(tiles[i].label, tx + 8, ty + 16);
        fl_color(FL_WHITE);
        int size = 26;
        fl_font(FL_HELVETICA_BOLD, size);
        while (size > 12 && fl_width(tiles[i].value.c_str()) > tw - 10) fl_font(FL_HELVETICA_BOLD, --size);
        fl_draw(tiles[i].value.c_str(), tx, ty + 20, tw, th - 20, FL_ALIGN_CENTER);
    }
    // Barra di affidabilità ed errore di esposizione.
    const int by = y() + gap + th + 10;
    fl_font(FL_HELVETICA, 12);
    fl_color(fl_rgb_color(60, 65, 75));
    const std::string conf = fmt("Affidabilità %.0f%%", rec_.confidence * 100) +
                             fmt("   \xC2\xB7   esposizione %+.1f EV", rec_.exposureErrorEv) +
                             (rec_.flashMode ? "   \xC2\xB7   flash" : "");
    fl_draw(conf.c_str(), x() + gap, by + 10);
    const int barW = w() - 2 * gap;
    theme::roundedRect(x() + gap, by + 16, barW, 8, 4, fl_rgb_color(214, 218, 226));
    const double c = rec_.confidence;
    fl_color(c > 0.66 ? fl_rgb_color(70, 170, 90) : c > 0.33 ? fl_rgb_color(230, 170, 50) : fl_rgb_color(210, 80, 70));
    theme::roundedRect(x() + gap, by + 16, std::max(8, static_cast<int>(barW * c)), 8, 4, fl_color());
    fl_pop_clip();
}

ResultsPanel::ResultsPanel(int X, int Y, int W, int H) : Fl_Group(X, Y, W, H) {
    tiles_ = new SettingsTiles(X, Y, kTilesW, H);
    details_ = new Fl_Browser(X + kTilesW, Y + 4, (W - kTilesW) / 2, H - 8);
    details_->textsize(12);
    details_->column_char('\t');
    static int widths[] = {125, 0};
    details_->column_widths(widths);
    notes_ = new Fl_Browser(X + kTilesW + (W - kTilesW) / 2, Y + 4, W - kTilesW - (W - kTilesW) / 2 - 4, H - 8);
    notes_->textsize(12);
    details_->has_scrollbar(Fl_Browser_::VERTICAL);
    notes_->has_scrollbar(Fl_Browser_::VERTICAL);
    end();
}

void ResultsPanel::resize(int X, int Y, int W, int H) {
    Fl_Widget::resize(X, Y, W, H);
    const int tw = std::min(kTilesW, W / 2);
    tiles_->resize(X, Y, tw, H);
    const int rest = W - tw;
    const int dw = rest * 11 / 20;
    details_->resize(X + tw, Y + 4, dw, H - 8);
    notes_->resize(X + tw + dw + 4, Y + 4, rest - dw - 8, H - 8);
    lastNotesW_ = notes_->w();
}

void ResultsPanel::show(const Recommendation& r) {
    tiles_->set(r);
    details_->clear();
    notes_->clear();
    if (!r.valid) return;
    auto row = [&](const std::string& k, const std::string& v) { details_->add((k + "\t" + v).c_str()); };
    details_->add("@b@.IMPOSTAZIONI MACCHINA");
    row("Modalità", r.exposureMode);
    row("Messa a fuoco", r.focusMode);
    row("Esposimetro", r.meteringMode);
    row("Scatto", r.driveMode);
    row("Stabilizzazione", r.stabilization);
    row("Formato", r.fileFormat);
    details_->add("@b@.ANALISI DELLA SCENA");
    row("Soggetto", r.subjectName);
    row("Distanza", fmt("%.2f m", r.subjectDistanceM));
    row("Luce sul soggetto", fmt("%.0f lux", r.subjectLux) + fmt(" (EV100 %.1f)", r.ev100));
    row("Rapporto luci", r.lightingRatio);
    row("Focale", fmt("%.0f mm", r.focalMm) + fmt(" (%.0f mm equiv.)", r.equivalentFocalMm));
    row("Campo inquadrato", fmt("%.2f m di larghezza", r.frameWidthM) + fmt(", %.1f\xC2\xB0", r.fovHorizontalDeg));
    row("Profondità di campo",
        fmt("%.2f m", r.dofNearM) + " - " + (r.dofFarM < 0 ? std::string("\xE2\x88\x9E") : fmt("%.2f m", r.dofFarM)) +
            (r.dofFarM < 0 ? std::string() : fmt("  (%.2f m)", r.dofFarM - r.dofNearM)));
    row("Iperfocale", fmt("%.1f m", r.hyperfocalM));
    for (const auto& l : r.lights) {
        if (l.flash)
            row("  " + l.name, fmt("flash: f/%.1f a ISO 100", l.flashAperture));
        else
            row("  " + l.name, fmt("%.0f lux", l.lux));
    }

    notes_->add("@b@.CONSIGLI DEL MOTORE AI");
    if (r.notes.empty()) notes_->add("Nessun problema rilevato: la scena è ben bilanciata.");
    for (const auto& n : r.notes) {
        // Va a capo manualmente sulle note lunghe.
        std::string line, word;
        std::string text = "\xE2\x80\xA2 " + n;
        size_t start = 0;
        const size_t maxChars = static_cast<size_t>(std::max(30, (notes_->w() - 30) / 6));
        while (start < text.size()) {
            size_t end = std::min(text.size(), start + maxChars);
            if (end < text.size()) {
                const size_t sp = text.rfind(' ', end);
                if (sp != std::string::npos && sp > start) end = sp;
            }
            notes_->add(((start == 0 ? std::string() : std::string("   ")) + text.substr(start, end - start)).c_str());
            start = end;
            while (start < text.size() && text[start] == ' ') ++start;
        }
    }
    if (!r.alternatives.empty()) {
        notes_->add("");
        notes_->add("@b@.ALTERNATIVE");
        for (const auto& a : r.alternatives)
            notes_->add((SettingsEngine::formatAperture(a.aperture) + "   " + SettingsEngine::formatShutter(a.shutterS) +
                         "   ISO " + std::to_string(a.iso) + fmt("   (%+.1f EV)", a.exposureErrorEv))
                            .c_str());
    }
}

}  // namespace ph
