// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "AssistantWindow.h"

#include "Theme.h"
#include "ai/AiPrompt.h"
#include "core/Equipment.h"
#include "core/Updater.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Text_Display.H>
#include <FL/fl_ask.H>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>

#ifndef PHOTOHELPER_UPDATE_REPO
#  define PHOTOHELPER_UPDATE_REPO "ABregoli/AB_PhotoHelper"
#endif

namespace ph {

namespace {
constexpr int kPad = 10;

double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double evOf(double n, double t, int iso) { return std::log2(n * n / t) - std::log2(iso / 100.0); }

std::string miniModelDir() { return (std::filesystem::path(EquipmentDatabase::libraryDir()) / "modelli").string(); }

std::string fmt(const char* f, double v) {
    char buf[96];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}

const char* kDetailedSystem =
    "Sei un fotografo e direttore della fotografia esperto. Rispondi in italiano, in modo concreto e ordinato.";
}  // namespace

AssistantWindow::AssistantWindow(const Scene& scene)
    : Fl_Double_Window(800, 680, "Assistente AI locale (llama.cpp)"), scene_(scene) {
    size_range(580, 460);
    color(theme::panelBg());
    presetChoice_ = new Fl_Choice(0, 0, 10, 28, "Preset");
    presetChoice_->add("Veloce: modello mini, solo impostazioni");
    presetChoice_->add("Dettagliato: modello grande, impostazioni e spiegazione");
    presetChoice_->value(0);
    presetChoice_->labelfont(FL_HELVETICA_BOLD);
    presetChoice_->labelsize(13);
    modelInfo_ = new Fl_Box(0, 0, 10, 46);
    modelInfo_->box(FL_FLAT_BOX);
    modelInfo_->color(FL_WHITE);
    modelInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
    modelInfo_->labelsize(12);

    loadBtn_ = new Fl_Button(0, 0, 10, 28, "Carica modello GGUF...");
    downloadBtn_ = new Fl_Button(0, 0, 10, 28, "Scarica il modello mini");
    askBtn_ = new Fl_Button(0, 0, 10, 34, "Chiedi le impostazioni per questa scena");
    askBtn_->color(theme::accent());
    askBtn_->labelcolor(FL_WHITE);
    askBtn_->labelfont(FL_HELVETICA_BOLD);
    question_ = new Fl_Input(0, 0, 10, 28, "Domanda libera");
    question_->align(FL_ALIGN_TOP_LEFT);
    question_->labelsize(12);
    question_->when(FL_WHEN_ENTER_KEY_ALWAYS);
    questionBtn_ = new Fl_Button(0, 0, 10, 28, "Chiedi");
    stopBtn_ = new Fl_Button(0, 0, 10, 28, "Ferma");
    showPrompt_ = new Fl_Check_Button(0, 0, 10, 24, "Mostra la descrizione della scena inviata al modello");
    showPrompt_->labelsize(12);
    buffer_ = new Fl_Text_Buffer();
    output_ = new Fl_Text_Display(0, 0, 10, 10);
    output_->buffer(buffer_);
    output_->textsize(13);
    output_->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
    status_ = new Fl_Box(0, 0, 10, 20);
    status_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    status_->labelsize(12);
    status_->labelcolor(theme::mutedText());

    for (Fl_Widget* w : {static_cast<Fl_Widget*>(presetChoice_), static_cast<Fl_Widget*>(loadBtn_),
                         static_cast<Fl_Widget*>(downloadBtn_), static_cast<Fl_Widget*>(askBtn_),
                         static_cast<Fl_Widget*>(questionBtn_), static_cast<Fl_Widget*>(question_),
                         static_cast<Fl_Widget*>(stopBtn_)})
        w->callback(buttonCb, this);
    stopBtn_->deactivate();
    resizable(output_);
    end();
    layout();
    updateModelInfo();
    status_->label(LocalLlm::available() ? "Pronto." : "photoHelper è stato compilato senza llama.cpp.");
}

AssistantWindow::~AssistantWindow() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
    output_->buffer(nullptr);
    delete buffer_;
}

