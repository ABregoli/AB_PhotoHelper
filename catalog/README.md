# Catalogo online dell'attrezzatura

`catalogo.txt` è il file che photoHelper scarica con il pulsante **Aggiorna catalogo** (o *Attrezzatura →
Aggiorna il catalogo da Internet*), da
`https://raw.githubusercontent.com/ABregoli/AB_PhotoHelper/main/catalog/catalogo.txt`.

Per pubblicare modelli nuovi o correggere quelli esistenti basta modificare questo file su `main`: non
serve una nuova versione dell'app. La chiave è di solito marca e modello. Una voce con la stessa chiave di una voce di serie la sostituisce,
una chiave nuova la aggiunge. Le voci personalizzate e le modifiche fatte dall'utente nella sua libreria
restano sempre.

Il file di partenza si rigenera dalle voci di serie con:

```
photoHelper --esporta-catalogo catalogo.txt
```

## Formato

Testo UTF-8, una voce per riga, campi separati da **tabulazione**. La prima riga è
`photoHelper-catalog<TAB>1`. In tutte le voci il terzo campo (`custom`) vale `0`; l'ultimo campo, la foto,
resta vuoto.

### Fotocamere

```
camera  chiave  0  marca  modello  attacco  formato  larghezza_mm  altezza_mm  megapixel
        iso_base  iso_max  iso_usabile  stabilizzata(0/1)  stop_stabilizzazione
        tempo_minimo_s  sincro_flash_s  video  prezzo_eur  foto
```

### Obiettivi

```
lens    chiave  0  nome  attacco  focale_min  focale_max  apertura_grandangolo  apertura_tele
        apertura_minima  stabilizzato(0/1)  stop_stabilizzazione  messa_a_fuoco_minima_m  prezzo_eur  foto
```

Attacco: `0` Canon EF/EF-S, `1` Canon RF, `2` Nikon F, `3` Nikon Z, `4` Sony E, `5` Fujifilm X,
`6` Micro Quattro Terzi, `7` L-Mount.

### Luci e lampadine

```
light   chiave  0  produttore  modello  tipo  potenza_W  lux_a_1m  numero_guida  kelvin
        kelvin_min  kelvin_max  cri  prezzo_eur  note  foto
```

Tipo: `led` (pannello), `softbox`, `umbrella` (ombrello), `flash`, `ringlight`, `neon`, `incandescenza`,
`lampadina_led`, `striscia_led`. Per i flash si indica il numero guida (ISO 100, metri) e `lux_a_1m`
vale `0`; per le luci continue il contrario. Con `kelvin_min` e `kelvin_max` uguali la temperatura non è
regolabile.

Esempio:

```
light	Godox ML60II Bi + softbox	0	Godox	ML60II Bi + softbox	softbox	70	1500	0	5600	2800	6500	96	230	COB bicolore compatto	
```
