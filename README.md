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
- **Righelli e guide** (menu *Visualizza*, Ctrl+Maiusc+R): righelli in metri sul bordo del piano, con
  tacche che si adattano allo zoom. Trascinando da un righello si inserisce una guida (orizzontale dal
  righello in alto, verticale da quello a sinistra); gli elementi si agganciano alle guide, che si
  spostano trascinandole e si eliminano riportandole sul righello. Le guide sono salvate nella scena.
  Con il tasto destro si usa il **metro**: distanza e angolo tra due punti o tra due elementi.
- **Mappa della luce** (menu *Visualizza*, Ctrl+L): EV su tutto il piano, calcolato pixel per pixel.
- **Elaborazione su GPU** (menu *Elaborazione*): Automatica, Solo CPU o GPU (OpenCL). OpenCL viene
  caricato a runtime dai driver della scheda video: se manca, l'app usa la CPU senza errori.
  CPU e GPU eseguono lo stesso codice (`src/ai/ComputeKernels.cl.h`). Sulla GPU gira anche il ray
  tracing dell'**anteprima dello scatto** (`src/ai/ShotKernel.cl`: geometria, manichini, ombre e luci,
  un pixel per thread della scheda video); sfocato, mosso e rumore restano sulla CPU, in parallelo.
  In *Automatica* l'anteprima usa la GPU se è una vera scheda video, in *GPU (OpenCL)* sempre; sotto
  l'immagine è indicato dove è stata calcolata e in quanto tempo.
- **Catalogo luci e lampadine** (Attrezzatura, Ctrl+Maiusc+K): illuminatori, flash, ring light, tubi
  fluorescenti, lampadine e strisce LED di una ventina di produttori (Godox, Aputure, Nanlite, Neewer,
  Profoto, Elinchrom, Philips, Osram, Ledvance, IKEA...), filtrabili per produttore. Un clic applica il
  modello alla luce selezionata (tipo, lux a 1 m o numero guida, temperatura colore) o la aggiunge al piano;
  si possono aggiungere e modificare fonti luminose con la loro scheda e foto.
- **Catalogo aggiornabile**: *Aggiorna catalogo* scarica da questo repository `catalog/catalogo.txt` con
  fotocamere, obiettivi e luci nuove o corrette; le voci personalizzate e le modifiche restano.
  `photoHelper --esporta-catalogo catalogo.txt` rigenera il file dalle voci di serie.
- **Inquadratura sul piano**: un riquadro nell'angolo del piano mostra un'anteprima leggera di ciò che
  inquadra la fotocamera con le impostazioni consigliate, aggiornata mentre sposti gli elementi
  (Visualizza → Anteprima dell'inquadratura; doppio clic per l'anteprima completa).
- **Potenza delle luci**: senza selezione, nel pannello *Caratteristiche* c'è un cursore per ogni luce e
  uno per regolarle tutte insieme; sul piano Alt+rotellina o i tasti + e - cambiano la potenza della luce
  selezionata, indicata anche nella sua etichetta. I fasci di luce si sommano e sfumano tra loro e le
  etichette si dispongono in modo da non coprirsi.
