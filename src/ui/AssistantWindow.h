#pragma once
// Finestra "Assistente AI locale": interroga un modello GGUF con llama.cpp, sul PC, senza Internet.
//
//  - "Chiedi le impostazioni per questa scena": la scena viene descritta come nel dataset di
//    addestramento (AiPrompt) e il modello risponde con diaframma, tempo, ISO e bilanciamento;
//    la risposta è confrontata con il motore a regole.
//  - "Domanda libera" (solo con modelli che hanno un template di chat, per esempio un modello
//    instruct o quello messo a punto con tools/ai/finetune_lora.py): la scena e il consiglio del
//    motore fanno da contesto.
// Il calcolo gira in un thread: la finestra resta usabile e il testo compare man mano.

#include "ai/LocalLlm.h"
#include "ai/SettingsEngine.h"
#include "core/Preferences.h"
#include "core/Scene.h"

#include <FL/Fl_Double_Window.H>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

class Fl_Box;
class Fl_Button;
class Fl_Check_Button;
class Fl_Input;
class Fl_Text_Buffer;
class Fl_Text_Display;

namespace ph {

class AssistantWindow : public Fl_Double_Window {
public:
    explicit AssistantWindow(const Scene& scene);
    ~AssistantWindow() override;

    void open(const Recommendation& rec);
    void sceneChanged(const Recommendation& rec) { rec_ = rec; }
    void applyPrefs(const Preferences& prefs);
    void storePrefs(Preferences& prefs) const;

    // Carica un modello (usata anche all'avvio della finestra con il modello mini, se presente).
    bool loadModel(const std::string& path, bool quiet);
    // Domanda sulle impostazioni della scena attuale (pubblica per i test dell'interfaccia).
    void askSettings();

    void resize(int x, int y, int w, int h) override;

private:
    void updateModelInfo();
    void setBusy(bool busy, const char* status);
    void startGeneration(const std::string& prompt, int maxTokens, const std::string& stop, bool settingsMode);
    void askQuestion();
    void downloadMini();
    void append(const std::string& text);
    void layout();

    static void buttonCb(Fl_Widget*, void* self);
    static void onAwake(void* self);

    const Scene& scene_;
    Recommendation rec_;
    LocalLlm llm_;
    std::string modelPath_;

    Fl_Box* modelInfo_;
    Fl_Button* loadBtn_;
    Fl_Button* downloadBtn_;
    Fl_Button* askBtn_;
    Fl_Input* question_;
    Fl_Button* questionBtn_;
    Fl_Button* stopBtn_;
    Fl_Check_Button* showPrompt_;
    Fl_Text_Display* output_;
    Fl_Text_Buffer* buffer_;
    Fl_Box* status_;

    // Comunicazione con il thread di calcolo.
    std::thread worker_;
    std::mutex mutex_;
    std::string pending_;          // testo prodotto, non ancora mostrato
    bool finished_ = false;        // il thread ha terminato
    std::string answer_, error_;   // risultato finale
    bool settingsMode_ = false;
    std::string streamed_;         // testo ricevuto dal modello in questa risposta
    int streamStart_ = 0;          // dove inizia la risposta nel testo mostrato
    bool busy_ = false;
    double startTime_ = 0;
    std::atomic<bool> stop_{false};
    std::string downloadError_;
    bool downloadDone_ = false, downloading_ = false;
};

}  // namespace ph