void AssistantWindow::resize(int X, int Y, int W, int H) {
    Fl_Double_Window::resize(X, Y, W, H);
    layout();
}

void AssistantWindow::layout() {
    const int W = w() - 2 * kPad;
    int y = kPad;
    presetChoice_->resize(kPad + 60, y, std::min(W - 60, 420), 28);
    y += 36;
    modelInfo_->resize(kPad, y, W, 46);
    y += 52;
    loadBtn_->resize(kPad, y, 200, 28);
    downloadBtn_->resize(kPad + 208, y, 200, 28);
    y += 36;
    askBtn_->resize(kPad, y, W, 34);
    y += 58;
    question_->resize(kPad, y, W - 176, 28);
    questionBtn_->resize(kPad + W - 168, y, 80, 28);
    stopBtn_->resize(kPad + W - 80, y, 80, 28);
    y += 34;
    showPrompt_->resize(kPad, y, W, 24);
    y += 28;
    output_->resize(kPad, y, W, h() - y - 30);
    status_->resize(kPad, h() - 26, W, 20);
}

void AssistantWindow::buttonCb(Fl_Widget* w, void* data) {
    auto* self = static_cast<AssistantWindow*>(data);
    if (w == self->presetChoice_) {
        self->setPreset(self->presetChoice_->value() == 1 ? Detailed : Fast);
    } else if (w == self->loadBtn_) {
        Fl_Native_File_Chooser fc;
        fc.title(self->preset_ == Fast ? "Modello GGUF per il preset veloce" : "Modello GGUF per il preset dettagliato");
        fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
        fc.filter("Modelli GGUF\t*.gguf");
        if (fc.show() == 0) self->loadModel(self->preset_, fc.filename(), false);
    } else if (w == self->downloadBtn_) {
        self->downloadMini();
    } else if (w == self->askBtn_) {
        self->askSettings();
    } else if (w == self->questionBtn_ || w == self->question_) {
        self->askQuestion();
    } else if (w == self->stopBtn_) {
        self->stop_ = true;
    }
}

void AssistantWindow::setPreset(Preset p) {
    preset_ = p;
    presetChoice_->value(p == Detailed ? 1 : 0);
    updateModelInfo();
}

void AssistantWindow::open(const Recommendation& rec) {
    rec_ = rec;
    if (LocalLlm::available()) {
        // Ogni preset riprende il modello scelto l'ultima volta; il veloce, in mancanza, il modello mini.
        for (Preset p : {Fast, Detailed}) {
            if (llm(p).loaded()) continue;
            if (!modelPath_[p].empty() && loadModel(p, modelPath_[p], true)) continue;
            if (p == Fast) {
                const std::string mini = LocalLlm::defaultModelPath();
                if (!mini.empty()) loadModel(Fast, mini, true);
            }
        }
    }
    updateModelInfo();
    show();
}

bool AssistantWindow::releaseModel(Preset p) {
    if (busy_) return false;
    llm(p).unload();
    updateModelInfo();
    return true;
}

bool AssistantWindow::loadModel(Preset p, const std::string& path, bool quiet) {
    if (busy_) return false;
    std::string err;
    fl_cursor(FL_CURSOR_WAIT);
    Fl::flush();
    const bool ok = llm(p).load(path, err);
    fl_cursor(FL_CURSOR_DEFAULT);
    if (ok) {
        modelPath_[p] = path;
        status_->copy_label(((p == Fast ? "Preset veloce: " : "Preset dettagliato: ") + path).c_str());
    } else if (!quiet) {
        fl_alert("Impossibile caricare il modello:\n%s\n\n%s", path.c_str(), err.c_str());
    }
    updateModelInfo();
    return ok;
}