- **Assistente AI locale** (menu *Scatto*, Ctrl+J): un modello linguistico eseguito sul PC con
  [llama.cpp](https://github.com/ggml-org/llama.cpp), incluso nell'eseguibile (nessuna DLL, nessun
  servizio in rete). Il **modello mini** (`models/photohelper-mini.gguf`, circa 7 MB) è stato
  addestrato da zero su 50.000 scene risolte dal motore a regole: legge la scena e risponde con
  diaframma, tempo, ISO, bilanciamento e messa a fuoco, e l'app confronta la risposta con il motore.
  Si può caricare qualunque modello GGUF: con un modello instruct (o uno messo a punto con
  `tools/ai/finetune_lora.py`) funziona anche la *Domanda libera*, con la scena come contesto.
  Due **preset**, ognuno con il suo modello: *Veloce* (modello mini, solo le impostazioni in meno di
  un secondo) e *Dettagliato* (modello grande: impostazioni più una spiegazione su luci, alternative
  e rischi; senza modello grande mostra l'analisi completa del motore a regole).
- **Dataset personale e addestramento**: ogni foto analizzata (EXIF, correzioni dell'analisi e il tuo
  **gradimento** da 1 a 5) entra in un dataset personale; dopo 50 foto nuove l'app propone di
  riaddestrare il modello mini, in background dentro l'app (llama.cpp, pochi minuti). Le foto gradite
  insegnano le impostazioni usate, le altre quelle corrette. Il dataset si esporta anche per mettere
  a punto un modello grande sulla GPU. Menu *Scatto → Dataset personale e addestramento*.
  Dataset e script di addestramento in [`tools/ai`](tools/ai/README.md)
  (`photoHelper --genera-dataset dataset.jsonl 50000`).

![Assistente AI locale](docs/assistente.png)
- **Libreria modificabile**: nel catalogo si aggiungono, duplicano, modificano ed eliminano fotocamere e
  obiettivi con una scheda dei parametri (sensore, ISO, stabilizzazione, tempi, focale, apertura,
  prezzo...) e una foto personalizzata (PNG, JPEG, BMP, GIF). Le modifiche sono salvate in
  `library.txt` nella cartella utente (`%APPDATA%\photoHelper` su Windows, `~/.config/photoHelper` su
  Linux) e le voci di serie modificate si possono ripristinare.
- **Luci commerciali**: neon / tubo fluorescente (4000 K, con la tipica dominante verde), lampadina a
  incandescenza (2700 K), lampadina LED (3000 K) e striscia LED. Le lampadine nude illuminano in tutte le
  direzioni; temperatura colore regolabile da 2000 a 8000 K. I valori di luce sono quelli realistici
  di una lampada di casa (molto più bassi di una luce fotografica). Il motore avvisa dello
  **sfarfallio** di neon e LED con tempi più rapidi di 1/100 s, della dominante verde dei neon e della
  resa cromatica (CRI) inferiore.
- **Oggetti di scena** (categoria nell'elenco): **leggio per spartiti** (altezza regolabile, con
  spartito) e **oggetto personalizzato** (parallelepipedo o cilindro, larghezza, profondità, altezza e
  colore scelti nel pannello Caratteristiche). Compaiono sul piano, nell'anteprima 3D e nel file della
  scena.
- **Ambienti** (menu *File → Nuova scena da ambiente* o pannello Caratteristiche): studio, campo al sole
  e al tramonto, bosco, spiaggia, chiesa, interno casa di giorno e di sera, cantina, ufficio, palestra,
  teatro, concerto, matrimonio, città di notte. Ogni ambiente imposta luce ambiente e temperatura colore
  e prepara una scena tipica.
- **Anteprima dello scatto** (menu *Scatto*, Ctrl+R): la scena vista dal punto di scatto, con le
  impostazioni consigliate o scelte a mano. Si vede il **JPEG della fotocamera** (curva, saturazione,
  riduzione rumore, nitidezza, alte luci tagliate), il **RAW** con sviluppo neutro (circa 1 stop in più
  nelle alte luci, esposizione e bianco correggibili dopo lo scatto) oppure i due affiancati con un
  divisore trascinabile. Simula profondità di campo, mosso, rumore ISO e dominanti di colore.
  Risoluzione fino a 4K (3840 px, predefinita Full HD 1920 px, oppure quella della finestra con
  antialiasing 2x), zoom al 100% con doppio clic, salvataggio dell'immagine alla risoluzione scelta;
  cambiando bilanciamento o sviluppo del RAW l'immagine si aggiorna senza rifare il rendering.
  Le persone sono manichini senza volto modellati con superfici morbide (capelli, collo, spalle,
  braccia, mani, abiti), con ombre morbide portate dalle luci e occlusione ambientale; il resto della
  scena (fondali, pannelli, luci) è semplificato: non è un rendering fotorealistico.
- **Analisi di una foto scattata** (menu *Scatto*, Ctrl+I, oppure `photoHelper foto.jpg`): carica un
  JPEG, PNG, BMP o un RAW (CR2, CR3, NEF, ARW, DNG, ORF, RW2, RAF, PEF...; del RAW si analizza
  l'anteprima JPEG incorporata), legge gli EXIF e misura esposizione, alte luci e ombre bruciate,
  contrasto, dominante di colore, nitidezza e rumore. Propone le impostazioni per lo scatto successivo e
  le modifiche all'attrezzatura (potenza o distanza della luce principale, riflettori, diffusori,
  bilanciamento del bianco). *Applica le modifiche alla scena* aggiorna il piano; *Simula con le
  impostazioni della foto* rifà l'anteprima con diaframma, tempo e ISO letti dagli EXIF.
- **Salvataggio/apertura** delle scene (`.phs`, Ctrl+S / Ctrl+Maiusc+S, oppure `photoHelper scena.phs`). Il titolo della finestra mostra `*`
  se ci sono modifiche non salvate e, prima di chiudere o di sostituire la scena, photoHelper chiede se
  salvarle (Salva / Non salvare / Annulla).
- **Preferenze ricordate** tra un avvio e l'altro: posizione e dimensione della finestra, pannelli
  visibili/nascosti e ancorati/a scomparsa, righelli, mappa della luce, elaborazione CPU/GPU e, per
  l'anteprima, vista, risoluzione, zoom e dimensione della finestra. Sono salvate alla chiusura in
  `preferenze.txt` nella stessa cartella della libreria; per tornare ai valori iniziali basta
  cancellare il file.

![Mappa della luce](docs/mappa-luce.png)
![Catalogo](docs/catalogo.png)
![Anteprima dello scatto: RAW e JPEG affiancati](docs/anteprima.png)
![Analisi di una foto scattata](docs/analisi.png)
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

È deterministico e spiegabile: non è un modello linguistico. Accanto c'è l'**assistente AI locale**
(llama.cpp), un vero modello neurale addestrato sulle risposte di questo motore: vedi
[`tools/ai/README.md`](tools/ai/README.md).

## Compilazione

Requisiti: CMake ≥ 3.16, compilatore C++17, FLTK 1.3.x (o 1.4.x), git (alla configurazione CMake
scarica llama.cpp alla versione fissata in `PHOTOHELPER_LLAMA_TAG`; `-DPHOTOHELPER_LLAMA=OFF` per
compilare senza l'assistente AI locale).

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
   `photoHelper-linux-x64`, `photoHelper-windows-x64.exe` e il modello `photohelper-mini.gguf`: le copie
   già installate la proporranno come aggiornamento.

> L'aggiornamento automatico legge `https://api.github.com/repos/ABregoli/AB_PhotoHelper/releases/latest`
> senza credenziali, quindi funziona solo se il repository (o almeno le release) è **pubblico**.
> Il repository si cambia con `-DPHOTOHELPER_UPDATE_REPO=utente/repo`.

## Struttura

```
src/core/     Equipment (database e libreria), Scene (modello e salvataggio), Locations (ambienti),
              ShotRender (anteprima RAW/JPEG), PhotoAnalysis (EXIF e analisi foto), Updater
src/ai/       SettingsEngine (motore a regole), ComputeBackend e kernel OpenCL, LocalLlm (llama.cpp),
              AiPrompt e AiDataset (testo della scena e dataset per il modello locale)
src/ui/       MainWindow, DockPanel, PalettePanel, SceneCanvas, PropertiesPanel, ResultsPanel,
              EquipmentCatalog, LibraryEditor, ImageCache, ShotPreviewWindow, AssistantWindow
tests/        test del motore senza dipendenze esterne
tools/        generatore del dataset; tools/ai: addestramento del modello mini e fine-tuning LoRA
models/       photohelper-mini.gguf (modello AI locale)
```
