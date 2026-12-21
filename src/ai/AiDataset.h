#pragma once
// Dataset per addestrare un modello locale sulle impostazioni di photoHelper.
//
// Scene casuali (tipo di scatto, luce ambiente, fotocamera, obiettivo, soggetto, luci) risolte dal
// motore a regole; una riga JSON per scena: {"prompt": "<scena>...", "risposta": "Diaframma ...<fine>"}.
// Usato da tools/make_dataset.cpp e da "photoHelper --genera-dataset".

#include "core/Scene.h"

#include <ostream>

namespace ph {

Scene randomAiScene(unsigned seed);
// Scrive "count" esempi; restituisce quanti ne ha scritti.
int writeAiDataset(int count, unsigned seed, std::ostream& out);

}  // namespace ph
