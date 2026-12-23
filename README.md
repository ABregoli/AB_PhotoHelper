# photoHelper (AB_PhotoHelper)

[![Build](https://github.com/ABregoli/AB_PhotoHelper/actions/workflows/build.yml/badge.svg)](https://github.com/ABregoli/AB_PhotoHelper/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/ABregoli/AB_PhotoHelper?include_prereleases)](https://github.com/ABregoli/AB_PhotoHelper/releases/latest)

Applicazione desktop in **C++17 / FLTK** che aiuta il fotografo a scegliere le impostazioni della
fotocamera. Si disegna il set visto dall'alto (luci, schermi, fondali, soggetti, oggetti di scena e
punto di scatto) e photoHelper calcola diaframma, tempo, ISO, bilanciamento del bianco e le altre
impostazioni consigliate. Mostra in anteprima la foto che ne risulterebbe e analizza le foto già
scattate. Funziona tutto sul PC, anche senza Internet.

![photoHelper](docs/screenshot.png)

- **Scarica**: [ultima release](https://github.com/ABregoli/AB_PhotoHelper/releases/latest)
  (`photoHelper-windows-x64.exe` per Windows, `photoHelper-linux-x64` per Linux; un solo file, niente
  installazione).
- **Guida d'uso**: [docs/GUIDA.md](docs/GUIDA.md), con il flusso di lavoro passo per passo e tutte le
  scorciatoie da tastiera.
- **Assistente AI locale**: [tools/ai/README.md](tools/ai/README.md).
- **Catalogo online dell'attrezzatura**: [catalog/README.md](catalog/README.md).

## Funzionalità

### Il piano di lavoro

- **Piano in metri** con griglia, righelli e guide. Gli elementi si aggiungono trascinandoli
  dall'elenco a sinistra o con doppio clic, si spostano col mouse (Maiusc = aggancio a 25 cm), si
  ruotano con la rotellina (Maiusc = passi di 1°) e si eliminano con Canc. Ctrl + rotellina fa lo zoom,
  trascinando su un'area vuota si sposta la vista.
- **Elementi**: pannello LED, softbox, ombrello, flash, ring light, finestra, neon, lampadina a
  incandescenza, lampadina LED, striscia LED; schermo/monitor, diffusore, riflettore, bandiera nera;
  fondale e green screen; persona, gruppo, prodotto; leggio per spartiti e oggetto personalizzato
  (parallelepipedo o cilindro con misure e colore); punto di scatto (fotocamera + obiettivo, con il
  campo inquadrato disegnato sul piano).
- **Fasci di luce** che si attenuano con la distanza e si sommano tra loro; le etichette si dispongono
  in modo da non coprirsi e quelle delle luci mostrano la potenza.
- **Riquadro dell'inquadratura**: nell'angolo del piano un'anteprima leggera di ciò che vede la
  fotocamera con le impostazioni consigliate, aggiornata mentre sposti gli elementi. Si riduce con un
  clic sulla barra, cambia dimensione col quadratino, doppio clic apre l'anteprima completa.
- **Potenza delle luci**: senza selezione, il pannello *Caratteristiche* ha un cursore per ogni luce e
  uno per regolarle tutte insieme; sul piano Alt + rotellina o i tasti + e − regolano la luce selezionata.
- **Mappa della luce** (Ctrl+L): EV su tutto il piano, calcolato pixel per pixel.
- **Righelli e guide** (Ctrl+Maiusc+R): trascinando da un righello si crea una guida, gli elementi vi
  si agganciano; col tasto destro si usa il **metro** (distanza e angolo tra due punti o elementi).
- **Ambienti** (*File → Nuova scena da ambiente*): studio, campo al sole e al tramonto, bosco,
  spiaggia, chiesa, interno casa di giorno e di sera, cantina, ufficio, palestra, teatro, concerto,
  matrimonio, città di notte. Ognuno imposta luce ambiente e temperatura colore e prepara una scena
  tipica.
- **Pannelli ancorabili**: Elementi, Caratteristiche e Impostazioni consigliate possono essere
  *Ancorati* (sempre aperti), *Auto* (una linguetta che si apre al passaggio del mouse) o chiusi e
  riaperti dal menu *Visualizza* (F9, F10, F11).

![Inquadratura sul piano](docs/inquadratura.png) ![Mappa della luce](docs/mappa-luce.png)

### Attrezzatura e cataloghi

- **Fotocamere e obiettivi** (Ctrl+K): 20 fotocamere economiche tra le più diffuse (Canon, Nikon,
  Sony, Fujifilm, Panasonic, OM System) e 38 obiettivi compatibili, con scheda e prezzo indicativo. Un
  clic monta la scelta sul punto di scatto, disegnato in proporzione ai dati reali.
- **Luci e lampadine** (Ctrl+Maiusc+K): oltre 50 modelli di una ventina di produttori (Godox, Neewer,
  Aputure, Nanlite, Elgato, Profoto, Elinchrom, Yongnuo, Canon, Nikon, Sony, Philips, Osram, Ledvance,
  IKEA...), filtrabili per produttore: pannelli LED, COB con softbox o ombrello, flash, ring light,
  neon, lampadine e strisce LED. Un clic applica il modello alla luce selezionata (tipo, lux a 1 m o
  numero guida, temperatura colore) oppure lo aggiunge al piano. Nelle *Caratteristiche* di una luce c'è
  il pulsante *Scegli il modello dal catalogo luci*.
- **Libreria modificabile**: fotocamere, obiettivi e luci si aggiungono, duplicano, modificano ed
  eliminano con una scheda dei parametri e una foto personalizzata (PNG, JPEG, BMP, GIF). Le voci di
  serie modificate si possono ripristinare.
- **Catalogo aggiornabile**: il pulsante *Aggiorna catalogo* (o *Attrezzatura → Aggiorna il catalogo
  da Internet*) scarica [`catalog/catalogo.txt`](catalog/catalogo.txt) da questo repository con modelli
  nuovi o corretti, senza installare una nuova versione. Le voci personalizzate e le modifiche restano.
- **Luci commerciali**: neon (con la tipica dominante verde), incandescenza, LED; il motore avvisa
  dello **sfarfallio** con tempi più rapidi di 1/100 s e della resa cromatica (CRI) inferiore.

![Catalogo delle luci](docs/catalogo-luci.png)

### Scatto e analisi

- **Anteprima dello scatto** (Ctrl+R): la scena vista dal punto di scatto, come **JPEG della
  fotocamera**, come **RAW** con sviluppo neutro o affiancati con un divisore trascinabile. Simula
  profondità di campo, mosso, rumore ISO e dominanti di colore, fino a 4K. Le persone sono manichini
  senza volto con ombre morbide e occlusione ambientale. Non è un rendering fotorealistico.
- **Analisi di una foto scattata** (Ctrl+I, oppure `photoHelper foto.jpg`): JPEG, PNG, BMP o RAW (CR2,
  CR3, NEF, ARW, DNG, ORF, RW2, RAF, PEF... tramite l'anteprima incorporata). Legge gli EXIF, misura
  esposizione, alte luci e ombre bruciate, contrasto, dominante, nitidezza e rumore, e propone
  impostazioni e modifiche all'attrezzatura da applicare alla scena con un clic.
- **Gradimento**: a ogni foto analizzata si dà un voto da 1 a 5, che entra nel dataset personale.

![Anteprima dello scatto: RAW e JPEG affiancati](docs/anteprima.png)
![Analisi di una foto scattata](docs/analisi.png)

### Intelligenza artificiale

- **Motore a regole** (pannello *Impostazioni consigliate*): fisica della luce, sistema esperto e
  ottimizzazione su tutte le combinazioni diaframma/tempo/ISO. Deterministico e spiegabile.
- **Assistente AI locale** (Ctrl+J): un modello linguistico eseguito sul PC con
  [llama.cpp](https://github.com/ggml-org/llama.cpp), incluso nell'eseguibile. Due preset: *Veloce*
  (modello mini da 7 MB, solo le impostazioni, in meno di un secondo) e *Dettagliato* (un modello GGUF
  più grande, con la spiegazione). Si può caricare qualunque modello GGUF.
- **Dataset personale e addestramento** (*Scatto → Dataset personale e addestramento*): dopo 50 foto
  nuove l'app propone di riaddestrare il modello mini dentro l'app, in pochi minuti. Le foto gradite
  insegnano le impostazioni usate, le altre quelle corrette.
- **Elaborazione su GPU** (menu *Elaborazione*): Automatica, Solo CPU o GPU (OpenCL, caricato dai driver
  a runtime). Sulla GPU girano la mappa della luce e il ray tracing dell'anteprima; senza OpenCL l'app
  usa la CPU senza errori.

![Assistente AI locale](docs/assistente.png)

### Applicazione

- **Scene** `.phs` (Ctrl+S, Ctrl+Maiusc+S, oppure `photoHelper scena.phs`). Prima di chiudere o di
  sostituire una scena modificata, photoHelper chiede se salvarla.
- **Preferenze ricordate**: finestra, pannelli, righelli, mappa della luce, riquadro dell'inquadratura,
  elaborazione CPU/GPU, impostazioni dell'anteprima e dell'assistente.
- **Aggiornamento dall'applicazione** (*Aiuto → Controlla aggiornamenti*, e controllo silenzioso
  all'avvio): scarica l'eseguibile della nuova release da GitHub, lo sostituisce e riavvia.

## Il motore AI

`src/ai/SettingsEngine.cpp` combina:

1. **Modello fisico della luce**: illuminamento sul soggetto con la legge dell'inverso del quadrato,
   orientamento delle luci, lato del soggetto visto dalla fotocamera (le luci dietro diventano luci di
   contorno), attenuazione di diffusori e bandiere, luce rimbalzata dai riflettori, luce ambiente,
   numero guida per i flash.
2. **Sistema esperto**: tempo di sicurezza a mano libera (focale equivalente e stabilizzazione), tempo
   per congelare il movimento, profondità di campo richiesta, limite di diffrazione dal pixel pitch,
   soglia di rumore ISO, sincro flash, regola dei 180° per il video, sfarfallio delle luci commerciali,
   obiettivo dello scatto (ritratto, prodotto, paesaggio, sport, evento, notturna, video).
3. **Ottimizzazione**: ogni regola è un termine di una funzione di costo; il motore valuta tutte le
   combinazioni a 1/3 di stop disponibili per fotocamera e obiettivo e sceglie la migliore, con
   alternative, affidabilità e consigli.

L'**assistente AI locale** è un vero modello neurale addestrato sulle risposte di questo motore: vedi
[`tools/ai/README.md`](tools/ai/README.md).

## Compilazione

Requisiti: CMake ≥ 3.16, compilatore C++17, FLTK 1.3.x (o 1.4.x), git. Alla configurazione CMake
scarica llama.cpp alla versione fissata in `PHOTOHELPER_LLAMA_TAG`; con `-DPHOTOHELPER_LLAMA=OFF` si
compila senza l'assistente AI locale.

### Linux

```bash
sudo apt install cmake g++ libfltk1.3-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build          # test
./build/photoHelper
```

Eseguibile portabile con FLTK statico: `-DPHOTOHELPER_STATIC_FLTK=ON` (servono anche
`libxcursor-dev libxfixes-dev libxft-dev libxinerama-dev`).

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

### Opzioni CMake

| Opzione | Predefinito | Effetto |
|---|---|---|
| `PHOTOHELPER_LLAMA` | `ON` | Include l'assistente AI locale (llama.cpp) |
| `PHOTOHELPER_LLAMA_TAG` | `b13581` | Versione di llama.cpp scaricata |
| `PHOTOHELPER_STATIC_FLTK` | `OFF` | FLTK statico per un eseguibile Linux portabile |
| `PHOTOHELPER_BUILD_TESTS` | `ON` | Compila i test |
| `PHOTOHELPER_UPDATE_REPO` | `ABregoli/AB_PhotoHelper` | Repository per gli aggiornamenti e il catalogo online |

### Riga di comando

```
photoHelper [scena.phs | foto.jpg]                     apre una scena o analizza una foto
photoHelper --genera-dataset dataset.jsonl [n] [seme]  dataset per addestrare il modello locale
photoHelper --esporta-catalogo catalogo.txt            scrive le voci di serie nel formato del catalogo
```

## Rilasciare una nuova versione

1. Aggiornare `project(photoHelper VERSION x.y.z)` in `CMakeLists.txt` (facoltativo: la CI usa il tag).
2. Dal sito GitHub *Releases → Draft a new release*, con tag `v1.1.0`, e *Publish release*
   (oppure `git tag v1.1.0 && git push origin v1.1.0`).
3. La GitHub Action compila Linux e Windows (MinGW e MSVC), esegue i test e allega alla release
   `photoHelper-linux-x64`, `photoHelper-windows-x64.exe` e `photohelper-mini.gguf`: le copie già
   installate la proporranno come aggiornamento.

> L'aggiornamento legge `https://api.github.com/repos/ABregoli/AB_PhotoHelper/releases/latest` senza
> credenziali, quindi funziona solo se il repository è **pubblico**. Per aggiornare solo il catalogo
> dell'attrezzatura basta modificare [`catalog/catalogo.txt`](catalog/README.md) su `main`.

## Struttura

```
src/core/     Equipment (fotocamere, obiettivi, luci, libreria e catalogo online), Scene, Locations,
              ShotRender (anteprima RAW/JPEG), PhotoAnalysis (EXIF e analisi), Updater
src/ai/       SettingsEngine (motore a regole), ComputeBackend e kernel OpenCL, LocalLlm (llama.cpp),
              AiPrompt, AiDataset, PersonalDataset e LocalTrainer (dataset e addestramento)
src/ui/       MainWindow, DockPanel, PalettePanel, SceneCanvas, CameraPreviewBox, PropertiesPanel,
              ResultsPanel, EquipmentCatalog, LibraryEditor, ImageCache, ShotPreviewWindow,
              AssistantWindow, PersonalTrainingWindow, Theme e Icons
tests/        test del motore e del modello dati, senza dipendenze esterne
tools/ai/     addestramento del modello mini e fine-tuning LoRA
models/       photohelper-mini.gguf (modello AI locale)
catalog/      catalogo.txt, scaricato dall'app con "Aggiorna catalogo"
docs/         guida d'uso e immagini
```
