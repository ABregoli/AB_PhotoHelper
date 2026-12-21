#pragma once
// Testo della scena per il modello linguistico locale (llama.cpp) e formato della sua risposta.
//
// Lo stesso testo serve per creare il dataset di addestramento (tools/make_dataset.cpp, risposte
// prese dal motore a regole) e per interrogare il modello nell'app: così il modello vede sempre
// scene descritte nello stesso modo in cui è stato addestrato.

#include "ai/SettingsEngine.h"
#include "core/Scene.h"

#include <string>

namespace ph {

// Descrizione compatta della scena: tipo di scatto, luce ambiente, capacità di fotocamera e
// obiettivo (in numeri, senza marche), soggetto, luci e misure ricavate (luce sul soggetto, EV).
// "analysis" è il risultato del motore a regole: se ne usano solo le misure, mai le impostazioni.
std::string aiScenePrompt(const Scene& scene, const Recommendation& analysis);

// Risposta attesa dal modello, per esempio:
//   Diaframma f/4 | Tempo 1/125 | ISO 400 | Bianco 5100 K
//   Modo: M · Fuoco: AF-C · Misurazione: spot
//   Nota: ...
std::string aiAnswer(const Recommendation& rec);

// Impostazioni lette dalla risposta del modello (false se la prima riga non è nel formato atteso).
struct AiSettings {
    double aperture = 0;
    double shutterS = 0;
    int iso = 0;
    int whiteBalanceK = 0;
};
bool parseAiAnswer(const std::string& text, AiSettings& out);

// Prompt completo nel formato di chat usato in addestramento (marcatori fissi, niente template).
std::string aiChatPrompt(const std::string& scenePrompt);
extern const char* const kAiAnswerEnd;  // fine della risposta

}  // namespace ph
