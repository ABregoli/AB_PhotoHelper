#include "PersonalTrainingWindow.h"

#include "Theme.h"
#include "ai/LocalLlm.h"
#include "ai/LocalTrainer.h"
#include "core/Equipment.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Progress.H>
#include <FL/Fl_Spinner.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace ph {

namespace {

double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string settingsShort(const AiSettings& s) {
    return SettingsEngine::formatAperture(s.aperture) + "  " + SettingsEngine::formatShutter(s.shutterS) + "  ISO " +
           std::to_string(s.iso);
}

std::string minutesText(double seconds) {
    char buf[48];
    if (seconds < 90) std::snprintf(buf, sizeof buf, "%.0f s", seconds);
    else std::snprintf(buf, sizeof buf, "%.1f min", seconds / 60.0);
    return buf;
}

const int kColumns[] = {220, 120, 60, 190, 190, 0};

}  // namespace

std::string PersonalTrainingWindow::personalModelPath() {
    return EquipmentDatabase::libraryDir() + "/modelli/photohelper-mini-personale.gguf";
}

PersonalTrainingWindow::PersonalTrainingWindow(PersonalDataset& dataset)
    : Fl_Double_Window(820, 600, "Dataset personale e addestramento"), dataset_(dataset) {
    color(theme::panelBg());
    summary_ = new Fl_Box(12, 10, w() - 24, 48);
    summary_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    summary_->labelsize(13);

    list_ = new Fl_Hold_Browser(12, 62, w() - 24, 300);
    list_->column_widths(kColumns);
    list_->column_char('\t');
    list_->textsize(12);
    list_->callback(cb, this);

    auto* rl = new Fl_Box(12, 370, 170, 26, "Gradimento della foto");
    rl->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    rl->labelsize(12);
    rating_ = new Fl_Choice(182, 370, 200, 26);
    rating_->textsize(12);
    rating_->add("Non valutata|1 - Da rifare|2 - Scarsa|3 - Discreta|4 - Buona|5 - Ottima");
    rating_->callback(cb, this);
    removeBtn_ = new Fl_Button(392, 370, 170, 26, "Togli dal dataset");
    removeBtn_->labelsize(12);
    removeBtn_->callback(cb, this);

    auto* note = new Fl_Box(12, 404, w() - 24, 50);
    note->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    note->labelsize(11);
    note->labelcolor(theme::mutedText());
    note->label("Il modello mini (7 MB) si riaddestra qui, in background sulla CPU: con llama.cpp bastano pochi "
                "minuti e puoi continuare a lavorare. Si parte sempre dal modello mini originale, con tutte le tue foto "
                "più scene del motore a regole, così il modello non dimentica il resto. Un modello grande si mette a "
                "punto sulla GPU con «Esporta per il modello grande» e tools/ai/finetune_lora.py.");

    threshold_ = new Fl_Spinner(300, 460, 70, 28, "Proponi l'addestramento ogni ");
    threshold_->labelsize(12);
    threshold_->textsize(12);
    threshold_->minimum(5);
    threshold_->maximum(1000);
    threshold_->step(5);
    threshold_->value(50);
    threshold_->callback(cb, this);
    auto* tl = new Fl_Box(374, 460, 120, 28, "foto nuove");
    tl->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    tl->labelsize(12);

    trainBtn_ = new Fl_Button(12, 498, 250, 32, "Addestra ora il modello mini");
    trainBtn_->color(theme::accent());
    trainBtn_->labelcolor(FL_WHITE);
    trainBtn_->labelsize(13);
    trainBtn_->callback(cb, this);
    stopBtn_ = new Fl_Button(270, 498, 90, 32, "Ferma");
    stopBtn_->labelsize(12);
    stopBtn_->deactivate();
    stopBtn_->callback(cb, this);
    exportBtn_ = new Fl_Button(w() - 12 - 260, 498, 260, 32, "Esporta per il modello grande (GPU)...");
    exportBtn_->labelsize(12);
    exportBtn_->callback(cb, this);

    progress_ = new Fl_Progress(12, 538, w() - 24, 20);
    progress_->minimum(0);
    progress_->maximum(1);
    progress_->value(0);
    progress_->selection_color(theme::accent());
    progress_->labelsize(11);
    status_ = new Fl_Box(12, 562, w() - 24, 30);
    status_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
    status_->labelsize(12);
    status_->labelcolor(theme::mutedText());
    if (!localTrainingAvailable()) {
        trainBtn_->deactivate();
        status_->label("Questa versione è stata compilata senza llama.cpp: l'addestramento non è disponibile.");
    }
    end();
    resizable(list_);
    size_range(700, 520);
}

