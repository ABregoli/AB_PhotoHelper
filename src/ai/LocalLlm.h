#pragma once
// Modello linguistico locale eseguito con llama.cpp (file GGUF).
//
// Due usi:
//   - modello photoHelper (mini, addestrato sul dataset del motore, o uno più grande messo a punto
//     con tools/ai/finetune_lora.py): riceve la scena nel formato di AiPrompt e risponde con le
//     impostazioni;
//   - un qualunque modello "instruct" con template di chat: risponde a domande libere, con la scena
//     e il consiglio del motore come contesto.
// Se photoHelper è compilato senza llama.cpp (PHOTOHELPER_LLAMA=OFF) available() è false.

#include <functional>
#include <memory>
#include <string>

namespace ph {

class LocalLlm {
public:
    LocalLlm();
    ~LocalLlm();
    LocalLlm(const LocalLlm&) = delete;
    LocalLlm& operator=(const LocalLlm&) = delete;

    static bool available();  // compilato con llama.cpp

    bool load(const std::string& path, std::string& error);
    void unload();
    bool loaded() const;
    const std::string& path() const { return path_; }
    std::string description() const;  // nome, architettura e dimensione
    bool isPhotoHelperModel() const;   // addestrato sul formato della scena di photoHelper
    bool hasChatTemplate() const;      // può rispondere a domande libere

    // Prompt di chat (template del modello) con un messaggio di sistema e la domanda.
    std::string chatPrompt(const std::string& system, const std::string& user) const;

    // Generazione greedy. onPiece riceve il testo man mano (restituisce false per fermarsi);
    // si ferma anche alla fine del modello o quando compare stopText.
    bool generate(const std::string& prompt, int maxTokens, const std::string& stopText, std::string& out,
                  std::string& error, const std::function<bool(const std::string&)>& onPiece = {});

    // Percorsi in cui cercare il modello mini se l'utente non ne ha scelto uno.
    static std::string defaultModelPath();  // vuoto se non trovato
    static const char* miniModelFileName() { return "photohelper-mini.gguf"; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string path_;
};

}  // namespace ph
