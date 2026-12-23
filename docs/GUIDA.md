# Guida d'uso di photoHelper

Questa guida spiega come si usa photoHelper, dalla prima scena allo scatto. Per la compilazione e la
struttura del codice vedi il [README](../README.md).

## Installazione

Scarica dalla [pagina delle release](https://github.com/ABregoli/AB_PhotoHelper/releases/latest)
`photoHelper-windows-x64.exe` (Windows a 64 bit) oppure `photoHelper-linux-x64` (Linux a 64 bit;
rendilo eseguibile con `chmod +x photoHelper-linux-x64`). È un file unico: non serve installarlo.
Gli aggiornamenti successivi si fanno dall'app (*Aiuto → Controlla aggiornamenti*).

## Il flusso di lavoro

1. **Prepara l'ambiente.** *File → Nuova scena da ambiente* propone una scena tipica (studio, chiesa,
   interno casa, cantina, concerto...) con la sua luce ambiente. Oppure parti da una scena vuota
   (Ctrl+N) e scegli *Tipo di scatto* e *Luce ambiente* nel pannello *Caratteristiche*.
2. **Disegna il set.** Trascina dall'elenco *Elementi* sul piano soggetti, luci, pannelli, fondali e
   oggetti di scena. Sposta gli elementi col mouse e ruotali con la rotellina. Righelli, guide e metro
   (tasto destro) aiutano a mettere le distanze giuste.
3. **Scegli l'attrezzatura.** Seleziona il punto di scatto e, nelle *Caratteristiche*, scegli
   fotocamera e obiettivo, oppure apri il catalogo (Ctrl+K). Per una luce, il pulsante *Scegli il
   modello dal catalogo luci* (o Ctrl+Maiusc+K) applica i dati di un modello reale.
4. **Regola le luci.** Senza nulla selezionato, il pannello *Caratteristiche* mostra un cursore di
   potenza per ogni luce e uno per tutte. Sul piano: Alt + rotellina o i tasti + e −. La mappa della
   luce (Ctrl+L) mostra dove la scena è più chiara o più scura.
5. **Leggi le impostazioni.** Il pannello *Impostazioni consigliate* mostra diaframma, tempo, ISO e
   bilanciamento del bianco, con l'affidabilità, le impostazioni della macchina e i consigli del
   motore. Il riquadro *Inquadratura* nell'angolo del piano mostra in tempo reale cosa vede la
   fotocamera.
6. **Controlla l'anteprima.** Ctrl+R apre l'anteprima completa: JPEG della fotocamera, RAW o i due
   affiancati, fino a 4K, con profondità di campo, mosso e rumore simulati.
7. **Dopo lo scatto.** Ctrl+I carica la foto scattata (anche RAW): photoHelper legge gli EXIF, misura
   esposizione e dominanti e propone le correzioni. *Applica le modifiche alla scena* aggiorna il set;
   il voto di gradimento da 1 a 5 entra nel tuo dataset personale.
8. **Salva** la scena (Ctrl+S) in un file `.phs` per riprenderla in seguito.

## Assistente AI locale

*Scatto → Assistente AI locale* (Ctrl+J) apre un modello linguistico che gira sul PC, senza Internet.

- **Veloce**: il modello mini (circa 7 MB) dà diaframma, tempo, ISO e bilanciamento in meno di un
  secondo; l'app lo confronta con il motore a regole.
- **Dettagliato**: carica un modello GGUF più grande (per esempio un modello instruct da 1-3 miliardi
  di parametri) per avere anche la spiegazione e fare domande libere sulla scena.

Dopo 50 foto analizzate e votate, l'app propone di riaddestrare il modello mini sulle tue foto
(*Scatto → Dataset personale e addestramento*): l'addestramento gira in background per qualche
minuto, sulla CPU. Dettagli e script per i modelli grandi in [tools/ai/README.md](../tools/ai/README.md).

## Cataloghi e libreria

- Nei cataloghi (Ctrl+K per fotocamere e obiettivi, Ctrl+Maiusc+K per luci e lampadine) i pulsanti
  *Nuova*, *Modifica*, *Duplica*, *Elimina* e *Ripristina originale* gestiscono le voci. Ogni voce ha
  una scheda dei parametri e può avere una foto tua.
- Nelle luci il menu *Produttore* filtra i modelli; un clic applica il modello alla luce selezionata o
  ne aggiunge una nuova al centro del piano.
- *Aggiorna catalogo* scarica i modelli nuovi pubblicati in questo repository. Le tue voci e le tue
  modifiche non vengono toccate.

## Scorciatoie da tastiera

| Tasto | Azione |
|---|---|
| Ctrl+N / Ctrl+O | Nuova scena / Apri scena |
| Ctrl+S / Ctrl+Maiusc+S | Salva / Salva con nome |
| Ctrl+Q | Esci |
| F9 / F10 / F11 | Mostra o nascondi Elementi / Caratteristiche / Impostazioni consigliate |
| Ctrl+L | Mappa della luce |
| Ctrl+Maiusc+I | Riquadro dell'inquadratura |
| Ctrl+Maiusc+R | Righelli e guide |
| Ctrl+0 | Reimposta la vista del piano |
| Ctrl+K | Catalogo fotocamere e obiettivi |
| Ctrl+Maiusc+K | Catalogo luci e lampadine |
| Ctrl+R | Anteprima dello scatto |
| Ctrl+I | Analizza una foto scattata |
| Ctrl+J | Assistente AI locale |

Sul piano:

| Comando | Azione |
|---|---|
| Clic / trascinamento | Seleziona / sposta (Maiusc: aggancio a 25 cm) |
| Rotellina | Ruota l'elemento selezionato (Maiusc: passi di 1°) |
| Alt + rotellina, + e − | Potenza della luce selezionata |
| Ctrl + rotellina | Zoom |
| Trascinamento su area vuota | Sposta la vista |
| Tasto destro (trascinamento) | Metro: distanza e angolo |
| Trascinamento da un righello | Nuova guida (riportala sul righello per eliminarla) |
| Canc | Elimina l'elemento selezionato |
| Doppio clic sul riquadro *Inquadratura* | Anteprima completa |

## Dove sono i tuoi file

Libreria, preferenze, dataset e modelli personali sono in `%APPDATA%\photoHelper` su Windows e in
`~/.config/photoHelper` su Linux (o nella cartella indicata dalla variabile `PHOTOHELPER_LIBRARY_DIR`).

| File | Contenuto |
|---|---|
| `library.txt` | Voci aggiunte o modificate di fotocamere, obiettivi e luci |
| `catalogo.txt` | Ultimo catalogo scaricato con *Aggiorna catalogo* |
| `preferenze.txt` | Finestra, pannelli, viste e preset ricordati (cancellalo per tornare ai valori iniziali) |
| `dataset_personale.jsonl` | Foto analizzate con il loro gradimento |
| `modelli/` | Modello mini e modello personale riaddestrato |

## Domande frequenti

**L'anteprima è lenta.** Riduci la risoluzione dell'anteprima o scegli *Elaborazione → GPU (OpenCL)*
se hai una scheda video con driver OpenCL. *Elaborazione → Informazioni sul dispositivo* dice cosa
viene usato.

**"Aggiorna catalogo" non funziona.** Serve una connessione a Internet; su Linux serve anche `curl` o
`wget`.

**I valori delle luci sono esatti?** Potenze, lux e prezzi sono indicativi, presi dalle schede dei
produttori. Se hai misurato la tua luce, modifica la sua scheda nel catalogo.