PersonalTrainingWindow::~PersonalTrainingWindow() {
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
}

void PersonalTrainingWindow::open() {
    refresh();
    show();
}

int PersonalTrainingWindow::threshold() const { return static_cast<int>(threshold_->value()); }

void PersonalTrainingWindow::setThreshold(int n) { threshold_->value(std::clamp(n, 5, 1000)); }

void PersonalTrainingWindow::refresh() {
    const int keep = list_->value();
    list_->clear();
    rowIds_.clear();
    list_->add("@b@.Foto\t@b@.Aggiunta\t@b@.Voto\t@b@.Scattata con\t@b@.Il modello impara");
    rowIds_.emplace_back();
    for (const auto& e : dataset_.examples()) {
        std::string row = "@." + e.photo + "\t@." + e.date + "\t" + (e.rating ? std::to_string(e.rating) + "/5" : "-") +
                          "\t" + settingsShort(e.shot) + "\t";
        row += PersonalDataset::usable(e) ? settingsShort(PersonalDataset::target(e)) +
                                                (PersonalDataset::copies(e) > 1
                                                     ? " (x" + std::to_string(PersonalDataset::copies(e)) + ")"
                                                     : std::string())
                                          : std::string("non usata");
        if (!e.trained && PersonalDataset::usable(e)) row = "@C4" + row;  // nuove in blu
        list_->add(row.c_str());
        rowIds_.push_back(e.id);
    }
    if (keep > 1 && keep <= list_->size()) list_->value(keep);
    char buf[400];
    const std::string model = personalModelPath();
    std::error_code ec;
    const bool hasModel = std::filesystem::is_regular_file(model, ec);
    std::snprintf(buf, sizeof buf,
                  "%d foto nel dataset, %d usate per l'addestramento, %d nuove dall'ultimo addestramento (in blu).\n%s",
                  static_cast<int>(dataset_.examples().size()), dataset_.usableCount(), dataset_.untrainedCount(),
                  hasModel ? ("Modello personale: " + model).c_str()
                           : "Il modello personale non è ancora stato addestrato.");
    summary_->copy_label(buf);
    selectionChanged();
    if (!training_ && localTrainingAvailable()) {
        if (dataset_.usableCount() > 0) trainBtn_->activate();
        else trainBtn_->deactivate();
    }
    redraw();
}

void PersonalTrainingWindow::selectionChanged() {
    const int row = list_->value();
    const PersonalExample* e =
        row > 1 && row <= static_cast<int>(rowIds_.size()) ? dataset_.find(rowIds_[row - 1]) : nullptr;
    if (e) {
        rating_->value(e->rating);
        rating_->activate();
        removeBtn_->activate();
    } else {
        rating_->value(0);
        rating_->deactivate();
        removeBtn_->deactivate();
    }
}

