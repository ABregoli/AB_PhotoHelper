#pragma once
// Finestra "Assistente AI locale": interroga modelli GGUF con llama.cpp, sul PC, senza Internet.
//
// Due preset, ognuno con il suo modello (entrambi restano caricati, si passa dall'uno all'altro
// senza attese):
//  - Veloce: il modello mini di photoHelper. Legge la scena (AiPrompt) e risponde in un attimo con
//    diaframma, tempo, ISO, bilanciamento e messa a fuoco, confrontati con il motore a regole.
//  - Dettagliato: un modello più grande (messo a punto con tools/ai/finetune_lora.py, o un modello
//    instruct qualsiasi). Dà le impostazioni e poi spiega il perché, le alternative, le luci e i
//    rischi. Senza modello grande mostra l'analisi completa del motore a regole.
// "Domanda libera" usa il modello del preset scelto, se ha un template di chat.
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
#include <vector>

class Fl_Box;
class Fl_Button;
class Fl_Check_Button;
class Fl_Choice;
class Fl_Input;
class Fl_Text_Buffer;
class Fl_Text_Display;

namespace ph {

class AssistantWindow : public Fl_Double_Window {
public:
    enum Preset { Fast = 0, Detailed = 1 };

    explicit AssistantWindow(const Scene& scene);
    ~AssistantWindow() override;

    void open(const Recommendation& rec);
    void sceneChanged(const Recommendation& rec) { rec_ = rec; }
    void applyPrefs(const Preferences& prefs);
    void storePrefs(Preferences& prefs) const;

    // Carica un modello nel preset indicato.
    bool loadModel(Preset preset, const std::string& path, bool quiet);
    void setPreset(Preset p);
    // Rilascia il modello del preset (false se sta rispondendo).
    bool releaseModel(Preset p);
    bool busy() const { return busy_; }
    Preset preset() const { return preset_; }
    // Domanda sulle impostazioni della scena attuale con il preset scelto.
    void askSettings();

    void resize(int x, int y, int w, int h) override;

private:
    // Una richiesta al modello; una risposta può essere fatta di più richieste in sequenza.
    struct Job {
        LocalLlm* llm;
        std::string header;   // titolo mostrato prima della risposta
        std::string prompt;
        int maxTokens;
        std::string stop;     // testo che chiude la risposta (non mostrato)
        bool settings;        // risposta nel formato delle impostazioni (da confrontare col motore)
    };

    LocalLlm& llm(Preset p) { return p == Fast ? fast_ : detailed_; }
    const LocalLlm& llm(Preset p) const { return p == Fast ? fast_ : detailed_; }
    void updateModelInfo();
    void setBusy(bool busy, const char* status);
    void run(std::vector<Job> jobs);
    void askQuestion();
    void downloadMini();
    void append(const std::string& text);
    void showEngineDetails();
    void layout();

    static void buttonCb(Fl_Widget*, void* self);
    static void onAwake(void* self);

    const Scene& scene_;
    Recommendation rec_;
    LocalLlm fast_, detailed_;
    std::string modelPath_[2];
    Preset preset_ = Fast;

    Fl_Choice* presetChoice_;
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
    std::string settingsAnswer_;   // risposta nel formato delle impostazioni (se c'era)
    std::string error_;
    bool hadSettingsJob_ = false;
    bool busy_ = false;
    double startTime_ = 0;
    std::atomic<bool> stop_{false};
    bool lineStart_ = true;        // per togliere gli spazi a inizio riga del testo in streaming
    std::string downloadError_;
    bool downloadDone_ = false, downloading_ = false;
};

}  // namespace ph
