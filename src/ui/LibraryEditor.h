#pragma once
// Scheda dei parametri per aggiungere o modificare fotocamere e obiettivi della libreria,
// con foto personalizzata (PNG, JPEG, BMP, GIF).

#include "core/Equipment.h"

namespace ph {

// Mostrano la scheda in una finestra modale; restituiscono true se l'utente ha salvato.
// La foto scelta viene copiata nella cartella della libreria.
bool editCameraDialog(Camera& camera, const char* title);
bool editLensDialog(Lens& lens, const char* title);
bool editLightDialog(LightFixture& light, const char* title);

}  // namespace ph