void AssistantWindow::updateModelInfo() {
    const LocalLlm& m = llm(preset_);
    std::string t;
    if (!LocalLlm::available()) {
        t = "Questa versione di photoHelper non include llama.cpp.";
    } else if (!m.loaded()) {
        t = preset_ == Fast ? "Nessun modello per il preset veloce. Usa \"Scarica il modello mini\" (circa 7 MB) oppure "
                              "\"Carica modello GGUF...\"."
                            : "Nessun modello grande caricato: verrà mostrata l'analisi completa del motore a regole. "
                              "Carica un modello GGUF messo a punto con tools/ai/finetune_lora.py o un modello instruct.";
    } else {
        t = "Modello: " + m.description() + "\n";
        if (m.isPhotoHelperModel())
            t += m.hasChatTemplate() ? "Addestrato sulle impostazioni di photoHelper; risponde anche a domande libere."
                                     : "Addestrato sulle impostazioni di photoHelper (solo impostazioni della scena).";
        else
            t += m.hasChatTemplate() ? "Modello generico: risponde con la scena come contesto."
                                     : "Modello senza template di chat: le risposte potrebbero essere poco utili.";
    }
    modelInfo_->copy_label(t.c_str());
    const bool idle = !busy_ && !downloading_;
    // Il dettagliato funziona anche senza modello (analisi del motore a regole).
    const bool canAsk = idle && (m.loaded() || preset_ == Detailed);
    if (canAsk) askBtn_->activate(); else askBtn_->deactivate();
    const bool chat = idle && m.loaded() && (m.hasChatTemplate() || !m.isPhotoHelperModel());
    if (chat) {
        question_->activate();
        questionBtn_->activate();
    } else {
        question_->deactivate();
        questionBtn_->deactivate();
    }
    if (idle) presetChoice_->activate(); else presetChoice_->deactivate();
    if (LocalLlm::available() && idle) loadBtn_->activate(); else loadBtn_->deactivate();
    if (LocalLlm::available() && idle && preset_ == Fast) downloadBtn_->show(); else downloadBtn_->hide();
    if (LocalLlm::available() && idle) downloadBtn_->activate(); else downloadBtn_->deactivate();
    redraw();
}

void AssistantWindow::setBusy(bool busy, const char* status) {
    busy_ = busy;
    if (busy) stopBtn_->activate(); else stopBtn_->deactivate();
    status_->copy_label(status);
    updateModelInfo();
}

void AssistantWindow::append(const std::string& text) {
    buffer_->append(text.c_str());
    output_->insert_position(buffer_->length());
    output_->show_insert_position();
}

void AssistantWindow::showEngineDetails() {
    const Recommendation& r = rec_;
    std::string t = "ANALISI COMPLETA DEL MOTORE A REGOLE\n" + aiAnswer(r) + "\n";
    t += "Modo di esposizione: " + r.exposureMode + "\nMisurazione: " + r.meteringMode + "\nStabilizzazione: " +
         r.stabilization + "\nFormato: " + r.fileFormat + "\n\n";
    t += "Soggetto: " + r.subjectName + fmt(" a %.2f m", r.subjectDistanceM) + fmt(", %.0f lux", r.subjectLux) +
         fmt(" (EV100 %.1f)\n", r.ev100);
    t += fmt("Focale %.0f mm", r.focalMm) + fmt(" (equivalente %.0f mm)", r.equivalentFocalMm) +
         fmt(", campo orizzontale %.1f gradi", r.fovHorizontalDeg) + fmt(", inquadratura larga %.2f m\n", r.frameWidthM);
    t += "Profondità di campo: " + fmt("%.2f m", r.dofNearM) + " - " +
         (r.dofFarM < 0 ? std::string("infinito") : fmt("%.2f m", r.dofFarM)) + fmt(" (iperfocale %.1f m)\n", r.hyperfocalM);
    if (!r.lightingRatio.empty()) t += "Rapporto luci: " + r.lightingRatio + "\n";
    if (!r.lights.empty()) {
        t += "\nLUCI SUL SOGGETTO\n";
        for (const auto& l : r.lights)
            t += "- " + l.name + (l.flash ? fmt(": flash, f/%.1f a ISO 100", l.flashAperture) : fmt(": %.0f lux", l.lux)) +
                 fmt(", %.0f K\n", l.colorTempK);
    }
    if (!r.notes.empty()) {
        t += "\nCONSIGLI\n";
        for (const auto& n : r.notes) t += "- " + n + "\n";
    }
    if (!r.alternatives.empty()) {
        t += "\nALTERNATIVE\n";
        for (const auto& a : r.alternatives)
            t += "- " + SettingsEngine::formatAperture(a.aperture) + "  " + SettingsEngine::formatShutter(a.shutterS) +
                 "  ISO " + std::to_string(a.iso) + fmt("  (%+.1f EV)\n", a.exposureErrorEv);
    }
    append(t);
}

