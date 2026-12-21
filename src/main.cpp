// photoHelper - assistente per le impostazioni fotografiche (C++ / FLTK)

#include "core/Updater.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <FL/Fl.H>

int main(int argc, char** argv) {
    Fl::lock();  // abilita Fl::awake() per il controllo aggiornamenti in background
    ph::theme::install();
    Fl::visible_focus(0);
    ph::Updater::cleanupPreviousUpdate();

    ph::MainWindow win(1400, 880);
    win.loadExampleScene();
    win.show(argc, argv);

    // Controllo silenzioso degli aggiornamenti qualche secondo dopo l'avvio.
    Fl::add_timeout(3.0, [](void* w) { static_cast<ph::MainWindow*>(w)->checkForUpdates(true); }, &win);
    return Fl::run();
}
