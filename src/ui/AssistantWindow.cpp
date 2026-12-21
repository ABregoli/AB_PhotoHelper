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
}  // namespace

AssistantWindow::AssistantWindow(const Scene& scene)
    : Fl_Double_Window(780, 640, "Assistente AI locale (llama.cpp)"), scene_(scene) {
    size_range(560, 420);
    color(theme::panelBg());
    modelInfo_ = new Fl_Box(kPad, kPad, w() - 2 * kPad, 46);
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

    loadBtn_->callback(buttonCb, this);
    downloadBtn_->callback(buttonCb, this);
    askBtn_->callback(buttonCb, this);
    questionBtn_->callback(buttonCb, this);
    question_->callback(buttonCb, this);
    stopBtn_->callback(buttonCb, this);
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
    Fl::remove_timeout(nullptr, this);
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
    if (w == self->loadBtn_) {
        Fl_Native_File_Chooser fc;
        fc.title("Scegli un modello GGUF");
        fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
        fc.filter("Modelli GGUF\t*.gguf");
        if (fc.show() == 0) self->loadModel(fc.filename(), false);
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

void AssistantWindow::open(const Recommendation& rec) {
    rec_ = rec;
    if (!llm_.loaded() && LocalLlm::available()) {
        // Prima il modello scelto l'ultima volta, poi il modello mini accanto all'eseguibile.
        if (modelPath_.empty() || !loadModel(modelPath_, true)) {
            const std::string mini = LocalLlm::defaultModelPath();
            if (!mini.empty()) loadModel(mini, true);
        }
    }
    show();
}

bool AssistantWindow::loadModel(const std::string& path, bool quiet) {
    if (busy_) return false;
    std::string err;
    fl_cursor(FL_CURSOR_WAIT);
    Fl::flush();
    const bool ok = llm_.load(path, err);
    fl_cursor(FL_CURSOR_DEFAULT);
    if (ok) {
        modelPath_ = path;
        status_->copy_label(("Modello caricato: " + path).c_str());
    } else if (!quiet) {
        fl_alert("Impossibile caricare il modello:\n%s\n\n%s", path.c_str(), err.c_str());
    }
    updateModelInfo();
    return ok;
}

void AssistantWindow::updateModelInfo() {
    std::string t;
    if (!LocalLlm::available()) {
        t = "Questa versione di photoHelper non include llama.cpp.";
    } else if (!llm_.loaded()) {
        t = "Nessun modello caricato. Usa \"Scarica il modello mini\" (addestrato sul motore di photoHelper, circa "
            "7 MB) oppure \"Carica modello GGUF...\" per un modello tuo.";
    } else {
        t = "Modello: " + llm_.description() + "\n";
        if (llm_.isPhotoHelperModel())
            t += llm_.hasChatTemplate() ? "Addestrato sulle impostazioni di photoHelper; risponde anche a domande libere."
                                        : "Addestrato sulle impostazioni di photoHelper (solo impostazioni della scena).";
        else
            t += llm_.hasChatTemplate() ? "Modello generico: risponde alle domande libere con la scena come contesto."
                                        : "Modello senza template di chat: le risposte potrebbero essere poco utili.";
    }
    modelInfo_->copy_label(t.c_str());
    const bool ready = llm_.loaded() && !busy_ && !downloading_;
    if (ready) askBtn_->activate(); else askBtn_->deactivate();
    const bool chat = ready && (llm_.hasChatTemplate() || !llm_.isPhotoHelperModel());
    if (chat) {
        question_->activate();
        questionBtn_->activate();
    } else {
        question_->deactivate();
        questionBtn_->deactivate();
    }
    if (LocalLlm::available() && !busy_ && !downloading_) loadBtn_->activate(); else loadBtn_->deactivate();
    if (LocalLlm::available() && !busy_ && !downloading_) downloadBtn_->activate(); else downloadBtn_->deactivate();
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

void AssistantWindow::askSettings() {
    if (busy_ || !llm_.loaded()) return;
    if (!rec_.valid) {
        buffer_->text("");
        append("Il motore non riesce a valutare la scena: " + rec_.error +
               "\nAggiungi un punto di scatto e un soggetto, poi riprova.\n");
        return;
    }
    const std::string scene = aiScenePrompt(scene_, rec_);
    buffer_->text("");
    if (showPrompt_->value()) append("SCENA INVIATA AL MODELLO\n" + scene + "\n");
    if (llm_.isPhotoHelperModel() || !llm_.hasChatTemplate()) {
        append("RISPOSTA DEL MODELLO LOCALE\n");
        startGeneration(aiChatPrompt(scene), 120, kAiAnswerEnd, true);
    } else {
        // Modello generico: gli si chiede di rispondere nello stesso formato.
        const std::string system =
            "Sei un esperto di fotografia. Rispondi in italiano. Prima riga obbligatoria, esattamente nel formato: "
            "Diaframma f/N | Tempo 1/T | ISO I | Bianco K K. Poi al massimo tre righe di consigli pratici.";
        append("RISPOSTA DEL MODELLO LOCALE\n");
        startGeneration(llm_.chatPrompt(system, "Scena da fotografare:\n" + scene + "Quali impostazioni uso?"), 300, "",
                        true);
    }
}

void AssistantWindow::askQuestion() {
    if (busy_ || !llm_.loaded()) return;
    const std::string q = question_->value();
    if (q.empty()) return;
    std::string system =
        "Sei l'assistente fotografico di photoHelper. Rispondi in italiano, in modo breve e pratico, a domande su "
        "fotografia e video.";
    if (rec_.valid)
        system += "\nScena attuale:\n" + aiScenePrompt(scene_, rec_) + "Impostazioni calcolate dal motore di photoHelper:\n" +
                  aiAnswer(rec_);
    buffer_->text("");
    append("DOMANDA\n" + q + "\n\nRISPOSTA\n");
    startGeneration(llm_.chatPrompt(system, q), 400, "", false);
}

void AssistantWindow::startGeneration(const std::string& prompt, int maxTokens, const std::string& stop, bool settingsMode) {
    if (worker_.joinable()) worker_.join();
    stop_ = false;
    finished_ = false;
    pending_.clear();
    answer_.clear();
    error_.clear();
    settingsMode_ = settingsMode;
    streamed_.clear();
    streamStart_ = buffer_->length();
    startTime_ = nowSeconds();
    setBusy(true, "Il modello sta scrivendo...");
    worker_ = std::thread([this, prompt, maxTokens, stop] {
        std::string out, err;
        llm_.generate(prompt, maxTokens, stop, out, err, [this](const std::string& piece) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                pending_ += piece;
            }
            Fl::awake(onAwake, this);
            return !stop_.load();
        });
        {
            std::lock_guard<std::mutex> lock(mutex_);
            answer_ = out;
            error_ = err;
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
            self->loadModel((std::filesystem::path(miniModelDir()) / LocalLlm::miniModelFileName()).string(), false);
        }
    }
    if (!self->busy_) return;
    // Il testo in streaming si mostra senza il marcatore finale e senza gli spazi iniziali delle righe.
    if (!text.empty()) {
        self->streamed_ += text;
        std::string visible = self->streamed_;
        const size_t mark = visible.find('<');
        if (self->settingsMode_ && mark != std::string::npos) visible.erase(mark);
        std::string clean;
        bool lineStart = true;
        for (char c : visible) {
            if (lineStart && c == ' ') continue;
            clean += c;
            lineStart = c == '\n';
        }
        self->buffer_->replace(self->streamStart_, self->buffer_->length(), clean.c_str());
        self->output_->insert_position(self->buffer_->length());
        self->output_->show_insert_position();
    }
    if (!finished) return;
    if (self->worker_.joinable()) self->worker_.join();
    const double secs = nowSeconds() - self->startTime_;
    std::string report;
    if (!self->error_.empty()) report += "\n[Errore: " + self->error_ + "]\n";
    if (self->settingsMode_ && self->rec_.valid) {
        AiSettings s;
        report += "\n\nMOTORE A REGOLE\n" + aiAnswer(self->rec_);
        if (parseAiAnswer(self->answer_, s)) {
            const double diff = evOf(s.aperture, s.shutterS, s.iso) - evOf(self->rec_.aperture, self->rec_.shutterS, self->rec_.iso);
            char buf[200];
            const double shown = std::fabs(diff) < 0.05 ? 0.0 : -diff;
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
    modelPath_ = p.getString("assistente.modello", "");
    const int W = p.getInt("assistente.larghezza", 0), H = p.getInt("assistente.altezza", 0);
    if (W >= 560 && H >= 420) size(W, H);
    showPrompt_->value(p.getBool("assistente.mostra_scena", false) ? 1 : 0);
}

void AssistantWindow::storePrefs(Preferences& p) const {
    if (!modelPath_.empty()) p.set("assistente.modello", modelPath_);
    p.set("assistente.larghezza", w());
    p.set("assistente.altezza", h());
    p.set("assistente.mostra_scena", showPrompt_->value() != 0);
}

}  // namespace ph
