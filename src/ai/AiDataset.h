#pragma once
// Dataset per addestrare un modello locale sulle impostazioni di photoHelper.
//
// Scene casuali (tipo di scatto, luce ambiente, fotocamera, obiettivo, soggetto, luci) risolte dal
// motore a regole; una riga JSON per scena: {"prompt": "<scena>...", "risposta": "Diaframma ...<fine>"}.
// Usato da tools/make_dataset.cpp e da "photoHelper --genera-dataset".

#include "core/Scene.h"

#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace ph {

Scene randomAiScene(unsigned seed);
// "count" esempi come coppie (prompt completo, risposta con "<fine>").
std::vector<std::pair<std::string, std::string>> aiDatasetExamples(int count, unsigned seed);
// Una riga JSON {"prompt": ..., "risposta": ...}.
void writeAiExample(std::ostream& out, const std::string& prompt, const std::string& answer);
// Scrive "count" esempi; restituisce quanti ne ha scritti.
int writeAiDataset(int count, unsigned seed, std::ostream& out);

}  // namespace ph