bool PersonalTrainingWindow::startTraining() {
    if (training_ || !localTrainingAvailable()) return false;
    const std::string base = LocalLlm::defaultModelPath();
    if (base.empty()) {
        fl_alert("Manca il modello mini (photohelper-mini.gguf).\nScaricalo dall'assistente AI locale (Ctrl+J), poi riprova.");
        return false;
    }
    int personal = 0;
    for (const auto& e : dataset_.examples()) personal += PersonalDataset::copies(e);
    if (personal == 0) {
        status_->label("Nessuna foto utilizzabile: analizza qualche foto con gli EXIF.");
        return false;
    }
    // Scene del motore a regole insieme alle foto: tre per ogni esempio personale (minimo 200).
    const int replay = std::clamp(3 * personal, 200, 1500);
    std::vector<std::string> texts = dataset_.trainingTexts(replay, static_cast<unsigned>(dataset_.examples().size()) * 7919u + 17u);
    trainedSnapshot_.clear();
    for (const auto& e : dataset_.examples()) trainedSnapshot_.emplace_back(e.id, e.rating);

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(personalModelPath()).parent_path(), ec);
    const std::string tmpOut = personalModelPath() + ".nuovo";
    training_ = true;
    finished_ = false;
    ok_ = false;
    cancel_ = false;
    fraction_ = 0;
    epoch_ = 0;
    epochs_ = 3;
    evalLoss_ = -1;
    error_.clear();
    startTime_ = nowSeconds();
    trainBtn_->deactivate();
    stopBtn_->activate();
    progress_->value(0);
    char buf[160];
    std::snprintf(buf, sizeof buf, "Addestramento in corso: %d esempi tuoi e %d scene del motore...", personal, replay);
    status_->copy_label(buf);
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([this, base, texts = std::move(texts), tmpOut] {
        TrainOptions opt;
        opt.epochs = 3;
        opt.learningRate = 1e-4f;
        std::string err;
        const bool ok = trainLocalModel(base, texts, tmpOut, opt, [this](const TrainProgress& p) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                fraction_ = p.fraction;
                loss_ = p.loss;
                evalLoss_ = p.evalLoss;
                epoch_ = p.epoch;
                epochs_ = p.epochs;
            }
            Fl::awake(onAwake, this);
            return !cancel_.load();
        }, err);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            finished_ = true;
            ok_ = ok;
            error_ = err;
        }
        Fl::awake(onAwake, this);
    });
    return true;
}

void PersonalTrainingWindow::onAwake(void* data) {
    auto* self = static_cast<PersonalTrainingWindow*>(data);
    double fraction, loss, evalLoss;
    int epoch, epochs;
    bool finished, ok;
    std::string error;
    {
        std::lock_guard<std::mutex> lock(self->mutex_);
        fraction = self->fraction_;
        loss = self->loss_;
        evalLoss = self->evalLoss_;
        epoch = self->epoch_;
        epochs = self->epochs_;
        finished = self->finished_;
        ok = self->ok_;
        error = self->error_;
        self->finished_ = false;
    }
    const double elapsed = nowSeconds() - self->startTime_;
    if (!finished) {
        if (!self->training_) return;
        self->progress_->value(static_cast<float>(fraction));
        char label[32];
        std::snprintf(label, sizeof label, "%.0f%%", fraction * 100);
        self->progress_->copy_label(label);
        char buf[200];
        const double eta = fraction > 0.02 ? elapsed * (1 - fraction) / fraction : -1;
        std::snprintf(buf, sizeof buf, "Epoca %d di %d · perdita %.3f%s · trascorsi %s%s", epoch + 1, epochs, loss,
                      evalLoss >= 0 ? (" (validazione " + std::to_string(evalLoss).substr(0, 5) + ")").c_str() : "",
                      minutesText(elapsed).c_str(),
                      eta >= 0 ? (", mancano circa " + minutesText(eta)).c_str() : "");
        self->status_->copy_label(buf);
        return;
    }
    if (self->worker_.joinable()) self->worker_.join();
    self->training_ = false;
    self->stopBtn_->deactivate();
    const std::string tmpOut = personalModelPath() + ".nuovo";
    if (!ok) {
        std::remove(tmpOut.c_str());
        self->progress_->value(0);
        self->progress_->label("");
        self->status_->copy_label(("Addestramento non riuscito: " + error + ".").c_str());
        self->refresh();
        return;
    }
    // Il modello in uso va rilasciato prima di sostituire il file (su Windows è aperto in memoria).
    if (self->onReleaseModel) self->onReleaseModel();
    std::error_code ec;
    const std::string target = personalModelPath();
    std::filesystem::remove(target, ec);
    std::filesystem::rename(tmpOut, target, ec);
    std::string finalPath = target;
    if (ec) finalPath = tmpOut;  // file bloccato: si usa quello nuovo con il suo nome
    self->dataset_.markTrained(self->trainedSnapshot_);
    self->dataset_.save();
    self->progress_->value(1);
    self->progress_->label("100%");
    self->status_->copy_label(("Fatto in " + minutesText(elapsed) +
                               ". Il preset veloce dell'assistente ora usa il modello personale.")
                                  .c_str());
    self->refresh();
    if (self->onTrained) self->onTrained(finalPath);
}

