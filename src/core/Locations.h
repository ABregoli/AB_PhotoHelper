#pragma once
// Ambienti predefiniti (campo, chiesa, interno casa, cantina, studio...): luce ambiente tipica,
// temperatura colore e una disposizione di partenza di soggetti, luci e punto di scatto.

#include "Scene.h"

#include <string>
#include <vector>

namespace ph {

struct LocationElement {
    ElementKind kind;
    double x, y;
    double powerPct;  // 0 = valore predefinito
    int colorTempK;   // 0 = valore predefinito
    bool aimAtSubject;
};

struct LocationPreset {
    const char* id;
    const char* label;
    const char* description;
    double ambientLux;
    int ambientK;
    ShootGoal goal;
    bool tripod;
    std::vector<LocationElement> elements;
};

const std::vector<LocationPreset>& locationPresets();
const LocationPreset* findLocation(const std::string& id);

// Imposta solo la luce ambiente della scena (gli elementi restano).
void applyLocationLight(Scene& scene, const LocationPreset& preset);
// Sostituisce la scena con l'ambiente completo di elementi.
void loadLocation(Scene& scene, const LocationPreset& preset);

}  // namespace ph
