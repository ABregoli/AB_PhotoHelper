#pragma once
// Addestramento (fine-tuning) di un modello GGUF piccolo dentro l'app, con llama.cpp (ggml-opt).
//
// Pensato per il modello mini di photoHelper (circa 7 milioni di parametri): il modello quantizzato
// viene riconvertito in F32, addestrato con AdamW sui testi dati (prompt + risposta + "<fine>") e
// salvato di nuovo in Q8_0. Sulla CPU bastano uno o due minuti per qualche centinaio di esempi.
// I modelli grandi (miliardi di parametri) si mettono a punto con tools/ai/finetune_lora.py sulla GPU.

#include <functional>
#include <string>
#include <vector>

namespace ph {

struct TrainOptions {
    int epochs = 3;
    float learningRate = 5e-5f;
    int context = 256;       // token per esempio di addestramento
    int threads = 0;         // 0 = metà dei core
    bool quantize = true;    // salva in Q8_0 (altrimenti F32)
};

struct TrainProgress {
    int epoch = 0, epochs = 0;
    double fraction = 0;     // 0..1 sull'intero addestramento
    double loss = 0;         // perdita media dell'epoca in corso
    double evalLoss = -1;    // perdita sulla parte di validazione (ultima epoca conclusa)
};

// Restituisce false con il motivo in "error". "progress" viene chiamata dal thread che addestra;
// se restituisce false l'addestramento si ferma alla fine dell'epoca e nulla viene salvato.
bool trainLocalModel(const std::string& baseModel, const std::vector<std::string>& texts,
                     const std::string& outModel, const TrainOptions& options,
                     const std::function<bool(const TrainProgress&)>& progress, std::string& error);

// Vero se l'eseguibile è stato compilato con llama.cpp.
bool localTrainingAvailable();

}  // namespace ph
