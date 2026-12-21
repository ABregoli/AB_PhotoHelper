// photoHelper - assistente per le impostazioni fotografiche (C++ / FLTK)

// Prima di qualsiasi include: windows.h (incluso da alcuni header FLTK) non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/Updater.h"
#include "ui/MainWindow.h"
#include "ui/ImageCache.h"
#include "ui/Theme.h"

#include <FL/Fl.H>

#include <string>
#include <vector>

int main(int argc, char** argv) {
    Fl::lock();  // abilita Fl::awake() per il controllo aggiornamenti in background
    ph::theme::install();
    ph::images::init();
    Fl::visible_focus(0);
    ph::Updater::cleanupPreviousUpdate();

    // "photoHelper foto.jpg" (o un RAW) apre direttamente l'analisi della foto, "photoHelper scena.phs" apre la scena; "--anteprima"
    // apre l'anteprima dello scatto. Gli altri argomenti vanno a FLTK.
    std::vector<char*> fltkArgs{argv[0]};
    std::string photo;
    bool preview = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--anteprima") preview = true;
        else if (!a.empty() && a[0] != '-' && (i == 1 || std::string(argv[i - 1]).rfind("-", 0) != 0)) photo = a;
        else fltkArgs.push_back(argv[i]);
    }
    fltkArgs.push_back(nullptr);

    ph::MainWindow win(1400, 880);
    win.loadExampleScene();
    win.markSaved();  // la scena di esempio iniziale non conta come modifica
    win.loadPreferences();
    win.show(static_cast<int>(fltkArgs.size()) - 1, fltkArgs.data());
    const bool sceneFile = photo.size() > 4 && (photo.compare(photo.size() - 4, 4, ".phs") == 0 ||
                                                 photo.compare(photo.size() - 4, 4, ".PHS") == 0);
    if (sceneFile) {
        win.openScene(photo);
        if (preview) win.openPreviewWindow();
    } else if (!photo.empty()) win.openPhoto(photo);
    else if (preview) win.openPreviewWindow();

    // Controllo silenzioso degli aggiornamenti qualche secondo dopo l'avvio.
    Fl::add_timeout(3.0, [](void* w) { static_cast<ph::MainWindow*>(w)->checkForUpdates(true); }, &win);
    return Fl::run();
}
