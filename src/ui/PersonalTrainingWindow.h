#pragma once
// Finestra "Dataset personale e addestramento" (menu Scatto).
//
// Elenca le foto analizzate con il loro gradimento e le impostazioni che il modello imparerà,
// permette di cambiare il voto o togliere una foto, e riaddestra il modello mini in background
// (llama.cpp sulla CPU, qualche minuto) partendo ogni volta dal modello mini originale. Esporta
// anche il dataset in JSONL per mettere a punto un modello grande sulla GPU (tools/ai/finetune_lora.py).

#include "ai/PersonalDataset.h"

#include <FL/Fl_Double_Window.H>

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class Fl_Box;
class Fl_Button;
class Fl_Choice;
class Fl_Hold_Browser;
class Fl_Progress;
class Fl_Spinner;

namespace ph {

class PersonalTrainingWindow : public Fl_Double_Window {
public:
    explicit PersonalTrainingWindow(PersonalDataset& dataset);
    ~PersonalTrainingWindow() override;

    void open();
    void refresh();                 // da chiamare quando il dataset cambia
    bool startTraining();           // false se non si può (già in corso, nessun esempio, modello mancante)
    bool training() const { return training_; }

    int threshold() const;          // foto nuove dopo cui proporre l'addestramento
    void setThreshold(int n);
    // Percorso del modello personale (libreria/modelli/photohelper-mini-personale.gguf).
    static std::string personalModelPath();

    // Chiamata nel thread dell'interfaccia quando un addestramento finisce bene.
    std::function<void(const std::string& modelPath)> onTrained;
    // Chiamata prima di sostituire il file del modello personale: chi lo usa lo deve rilasciare.
    std::function<void()> onReleaseModel;
    // Chiamata quando l'utente cambia un voto o toglie una foto da qui.
    std::function<void()> onDatasetEdited;
    // Chiamata quando cambia la soglia (per salvarla nelle preferenze).
    std::function<void()> onSettingsChanged;

private:
    void selectionChanged();
    void exportForLargeModel();
    static void cb(Fl_Widget*, void* self);
    static void onAwake(void* self);

    PersonalDataset& dataset_;
    Fl_Box* summary_;
    Fl_Hold_Browser* list_;
    Fl_Choice* rating_;
    Fl_Button* removeBtn_;
    Fl_Spinner* threshold_;
    Fl_Button* trainBtn_;
    Fl_Button* stopBtn_;
    Fl_Button* exportBtn_;
    Fl_Progress* progress_;
    Fl_Box* status_;
    std::vector<std::string> rowIds_;

    std::thread worker_;
    std::mutex mutex_;
    std::atomic<bool> cancel_{false};
    bool training_ = false;
    bool finished_ = false, ok_ = false;
    double fraction_ = 0, loss_ = 0, evalLoss_ = -1, startTime_ = 0;
    int epoch_ = 0, epochs_ = 0;
    std::string error_;
    std::vector<std::pair<std::string, int>> trainedSnapshot_;  // id e voto degli esempi addestrati
};

}  // namespace ph
