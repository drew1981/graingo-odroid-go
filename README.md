# GrainGo — player granulare per ODROID-GO

![GrainGo sulla ODROID-GO](docs/schermata.png)

Firmware per la prima ODROID-GO (ESP32-WROVER, schermo 320×240) che la trasforma in uno strumento granulare in stile GrainBrick:

- carichi i tuoi file WAV dalla microSD;
- fino a 32 grani contemporanei, con forma d'onda e "nuvola" di grani sullo schermo;
- ti sposti avanti e indietro nel file e passi da un file all'altro senza aprire l'elenco;
- effetti: filtro con LFO (automazione a velocità regolabile), eco ping-pong, riverbero stereo;
- animazioni sulla forma d'onda che seguono riverbero, eco, filtro, spray, shimmer, reverse e freeze;
- uscita sull'altoparlante interno oppure in cuffia, stereo e a 16 bit, con un piccolo DAC esterno.

All'accensione parte un'animazione di 3 secondi (un tasto qualsiasi la salta), poi c'è già un suono demo in memoria: tieni premuto **A**.

Il testo usa il font **Exo 2**, gli accenti sono in arancio caldo.

| File | Cosa contiene |
|---|---|
| `firmware/GrainGo_flash_0x0.bin` | immagine completa da scrivere via USB all'indirizzo 0x0 |
| `firmware/GrainGo.fw` | stessa versione per il launcher Hardkernel, se lo hai |
| `firmware/LEGGIMI.txt` | istruzioni rapide di installazione (italiano e inglese) |
| `GrainGo/` | sorgenti Arduino: `GrainGo.ino`, `app.cpp`, `audio_hw.cpp`, `engine.h`, `params.h`, `ui_draw.h`, `boot_anim.h`, `aafont.h`, `wav.h`, `board.h`, font in `src/fonts/` |
| `docs/cuffie_PCM5102A.png` | schema del DAC per le cuffie |
| `LICENZE.txt` | componenti di terze parti e relative licenze |

---

## 1. Installazione via USB (dal browser)

