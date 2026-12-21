# photoHelper (AB_PhotoHelper)

Applicazione desktop in **C++17 / FLTK** che aiuta il fotografo a scegliere le impostazioni della fotocamera.
Si disegna il set visto dall'alto (luci, schermi, fondali, soggetti e punto di scatto) e il motore AI calcola
diaframma, tempo, ISO, bilanciamento del bianco e le altre impostazioni consigliate.

![photoHelper](docs/screenshot.png)

## Funzionalità

- **Piano di lavoro** con griglia in metri: gli elementi si aggiungono trascinandoli (drag and drop)
  dall'elenco a sinistra, oppure con doppio clic.
  - clic per selezionare, trascinamento per spostare (Maiusc = aggancio a 25 cm)
  - rotellina per ruotare l'elemento selezionato (Maiusc = passi di 1°)
  - Ctrl + rotellina per lo zoom, trascinamento su area vuota per spostare la vista
  - Canc per eliminare
- **Elementi**: pannello LED, softbox, ombrello, flash, ring light, finestra, schermo/monitor, pannello
  diffusore, pannello riflettente, bandiera nera, fondale, green screen, persona, gruppo, prodotto,
  punto di scatto (fotocamera + obiettivo, con il campo inquadrato disegnato sul piano).
- **Pannello Caratteristiche** a destra: proprietà modificabili e scheda tecnica dell'elemento selezionato.
- **Pannelli ancorabili**: ogni pannello (Elementi, Caratteristiche, Impostazioni consigliate) può essere
  *Ancorato* (sempre aperto) oppure *Auto* (si riduce a una linguetta e si apre al passaggio del mouse),
  oppure chiuso con × e riaperto dal menu **Visualizza** (F9, F10, F11).
- **Database attrezzatura**: 20 fotocamere economiche tra le più diffuse (Canon, Nikon, Sony, Fujifilm,
  Panasonic, OM System) e 38 obiettivi compatibili (kit, fissi luminosi, tele economici).
  I valori sono indicativi, in `src/core/Equipment.cpp`.
- **Immagini dell'attrezzatura**: ogni elemento dell'elenco ha la sua icona; il pannello Caratteristiche
  mostra la fotocamera con l'obiettivo montato, disegnata in proporzione ai dati reali (reflex o
  mirrorless, lunghezza e diametro dell'obiettivo da focale e apertura).
- **Catalogo illustrato** (menu *Attrezzatura*, Ctrl+K): schede di tutte le fotocamere e degli obiettivi
  compatibili con dati e prezzo; un clic monta la scelta sul punto di scatto.
- **Grafica curata**: pulsanti e campi arrotondati, intestazioni sfumate, oggetti sul piano con ombre,
  sfumature e fasci di luce che si attenuano con la distanza, sfondo "da studio".
- **Mappa della luce** (menu *Visualizza*, Ctrl+L): EV su tutto il piano, calcolato pixel per pixel.
- **Elaborazione su GPU** (menu *Elaborazione*): Automatica, Solo CPU o GPU (OpenCL). OpenCL viene
  caricato a runtime dai driver della scheda video: se manca, l'app usa la CPU senza errori.
  CPU e GPU eseguono lo stesso codice (`src/ai/ComputeKernels.cl.h`).
- **Salvataggio/apertura** delle scene (`.phs`).

![Mappa della luce](docs/mappa-luce.png)
![Catalogo](docs/catalogo.png)
- **Aggiornamento dall'applicazione**: menu *Aiuto → Controlla aggiornamenti* (e controllo silenzioso
  all'avvio). Scarica l'eseguibile della nuova release da GitHub e lo sostituisce, poi riavvia.

## Il motore AI

`src/ai/SettingsEngine.cpp` combina:

1. **Modello fisico della luce**: illuminamento sul soggetto con la legge dell'inverso del quadrato,
   orientamento delle luci, lato del soggetto visto dalla fotocamera (le luci dietro diventano luci di
   contorno), attenuazione di diffusori e bandiere, luce rimbalzata dai pannelli riflettenti, luce ambiente;
   numero guida per i flash.
2. **Sistema esperto**: tempo di sicurezza a mano libera (focale equivalente e stabilizzazione), tempo per
   congelare il movimento, profondità di campo richiesta dal soggetto, limite di diffrazione dal pixel pitch,
   soglia di rumore ISO della fotocamera, sincro flash, regola dei 180° per il video, obiettivo dello scatto
   (ritratto, prodotto, paesaggio, sport, evento, notturna, video).
3. **Ottimizzazione**: ogni regola è un termine di una funzione di costo; il motore valuta tutte le
   combinazioni diaframma/tempo/ISO a 1/3 di stop disponibili per fotocamera e obiettivo e sceglie la
   migliore, con alternative, affidabilità e consigli (filtri ND, luci miste, focale per il ritratto...).

È deterministico e spiegabile; l'interfaccia `SettingsEngine::compute(const Scene&)` permette di
sostituirlo in futuro con un modello appreso.

## Compilazione

Requisiti: CMake ≥ 3.16, compilatore C++17, FLTK 1.3.x (o 1.4.x).

### Linux

```bash
sudo apt install cmake g++ libfltk1.3-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build          # test del motore
./build/photoHelper
```

Eseguibile portabile con FLTK statico: aggiungere `-DPHOTOHELPER_STATIC_FLTK=ON`
(servono anche `libxcursor-dev libxfixes-dev libxft-dev libxinerama-dev`).

### Windows

Da Linux con MinGW-w64 (come fa la CI), ottenendo un `.exe` unico senza DLL:

```bash
sudo apt install mingw-w64
./scripts/build-fltk-mingw.sh deps/fltk-mingw
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake \
      -DFLTK_DIR=$PWD/deps/fltk-mingw/CMake -DFLTK_MINGW_PREFIX=$PWD/deps/fltk-mingw
cmake --build build-win -j
```

Direttamente su Windows con MSYS2 (UCRT64): `pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,fltk}` e poi
gli stessi comandi della sezione Linux. Con Visual Studio: `vcpkg install fltk` e
`cmake -B build -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake`.

## Rilasciare una nuova versione

1. Aggiornare `project(photoHelper VERSION x.y.z)` in `CMakeLists.txt` (facoltativo: la CI usa il tag).
2. `git tag v1.1.0 && git push origin v1.1.0`, oppure dal sito GitHub *Releases → Draft a new release*
   con tag `v1.1.0` e *Publish release*
3. La GitHub Action compila Linux e Windows, esegue i test e pubblica la release con
   `photoHelper-linux-x64` e `photoHelper-windows-x64.exe`: le copie già installate la proporranno
   come aggiornamento.

> L'aggiornamento automatico legge `https://api.github.com/repos/ABregoli/AB_PhotoHelper/releases/latest`
> senza credenziali, quindi funziona solo se il repository (o almeno le release) è **pubblico**.
> Il repository si cambia con `-DPHOTOHELPER_UPDATE_REPO=utente/repo`.

## Struttura

```
src/core/     Equipment (database), Scene (modello e salvataggio), Updater (aggiornamenti)
src/ai/       SettingsEngine (motore AI)
src/ui/       MainWindow, DockPanel, PalettePanel, SceneCanvas, PropertiesPanel, ResultsPanel
tests/        test del motore senza dipendenze esterne
```