void AssistantWindow::askSettings() {
    if (busy_) return;
    buffer_->text("");
    if (!rec_.valid) {
        append("Il motore non riesce a valutare la scena: " + rec_.error +
               "\nAggiungi un punto di scatto e un soggetto, poi riprova.\n");
        return;
    }
    const std::string scene = aiScenePrompt(scene_, rec_);
    if (showPrompt_->value()) append("SCENA INVIATA AL MODELLO\n" + scene + "\n");
    LocalLlm& m = llm(preset_);
    if (preset_ == Fast) {
        if (!m.loaded()) return;
        if (m.isPhotoHelperModel() || !m.hasChatTemplate()) {
            run({{&m, "IMPOSTAZIONI (preset veloce)\n", aiChatPrompt(scene), 120, kAiAnswerEnd, true}});
        } else {
            const std::string sys = "Sei un esperto di fotografia. Rispondi in italiano con una sola riga, esattamente nel "
                                    "formato: Diaframma f/N | Tempo 1/T | ISO I | Bianco K K";
            run({{&m, "IMPOSTAZIONI (preset veloce)\n", m.chatPrompt(sys, "Scena:\n" + scene), 60, "", true}});
        }
        return;
    }
    // Preset dettagliato.
    if (!m.loaded()) {
        showEngineDetails();
        append("\n(Carica un modello grande nel preset dettagliato per avere anche la spiegazione del modello.)\n");
        return;
    }
    const std::string engine = aiAnswer(rec_);
    const std::string explainUser =
        "Scena da fotografare:\n" + scene + "\nImpostazioni calcolate dal motore di photoHelper:\n" + engine +
        "\nSpiega in dettaglio: 1) perché queste impostazioni (diaframma, tempo, ISO, bilanciamento); 2) come "
        "posizionare e regolare le luci; 3) due alternative con pro e contro; 4) i rischi principali (mosso, rumore, "
        "profondità di campo, dominanti) e come evitarli.";
    std::vector<Job> jobs;
    if (m.isPhotoHelperModel()) {
        // Prima le impostazioni nel formato dell'addestramento, poi la spiegazione in chat.
        jobs.push_back({&m, "IMPOSTAZIONI (preset dettagliato)\n", aiChatPrompt(scene), 120, kAiAnswerEnd, true});
        if (m.hasChatTemplate())
            jobs.push_back({&m, "SPIEGAZIONE\n", m.chatPrompt(kDetailedSystem, explainUser), 700, kAiAnswerEnd, false});
    } else if (m.hasChatTemplate()) {
        const std::string sys = std::string(kDetailedSystem) +
                                " Prima riga obbligatoria, esattamente nel formato: Diaframma f/N | Tempo 1/T | ISO I | "
                                "Bianco K K. Poi la spiegazione.";
        jobs.push_back({&m, "IMPOSTAZIONI E SPIEGAZIONE (preset dettagliato)\n",
                        m.chatPrompt(sys, "Scena da fotografare:\n" + scene + "\nQuali impostazioni uso? Spiega il perché, "
                                          "come regolare le luci, alternative e rischi."),
                        800, "", true});
    } else {
        jobs.push_back({&m, "IMPOSTAZIONI (preset dettagliato)\n", aiChatPrompt(scene), 120, kAiAnswerEnd, true});
    }
    run(std::move(jobs));
}

