# Modello AI locale (llama.cpp)

photoHelper ha due "motori":

- **Motore a regole** (`src/ai/SettingsEngine.cpp`): fisica dell'esposizione, profondità di campo,
  mosso, rumore e una funzione di costo che prova tutte le combinazioni. È quello che compila il
  pannello *Impostazioni consigliate*.
- **Modello linguistico locale** (menu *Scatto → Assistente AI locale*, Ctrl+J): un modello GGUF
  eseguito con [llama.cpp](https://github.com/ggml-org/llama.cpp), incluso nell'eseguibile. Gira sul
  PC, senza Internet. La sua risposta è confrontata con il motore a regole.

## Preset veloce e dettagliato

L'assistente ha due preset, scelti in alto nella finestra; ognuno ricorda il proprio modello
(`assistente.modello_veloce` e `assistente.modello_dettagliato` in `preferenze.txt`).

- **Veloce**: il modello mini. Solo le impostazioni, in meno di un secondo, confrontate con il
  motore a regole.
- **Dettagliato**: un modello grande con template di chat (per esempio quello messo a punto qui
  sotto). Prima le impostazioni, poi una spiegazione: perché quei valori, come regolare le luci, due
  alternative con pro e contro e i rischi (mosso, rumore, profondità di campo, dominanti). Se non è
  caricato nessun modello grande mostra l'analisi completa del motore a regole. Anche la *Domanda
  libera* usa il modello del preset scelto.

## Dataset personale dalle tue foto

Ogni foto caricata in *Scatto → Analizza una foto scattata* entra in un dataset personale
(`dataset_personale.jsonl` nella cartella della libreria): la scena com'è sul piano, le impostazioni
lette dagli EXIF e quelle corrette dall'analisi. Accanto al referto c'è il **gradimento** (da 1 a 5):

- foto gradita (4-5): il modello impara le impostazioni che hai usato, con più peso (2-3 copie);
- non valutata o discreta (0, 3): impara le impostazioni corrette dall'analisi;
- non gradita (1-2): impara le impostazioni corrette, se l'analisi ne propone; altrimenti la foto
  resta nel dataset ma non viene usata.

Quando le foto nuove arrivano alla soglia (50, modificabile) l'app propone di riaddestrare il
modello mini. L'addestramento gira **dentro l'app** con llama.cpp, in background sulla CPU (pochi
minuti: il modello è piccolo, la GPU non serve) e riparte sempre dal modello mini originale con tutte
le foto più scene del motore a regole, così il modello non dimentica il resto. Il risultato è
`modelli/photohelper-mini-personale.gguf` e diventa il modello del preset veloce. Tutto si gestisce
da *Scatto → Dataset personale e addestramento*: elenco delle foto, voto, rimozione, addestramento.

Per un modello grande sulla GPU, *Esporta per il modello grande* scrive lo stesso dataset (con scene
del motore) in JSONL, da usare con `finetune_lora.py` come sotto.

## Modello mini (incluso)

`models/photohelper-mini.gguf` è un piccolo Llama (circa 6,7 milioni di parametri) addestrato da zero
su 50.000 scene risolte dal motore a regole. Conosce solo il formato della scena di photoHelper:
risponde con diaframma, tempo, ISO, bilanciamento, messa a fuoco e un consiglio. Non risponde a
domande libere. Su 400 scene mai viste: risposta sempre nel formato giusto, impostazioni identiche al
motore nel 48% dei casi, esposizione entro mezzo stop nell'86%, errore medio 0,34 EV. Risponde in
meno di mezzo secondo sulla CPU. L'app lo cerca accanto all'eseguibile, in `models/` o nella cartella `modelli` della
libreria; altrimenti lo scarica dall'ultima release con *Scarica il modello mini*.

Per riaddestrarlo (CPU: circa un'ora e mezza con 4 core; GPU: pochi minuti):

```
pip install torch transformers sentencepiece safetensors gguf
photoHelper --genera-dataset dataset.jsonl 50000 1
photoHelper --genera-dataset valutazione.jsonl 400 999
python tools/ai/train_tiny.py dataset.jsonl --eval valutazione.jsonl --out modello_hf
python <llama.cpp>/convert_hf_to_gguf.py modello_hf --outtype q8_0 --model-name photohelper-mini --outfile photohelper-mini.gguf
```

## Modello più grande messo a punto sul proprio PC

Con una GPU NVIDIA da 6-8 GB si può mettere a punto con LoRA un modello instruct (per esempio
Qwen2.5 0.5B o 1.5B Instruct). Il modello impara le impostazioni di photoHelper e mantiene la
capacità di conversare, quindi nell'assistente funziona anche la *Domanda libera*:

```
pip install torch transformers peft accelerate gguf
photoHelper --genera-dataset dataset.jsonl 30000
python tools/ai/finetune_lora.py dataset.jsonl --base Qwen/Qwen2.5-0.5B-Instruct --out photohelper-qwen
python <llama.cpp>/convert_hf_to_gguf.py photohelper-qwen --outtype q8_0 --model-name photohelper-qwen-0.5b --outfile photohelper-qwen-0.5b.gguf
```

Poi in photoHelper: *Assistente AI locale → Carica modello GGUF...*. Il nome del modello deve
contenere `photohelper` (opzione `--model-name`): così l'app gli manda la scena nel formato
dell'addestramento. Qualunque altro modello GGUF con template di chat si può caricare per le domande
libere, con la scena e il consiglio del motore come contesto.

## Formato

Il testo della scena e della risposta è definito in `src/ai/AiPrompt.cpp` e il dataset in
`src/ai/AiDataset.cpp`: se si cambia il formato bisogna rigenerare il dataset e riaddestrare.