void PersonalTrainingWindow::exportForLargeModel() {
    int personal = 0;
    for (const auto& e : dataset_.examples()) personal += PersonalDataset::copies(e);
    if (personal == 0) {
        fl_message("Nessuna foto utilizzabile nel dataset personale.");
        return;
    }
    Fl_Native_File_Chooser fc;
    fc.title("Esporta il dataset per il modello grande");
    fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
    fc.filter("Dataset JSONL\t*.jsonl");
    fc.preset_file("dataset_personale_lora.jsonl");
    fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM);
    if (fc.show() != 0) return;
    std::string path = fc.filename();
    if (path.size() < 6 || path.substr(path.size() - 6) != ".jsonl") path += ".jsonl";
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        fl_alert("Impossibile scrivere %s", path.c_str());
        return;
    }
    fl_cursor(FL_CURSOR_WAIT);
    const int n = dataset_.exportJsonl(out, std::clamp(3 * personal, 500, 5000), 4242);
    fl_cursor(FL_CURSOR_DEFAULT);
    fl_message("Esportati %d esempi in\n%s\n\nPer mettere a punto un modello grande sulla GPU (vedi tools/ai/README.md):\n\n"
               "python tools/ai/finetune_lora.py \"%s\" --base Qwen/Qwen2.5-0.5B-Instruct --out photohelper-qwen\n\n"
               "poi converti in GGUF con il nome photohelper-... e caricalo nel preset dettagliato.",
               n, path.c_str(), path.c_str());
}

void PersonalTrainingWindow::cb(Fl_Widget* w, void* data) {
    auto* self = static_cast<PersonalTrainingWindow*>(data);
    if (w == self->list_) {
        self->selectionChanged();
    } else if (w == self->rating_ || w == self->removeBtn_) {
        const int row = self->list_->value();
        if (row <= 1 || row > static_cast<int>(self->rowIds_.size())) return;
        const std::string id = self->rowIds_[row - 1];
        if (w == self->rating_) {
            self->dataset_.setRating(id, self->rating_->value());
        } else {
            if (fl_choice("Togliere la foto dal dataset personale?", "Annulla", "Togli", nullptr) != 1) return;
            self->dataset_.remove(id);
        }
        self->dataset_.save();
        self->refresh();
        if (self->onDatasetEdited) self->onDatasetEdited();
    } else if (w == self->threshold_) {
        if (self->onSettingsChanged) self->onSettingsChanged();
    } else if (w == self->trainBtn_) {
        self->startTraining();
    } else if (w == self->stopBtn_) {
        self->cancel_ = true;
        self->stopBtn_->deactivate();
        self->status_->label("Interruzione alla fine dell'epoca in corso...");
    } else if (w == self->exportBtn_) {
        self->exportForLargeModel();
    }
}

}  // namespace ph
