#pragma once
// Riquadro sul piano con un'anteprima leggera di ciò che inquadra la fotocamera.
//
// Usa lo stesso renderer dell'anteprima dello scatto (ShotRender, GPU se disponibile) a bassa
// risoluzione, in un thread separato e con un piccolo ritardo dopo l'ultima modifica, così
// trascinare gli elementi resta fluido. Si può ridurre alla sola barra del titolo, cambiare di
// dimensione (piccolo, medio, grande) e aprire con un doppio clic l'anteprima completa.

#include "ai/SettingsEngine.h"
#include "core/Scene.h"

#include <FL/Fl_Widget.H>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ph {

class CameraPreviewBox : public Fl_Widget {
public:
    CameraPreviewBox(int x, int y);
    ~CameraPreviewBox() override;

    // Da chiamare a ogni modifica della scena: il calcolo parte poco dopo l'ultima.
    void request(const Scene& scene, const Recommendation& rec);

    bool collapsed() const { return collapsed_; }
    void setCollapsed(bool c);
    int sizeLevel() const { return sizeLevel_; }  // 0 piccolo, 1 medio, 2 grande
    void setSizeLevel(int level);
    // Dimensione del riquadro per lo stato attuale (la posizione la decide la finestra).
    int boxWidth() const;
    int boxHeight() const;

    std::function<void()> onOpenPreview;   // doppio clic sull'immagine
    std::function<void()> onLayoutChange;  // il riquadro ha cambiato dimensione

    void draw() override;
    int handle(int event) override;

private:
    void startRender();
    static void timerCb(void* self);
    static void onAwake(void* self);
    int imageW() const;
    int imageH() const;

    bool collapsed_ = false;
    int sizeLevel_ = 1;
    double aspect_ = 1.5;

    // Ultima richiesta (scena copiata: il calcolo avviene in un altro thread).
    Scene pendingScene_;
    Recommendation pendingRec_;
    bool hasPending_ = false;

    std::thread worker_;
    std::mutex mutex_;
    bool busy_ = false;
    bool resultReady_ = false;
    std::vector<uint8_t> result_;
    int resultW_ = 0, resultH_ = 0;
    double resultSeconds_ = 0;
    std::string resultBackend_;

    std::vector<uint8_t> image_;
    int imgW_ = 0, imgH_ = 0;
    std::string caption_;   // impostazioni usate
    std::string message_;   // al posto dell'immagine (manca il punto di scatto...)
    std::string timing_;
};

}  // namespace ph