void AssistantWindow::askQuestion() {
    if (busy_) return;
    LocalLlm& m = llm(preset_);
    if (!m.loaded()) return;
    const std::string q = question_->value();
    if (q.empty()) return;
    std::string system =
        "Sei l'assistente fotografico di photoHelper. Rispondi in italiano, in modo pratico, a domande su fotografia e video.";
    if (preset_ == Fast) system += " Rispondi in poche righe.";
    if (rec_.valid)
        system += "\nScena attuale:\n" + aiScenePrompt(scene_, rec_) + "Impostazioni calcolate dal motore di photoHelper:\n" +
                  aiAnswer(rec_);
    buffer_->text("");
    append("DOMANDA\n" + q + "\n\n");
    run({{&m, "RISPOSTA\n", m.chatPrompt(system, q), preset_ == Fast ? 250 : 700, kAiAnswerEnd, false}});
}

void AssistantWindow::run(std::vector<Job> jobs) {
    if (worker_.joinable()) worker_.join();
    stop_ = false;
    finished_ = false;
    pending_.clear();
    settingsAnswer_.clear();
    error_.clear();
    lineStart_ = true;
    hadSettingsJob_ = false;
    for (const auto& j : jobs) hadSettingsJob_ = hadSettingsJob_ || j.settings;
    startTime_ = nowSeconds();
    setBusy(true, "Il modello sta scrivendo...");
    worker_ = std::thread([this, jobs] {
        for (const auto& job : jobs) {
            if (stop_) break;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                pending_ += job.header;
            }
            Fl::awake(onAwake, this);
            // Il marcatore di fine ("<fine>") non va mostrato: ci si ferma al primo '<' della risposta.
            // Per le risposte brevi (impostazioni) si taglia al primo '<'; per le spiegazioni si trattiene solo
            // la parte finale che potrebbe essere l'inizio del marcatore, così il testo libero resta intatto.
            std::string tail, out, err;
            bool cut = false, wrote = false;
            job.llm->generate(job.prompt, job.maxTokens, job.stop, out, err, [&](const std::string& piece) {
                if (!cut) {
                    std::string emit;
                    if (job.stop.empty()) {
                        emit = piece;
                    } else if (job.settings) {
                        emit = piece;
                        const size_t lt = emit.find('<');
                        if (lt != std::string::npos) emit.erase(lt), cut = true;
                    } else {
                        tail += piece;
                        const size_t at = tail.find(job.stop);
                        if (at != std::string::npos) {
                            emit = tail.substr(0, at);
                            tail.clear();
                            cut = true;
                        } else {
                            size_t keep = 0;
                            for (size_t k = std::min(tail.size(), job.stop.size() - 1); k > 0; --k)
                                if (tail.compare(tail.size() - k, k, job.stop, 0, k) == 0) { keep = k; break; }
                            emit = tail.substr(0, tail.size() - keep);
                            tail.erase(0, tail.size() - keep);
                        }
                    }
                    if (emit.find_first_not_of(" \t\r\n") != std::string::npos) wrote = true;
                    std::lock_guard<std::mutex> lock(mutex_);
                    pending_ += emit;
                }
                Fl::awake(onAwake, this);
                return !stop_.load();
            });
            std::lock_guard<std::mutex> lock(mutex_);
            if (!cut) {
                pending_ += tail;
                if (tail.find_first_not_of(" \t\r\n") != std::string::npos) wrote = true;
            }
            if (!wrote && err.empty() && !stop_)
                pending_ += "(il modello non ha scritto nulla: per le spiegazioni serve un modello chat più grande)";
            pending_ += "\n";
            if (job.settings && settingsAnswer_.empty()) settingsAnswer_ = out;
            if (!err.empty()) error_ = err;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            finished_ = true;
        }
        Fl::awake(onAwake, this);
    });
}