1. Accendi la console e collegala al computer col cavo micro USB. Se non compare la porta, installa il driver CP210x.
2. Apri il flasher web ufficiale di Espressif ([esptool-js](https://espressif.github.io/esptool-js/)) con Chrome o Edge.
3. **Connect**, poi **Erase Flash**.
4. Scrivi `firmware/GrainGo_flash_0x0.bin` all'indirizzo `0x0` e premi **Program**.
5. Riavvia la console.

La microSD non viene toccata.

Per tornare a Retro-Go: scrivi allo stesso modo `retro-go_x.xx_odroid-go.img` (il file `.img`) all'indirizzo 0x0.

Con il launcher Hardkernel: copia `firmware/GrainGo.fw` nella cartella `/odroid/firmware` della microSD.

### Compilare da sorgente (Arduino IDE)

1. Installa il core **esp32 di Espressif** 3.x e la libreria **LovyanGFX**.
2. Apri `GrainGo/GrainGo.ino` e scegli la scheda **ODROID ESP32**.
3. Premi **Carica**.

Il firmware di riferimento è compilato con il core 3.3.12.

---

## 2. Comandi

| Tasto | Azione |
|---|---|
| **A** (tieni premuto) | suona: genera grani finché tieni premuto |
| **START** | HOLD: la nuvola continua a suonare senza tenere A |
| **B** | FREEZE: blocca lo scorrimento automatico sulla posizione attuale |
| **Su / Giù** | scegli il parametro |
| **Sinistra / Destra** | cambia il valore (tenendo premuto accelera) |
| **SELECT + Sinistra / Destra** | ti sposti indietro / avanti nel file (dopo 0,8 s va più veloce) |
| **SELECT + Su / Giù** | file precedente / successivo |
| **MENU** | elenco dei campioni sulla microSD |
| **VOLUME** (breve) | volume a 5 livelli (0 = muto) |
| **VOLUME** (tieni premuto) | passa da altoparlante a cuffie e viceversa |

In alto a destra sullo schermo vedi l'uscita attiva (SPK o CUFFIE), il volume e la batteria.

Sopra la forma d'onda vedi il tempo: posizione / durata del file.

Nell'elenco campioni:
- Su/Giù scelgono il file, Sinistra/Destra scorrono di una pagina;
- A carica, B o MENU tornano indietro;
- la prima voce ricarica il suono demo.

## 3. Parametri

| Parametro | Cosa fa | Valori |
|---|---|---|
| Posizione | punto del file da cui nascono i grani | 0–100% |
| Scan | scorrimento automatico della posizione (negativo = indietro, 0 = fermo) | −200…+200% |
| Grains | durata di ogni grano | 10–1000 ms |
| Densita | grani al secondo | 1–100 |
| Pitch | trasposizione | ±24 semitoni |
| Spray | dispersione casuale della posizione | 0–100% (fino a ±1 s) |
| Detune | variazione casuale di intonazione per grano | 0–100 cent |
| Shimmer | probabilità che un grano suoni un'ottava sopra | 0–100% |
| Reverse | probabilità che un grano suoni al contrario | 0–100% |
| Forma | inviluppo del grano: Morbida, Piatta, Percussiva, Swell | — |
| Filtro | passa-basso (con l'LFO acceso è il punto centrale dell'oscillazione) | 150 Hz – 14 kHz |
| LFO Rate | velocità dell'automazione del filtro; off = filtro fisso | off, 0,05 – 8 Hz |
| LFO Depth | ampiezza dell'automazione (100% = metà della gamma del filtro sopra e sotto) | 0–100% |
| Eco | eco ping-pong (375 ms, ripetizioni smorzate) | 0–100% |
| Riverbero | quantità e grandezza della stanza, insieme | 0–100% |
| Stereo | quanto i grani si aprono tra sinistra e destra | 0–100% |

Con l'LFO acceso la scritta "Filtro" diventa viola e in basso compare l'etichetta **LFO**.

Impostazioni, volume, uscita e ultimo file caricato si salvano da soli e vengono ripristinati all'accensione. Questa versione riparte dai valori predefiniti la prima volta, perché la lista dei parametri è cambiata.

## Animazioni sulla forma d'onda

| Effetto | Cosa vedi |
|---|---|
| Grani | pallini che nascono e si spengono, più grandi se più forti; tendono al blu se suonano a sinistra, all'arancio se a destra |
| Riverbero | esagoni colorati di varie misure attorno alla testina e una foschia; più riverbero = più esagoni |
| Eco | ripetizioni blu che rimbalzano a sinistra e a destra e si affievoliscono |
| Filtro | la parte alta dell'onda si scurisce quando il filtro chiude |
| LFO | due linee viola tratteggiate seguono il filtro, con la velocità scritta in alto a sinistra |
| Spray | la zona dei grani scintilla |
| Shimmer | i grani un'ottava sopra diventano stelline bianche |
| Reverse | i grani al contrario lasciano una scia arancione |
| Freeze | la testina diventa ghiaccio e pulsa |
| Livello | due barre ai bordi mostrano il livello sinistro e destro (arancioni vicino al massimo) |

## 4. microSD

- Cartelle lette: `/graingo` e la radice della scheda.
- Formati: WAV PCM a 8/16/24/32 bit o float a 32 bit, mono o stereo, qualunque frequenza. L'audio viene convertito in mono a 32 kHz e normalizzato.
- Durata massima: circa 55 secondi. I file più lunghi vengono caricati solo per la parte iniziale.

---

## 5. Cuffie: DAC PCM5102A sul connettore a 10 pin

La ODROID-GO non ha l'uscita cuffie. Si aggiunge con un modulo **PCM5102A** con jack da 3,5 mm (il classico modulo viola, 3–6 €), collegato con 5 fili Dupont al connettore sul lato superiore. Non serve aprire la console né saldare sulla scheda.

Sono gli stessi collegamenti della mod "Ext DAC" di Retro-Go, quindi il DAC funziona anche con gli emulatori.

| PCM5102A | Connettore P2 della ODROID-GO |
|---|---|
| VIN | pin 6 (3,3 V) |
| GND | pin 1 (GND) |
| LCK | pin 3 (IO12) |
| DIN | pin 4 (IO15) |
| BCK | pin 5 (IO4) |
| SCK | a GND (ponticello sul modulo o filo) |

Sul retro del modulo ci sono 4 ponticelli a stagno da impostare:

| Ponticello | Posizione | A cosa serve |
|---|---|---|
| 1 | L | filtro normale |
| 2 | L | de-enfasi spenta |
| 3 | H | toglie il muto: senza questo il DAC resta muto |
| 4 | L | formato I2S |

Molti moduli arrivano già impostati così. Controlla il ponticello 3, che è il più importante.

Prima di collegare, trova il pin 1 col tester:
- a console spenta il pin GND è in continuità col negativo della batteria;
- a console accesa, tra GND e il pin 6 ci sono 3,3 V;
- il pin 10 ha 5 V solo con l'USB collegato: non usarlo.

In GrainGo **tieni premuto VOLUME** per passare alle cuffie: l'altoparlante si spegne del tutto (niente fruscio) e il suono esce stereo a 16 bit. Lo schema:

![Collegamento del DAC PCM5102A](docs/cuffie_PCM5102A.png)

## 6. Note tecniche

- **Volume:** il guadagno d'uscita è `kMakeup` in `engine.h` (1,26); abbassalo o alzalo se vuoi un livello diverso.
- **Animazione d'avvio:** `boot_anim.h`, disegnata a strisce di 320×80 pixel.
- **Disegno:** `ui_draw.h` (schermata, animazioni) e `params.h` (parametri) sono gli stessi file usati per le anteprime al PC: ciò che vedi nel video è ciò che disegna la console.
- **Font:** testo con bordi sfumati (16 livelli), generato da TTF con `tools/make_aafont.py` in `src/fonts/` (`aafont.h` lo disegna). Per cambiare font: `python3 tools/make_aafont.py font.ttf Nome 9 500 > src/fonts/Nome.h`.
- **Altoparlante:** DAC interno a 8 bit, 32 kHz, mono, verso l'ampli PAM8304A. GPIO25 comanda anche lo spegnimento dell'ampli, quindi resta fisso a metà scala e il segnale esce su GPIO26.
- **Se dall'altoparlante l'audio si interrompe a scatti o gracchia:** in `board.h` metti `kSwapDacChannels = true` e ricompila.
- **Cuffie:** I2S1, 16 bit stereo, 32 kHz, formato Philips; il PCM5102A ricava il clock da BCK.
- **Core:** l'audio gira sul core 0 ad alta priorità; schermo, tasti e microSD sul core 1.
- **Memoria:** il riverbero (tipo Freeverb, 8 comb + 4 allpass per canale) usa 37 KB di RAM interna; campione ed eco stanno nella PSRAM.
- **Launcher:** se GrainGo è installato col launcher Hardkernel, tenendo premuto B all'accensione si torna al launcher. Con l'immagine completa questa funzione non fa nulla.
- **Test:** motore audio, lettura dei WAV e disegno dello schermo provati al PC; il firmware compila senza errori. Uscita cuffie e velocità del nuovo testo sfumato non sono state provate su hardware reale.

## 7. Crediti

- Font **Exo 2** (Natanael Gama) e **Orbitron** (Matt McInerney): licenza SIL Open Font License 1.1.
- Grafica con **LovyanGFX** (licenza FreeBSD).
- Dettagli sulle licenze di terze parti in `LICENZE.txt`.

---

Un progetto di **wired.velvet** · [Instagram](https://www.instagram.com/wired.velvet/)
