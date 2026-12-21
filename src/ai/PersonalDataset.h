#pragma once
// Dataset personale: le foto analizzate dall'utente, per riaddestrare il modello locale.
//
// Ogni foto analizzata (scheda "Analizza una foto scattata") diventa un esempio: la scena descritta
// come la vede il modello, le impostazioni lette dagli EXIF, quelle corrette dall'analisi e il
// gradimento dell'utente (1-5 stelle, 0 = non valutata). La risposta che il modello deve imparare:
//   - foto gradita (4-5): le impostazioni usate davvero, ripetute 2-3 volte per pesare di più;
//   - non valutata o media (0, 3): le impostazioni corrette dall'analisi;
//   - non gradita (1-2): le impostazioni corrette, se l'analisi ne propone; altrimenti l'esempio
//     resta nel dataset ma non si usa (si sa che è sbagliato, non come correggerlo).
// File: libreria/dataset_personale.jsonl, una riga JSON per foto.

#include "ai/AiPrompt.h"
#include "ai/SettingsEngine.h"
#include "core/PhotoAnalysis.h"
#include "core/Scene.h"

#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace ph {

struct PersonalExample {
    std::string id;           // nome del file + EXIF: la stessa foto non si aggiunge due volte
    std::string photo;        // nome del file
    std::string date;         // quando è stata aggiunta (AAAA-MM-GG HH:MM)
    std::string scenePrompt;  // aiScenePrompt della scena al momento dell'analisi
    std::string answerRest;   // righe della risposta dopo le impostazioni (fuoco, scatto, nota)
    AiSettings shot;          // impostazioni della foto (EXIF; bianco = consigliato)
    AiSettings corrected;     // impostazioni corrette dall'analisi
    int rating = 0;           // 0 = non valutata, 1..5
    bool trained = false;     // già usata nell'ultimo addestramento
};

class PersonalDataset {
public:
    static std::string defaultPath();
    // Esempio da una foto analizzata; "ok" false se mancano gli EXIF o la scena non è valutabile.
    static PersonalExample fromAnalysis(const std::string& photoPath, const PhotoAnalysis& analysis, const Scene& scene,
                                        const Recommendation& rec, bool& ok, std::string& why);

    bool load(const std::string& path);
    bool save() const;
    const std::string& path() const { return path_; }
    const std::vector<PersonalExample>& examples() const { return examples_; }

    // Aggiunge o aggiorna (stesso id); un esempio aggiornato torna "da addestrare". Restituisce l'indice.
    int upsert(PersonalExample e);
    bool setRating(const std::string& id, int rating);
    bool remove(const std::string& id);
    const PersonalExample* find(const std::string& id) const;

    int untrainedCount() const;   // esempi aggiunti o cambiati dopo l'ultimo addestramento
    int usableCount() const;      // esempi che entrano nell'addestramento
    void markAllTrained();
    // Segna come addestrati gli esempi della lista (id, voto) rimasti uguali.
    void markTrained(const std::vector<std::pair<std::string, int>>& snapshot);

    static bool usable(const PersonalExample& e);
    static int copies(const PersonalExample& e);
    static AiSettings target(const PersonalExample& e);
    static std::string targetAnswer(const PersonalExample& e);  // con "<fine>"

    // Testi completi (prompt + risposta) per trainLocalModel: gli esempi personali con le loro copie
    // più "replay" scene del motore a regole, perché il modello non dimentichi il resto.
    std::vector<std::string> trainingTexts(int replay, unsigned seed) const;
    // Stessi esempi in JSONL per tools/ai/finetune_lora.py (modello grande sulla GPU).
    int exportJsonl(std::ostream& out, int replay, unsigned seed) const;

private:
    std::string path_;
    std::vector<PersonalExample> examples_;
};

}  // namespace ph