void AssistantWindow::onAwake(void* data) {
    auto* self = static_cast<AssistantWindow*>(data);
    std::string text;
    bool finished, downloaded;
    {
        std::lock_guard<std::mutex> lock(self->mutex_);
        text.swap(self->pending_);
        finished = self->finished_;
        if (finished) self->finished_ = false;
        downloaded = self->downloadDone_;
        self->downloadDone_ = false;
    }
    if (downloaded) {
        if (self->worker_.joinable()) self->worker_.join();
        self->downloading_ = false;
        if (!self->downloadError_.empty()) {
            self->status_->copy_label(("Download non riuscito: " + self->downloadError_).c_str());
            self->updateModelInfo();
        } else {
            self->loadModel(Fast, (std::filesystem::path(miniModelDir()) / LocalLlm::miniModelFileName()).string(), false);
        }
    }
    if (!self->busy_) return;
    // Testo in streaming, senza gli spazi a inizio riga (SentencePiece li mette davanti alle parole).
    if (!text.empty()) {
        std::string clean;
        for (char c : text) {
            if (self->lineStart_ && c == ' ') continue;
            clean += c;
            self->lineStart_ = c == '\n';
        }
        self->append(clean);
    }
    if (!finished) return;
    if (self->worker_.joinable()) self->worker_.join();
    const double secs = nowSeconds() - self->startTime_;
    std::string report;
    if (!self->error_.empty()) report += "\n[Errore: " + self->error_ + "]\n";
    if (self->hadSettingsJob_ && self->rec_.valid) {
        AiSettings s;
        report += "\nMOTORE A REGOLE\n" + aiAnswer(self->rec_);
        if (parseAiAnswer(self->settingsAnswer_, s)) {
            const double diff = evOf(s.aperture, s.shutterS, s.iso) - evOf(self->rec_.aperture, self->rec_.shutterS, self->rec_.iso);
            const double shown = std::fabs(diff) < 0.05 ? 0.0 : -diff;
            char buf[200];
            std::snprintf(buf, sizeof buf, "\nDifferenza di esposizione tra modello e motore: %+.1f EV (%s).\n", shown,
                          std::fabs(diff) <= 0.34 ? "in pratica uguale" : std::fabs(diff) <= 1.0 ? "piccola" : "da verificare");
            report += buf;
        } else {
            report += "\nLa risposta del modello non è nel formato atteso: confronto non possibile.\n";
        }
    }
    self->append(report);
    char st[160];
    std::snprintf(st, sizeof st, "Risposta in %.1f s (llama.cpp sulla CPU).", secs);
    self->setBusy(false, st);
}

void AssistantWindow::downloadMini() {
    if (downloading_ || busy_) return;
    downloading_ = true;
    downloadError_.clear();
    status_->label("Download del modello mini da GitHub...");
    updateModelInfo();
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([this] {
        std::error_code ec;
        std::filesystem::create_directories(miniModelDir(), ec);
        const std::string dest = (std::filesystem::path(miniModelDir()) / LocalLlm::miniModelFileName()).string();
        const std::string url = std::string("https://github.com/") + PHOTOHELPER_UPDATE_REPO + "/releases/latest/download/" +
                                LocalLlm::miniModelFileName();
        std::string err;
        if (!Updater::download(url, dest, err)) err = err.empty() ? "errore sconosciuto" : err;
        else if (std::filesystem::file_size(dest, ec) < 1024) err = "file scaricato non valido";
        std::lock_guard<std::mutex> lock(mutex_);
        downloadError_ = err;
        downloadDone_ = true;
        Fl::awake(onAwake, this);
    });
}

void AssistantWindow::applyPrefs(const Preferences& p) {
    modelPath_[Fast] = p.getString("assistente.modello_veloce", p.getString("assistente.modello", ""));
    modelPath_[Detailed] = p.getString("assistente.modello_dettagliato", "");
    setPreset(p.getInt("assistente.preset", 0) == 1 ? Detailed : Fast);
    const int W = p.getInt("assistente.larghezza", 0), H = p.getInt("assistente.altezza", 0);
    if (W >= 580 && H >= 460) size(W, H);
    showPrompt_->value(p.getBool("assistente.mostra_scena", false) ? 1 : 0);
}

void AssistantWindow::storePrefs(Preferences& p) const {
    if (!modelPath_[Fast].empty()) p.set("assistente.modello_veloce", modelPath_[Fast]);
    if (!modelPath_[Detailed].empty()) p.set("assistente.modello_dettagliato", modelPath_[Detailed]);
    p.set("assistente.preset", preset_ == Detailed ? 1 : 0);
    p.set("assistente.larghezza", w());
    p.set("assistente.altezza", h());
    p.set("assistente.mostra_scena", showPrompt_->value() != 0);
}

}  // namespace ph
