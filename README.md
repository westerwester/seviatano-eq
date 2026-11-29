# SEVIATANO EQ

Equalizzatore parametrico professionale **VST3** (più AU su macOS), 10 Hz – 30 kHz, 24 bande, Dynamic EQ, analizzatore FFT, EQ Match e interfaccia completamente rosa.
Scritto in C++17 con JUCE 8.0.4 e CMake.

> Specifiche originali: brief "PINKQ 30K", rinominato **SEVIATANO EQ**. Il pesce rosa (logo) e la mascotte (badge in alto a destra) sono le immagini fornite da te, ritagliate e ricolorate in rosa.

---

## 1. Cosa fa (tutto collegato al DSP reale)

| Area | Funzioni |
|---|---|
| **Bande** | 24 bande indipendenti (architettura scalabile: `sev::kMaxBands`). Per banda: Frequency, Gain, Q, tipo, pendenza, forma, canali, On, Bypass, Solo, Mute, Dynamic EQ. |
| **Tipi di filtro** | Bell, Low Shelf, High Shelf, Low Cut, High Cut, Notch, Band Pass, Tilt Shelf, High Pass, Low Pass, All Pass. |
| **Pendenze** | 6, 12, 18, 24, 36, 48, 72, 96 dB/oct (cascate Butterworth; la Q aggiunge risonanza). |
| **Forme campana** | *Clean* (Q costante) e *Proportional Q* (la campana si stringe al crescere del guadagno). |
| **Design dei filtri** | Biquad IIR con risposta *analog-matched* (stile Vicanek): niente "schiacciamento" delle campane vicino a Nyquist. Esempio verificato: campana a 16 kHz a 44.1 kHz, scarto dall'analogico 1.3 dB contro 7.8 dB del bilineare classico. Calcolo dei coefficienti in double. |
| **Range 10 Hz – 30 kHz** | Griglia logaritmica 10/20/50/100/200/500/1k/2k/5k/10k/20k/30k. La zona oltre Nyquist è tratteggiata e indicata ("oltre Nyquist (fs/2 = …)"). Una banda impostata oltre il limite viene limitata automaticamente e mostrata come tale. Con l'**oversampling** (2x/4x/8x) le bande lavorano davvero fino a 30 kHz anche a 44.1/48 kHz. |
| **Canali** | Per banda: Stereo, Left, Right, Mid, Side (quindi L/R = dual mono, M/S). Supporta tracce mono e stereo. |
| **Dynamic EQ** | Su Bell, Low/High Shelf, Tilt: Threshold, Attack, Release, Range ±30 dB (negativo = taglia quando supera la soglia, positivo = esalta), knee morbido 6 dB, detector limitato alla banda, **sidechain esterno** (secondo ingresso stereo). |
| **Analizzatore FFT** | Pre-EQ, Post-EQ o entrambi insieme, sidechain, Peak Hold, Freeze, Smoothing regolabile, FFT 2048–32768, canale Stereo/L/R/Mid/Side, tilt 0/3/4.5/6 dB/oct, gamma 60/90/120 dB, asse frequenze logaritmico o lineare. Gira nel thread grafico, non pesa sull'audio. |
| **Spectrum Grab** | Pulsante GRAB: i picchi dello spettro diventano punti cliccabili; trascinandone uno nasce una campana già centrata sul picco. |
| **EQ Match** | 1) impara il riferimento (traccia nel sidechain o suonata nel plugin), 2) impara la traccia attuale, 3) applica: crea fino a 4/6/8/12 campane che avvicinano la curva. Annullabile con Ctrl+Z. |
| **Guadagno** | Input Gain, Output Gain, **Auto Gain** (compensa il volume in base alla curva EQ), **Gain Match** (misura continua del volume ingresso/uscita, finestra ~1.5 s), Phase Invert (L, R, L+R), Global Bypass con crossfade e latenza compensata. |
| **Oversampling** | Off, 2x, 4x, 8x (IIR polifase, latenza riportata all'host: 0/4/6/6 campioni a 48 kHz). |
| **Workflow** | Doppio clic per creare una banda, trascinamento, selezione multipla, copia/incolla, elimina, Undo/Redo, reset banda, A/B con copia A→B, preset utente. |
| **Viste** | Standard, Advanced (tabella di tutte le 24 bande), Analyzer (spettro grande + impostazioni + EQ Match), Mid/Side (curve Mid e Side separate), Dynamic (attività dinamica in tempo reale). |
| **Preset di fabbrica** | Init (Flat), Vocal Clarity, Vocal Warmth, Vocal Presence, Hyperpop Vocal, Digicore Vocal, Air Boost, Sub Bass Control, Kick Punch, Snare Presence, Harshness Removal, Mix Bus Clean, Mastering Gentle, Low End Tight, Bright Master. |
| **Automazione** | 415 parametri automatizzabili (7 globali + 24 × 17), con smoothing anti-click. |

### Comandi rapidi

| Azione | Come |
|---|---|
| Crea banda | Doppio clic su un punto vuoto del grafico (sotto 25 Hz crea un Low Cut, sopra 21 kHz un High Cut) |
| Sposta frequenza/guadagno | Trascina il punto |
| Regolazione fine | Ctrl (Cmd su Mac) + trascina |
| Cambia Q | Rotellina sul punto, oppure Alt + trascina |
| Inserire valori a mano | Doppio clic su un punto (finestra Freq/Gain/Q), su una manopola o su un valore |
| Selezione multipla | Shift + clic, oppure riquadro (trascina su zona vuota); Ctrl+A = tutte |
| Copia / Incolla | Ctrl+C / Ctrl+V |
| Elimina | Canc / Backspace, oppure menu col tasto destro |
| Undo / Redo | Ctrl+Z / Ctrl+Shift+Z o Ctrl+Y |
| Menu banda | Tasto destro sul punto: tipo, pendenza, forma, canali, Bypass/Solo/Mute, Dynamic, reset, copia, elimina |
| Scala dB del grafico | Clic sull'etichetta "±12 dB" in alto a destra (±3/6/12/18/30) |

> In FL Studio, per usare le scorciatoie da tastiera dentro il plugin attiva **Typing keyboard priority** nel menu del wrapper del plugin.

---

## 2. Struttura del progetto

```
SeviatanoEQ/
├── CMakeLists.txt              build del plugin + 2 eseguibili di test
├── .github/workflows/build.yml build automatica Windows / macOS / Linux
├── Assets/                     font Poppins (licenza OFL inclusa), logo pesce, mascotte
├── Presets/                    i 14 preset di fabbrica anche come file .sevq
├── docs/                       screenshot delle 5 viste + log completi dei test
├── Source/
│   ├── PluginProcessor.*       AudioProcessor: bus, oversampling, gain, bypass, stato
│   ├── PluginEditor.*          finestra principale, layout delle 5 viste, scorciatoie
│   ├── dsp/                    motore audio, senza JUCE (testabile da solo)
│   │   ├── DspCommon.h         tipi, limiti (10 Hz–30 kHz, Nyquist), impostazioni banda
│   │   ├── FilterDesign.*      progetto dei coefficienti (tutti i tipi e le pendenze)
│   │   ├── Biquad.h            biquad e cascate (stato in double)
│   │   ├── BandProcessor.*     una banda: smoothing, crossfade, Dynamic EQ, solo/mute
│   │   ├── EQEngine.*          le 24 bande in serie, routing Stereo/L/R/M/S
│   │   └── Analysis.*          FFT, FIFO lock-free, risposta in frequenza, Auto Gain, EQ Match
│   ├── core/
│   │   ├── ParameterManager.*  definizione dei 415 parametri e lettura lock-free
│   │   ├── StateManager.*      snapshot, A/B, applicazione con Undo
│   │   └── PresetManager.*     preset di fabbrica e utente
│   └── gui/
│       ├── Theme.*             palette rosa, LookAndFeel, font
│       ├── Widgets.*           manopole, barre valore, pulsanti, meter, mascotte
│       ├── EQGraph.*           grafico: griglia, spettro, curve, punti, Grab, menu
│       ├── Panels.*            pannello banda, globale, analizzatore, tabella Advanced
│       ├── Bars.*              barra superiore (preset, A/B, undo, OS) e barra modalità
│       ├── AnalyzerModel.*     elaborazione FFT lato interfaccia
│       └── EditorContext.*     selezione, appunti, operazioni sulle bande
└── tests/
    ├── DspTests.cpp            424 417 controlli sul motore DSP
    └── PluginTests.cpp         test sul plugin vero (processore, GUI, binario VST3)
```

Corrispondenza con i moduli richiesti nel brief:

| Modulo del brief | Dove si trova |
|---|---|
| AudioProcessor | `PluginProcessor.*` |
| EQEngine | `dsp/EQEngine.*` |
| FilterBank | `dsp/FilterDesign.*` + `dsp/Biquad.h` |
| DynamicEQ | `dsp/BandProcessor.*` (sezione dinamica) |
| SpectrumAnalyzer | `dsp/Analysis.*` (FFT, FIFO) + `gui/AnalyzerModel.*` |
| PluginEditor | `PluginEditor.*` |
| BandComponent | `gui/Panels.*` (BandPanel, BandRow) + punti in `gui/EQGraph.*` |
| PresetManager / ParameterManager / StateManager | `core/` |

Regole del thread audio rispettate: nessuna allocazione, nessun lock, nessuna chiamata grafica; tutti i buffer sono creati in `prepareToPlay`.

---

## 3. Compilare

Serve CMake ≥ 3.22. JUCE 8.0.4 viene scaricato in automatico (per usare una copia locale: `-DSEVIATANO_JUCE_DIR=/percorso/JUCE`).

### Opzione A: GitHub Actions (consigliata se non hai Visual Studio)
1. Crea un repository su GitHub e carica tutto il contenuto di questa cartella (compresa `.github`).
2. Apri la scheda **Actions**: la build parte da sola (oppure "Run workflow").
3. Quando il job è verde, scarica l'artifact **SeviatanoEQ-Windows-VST3**: contiene la cartella `Seviatano EQ.vst3`.

Ogni job compila, esegue tutti i test e prova a caricare il `.vst3` appena compilato.

### Opzione B: Windows in locale
Requisiti: Visual Studio 2022 con "Sviluppo di applicazioni desktop C++", CMake, Git.
```bat
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target SeviatanoEQ_VST3
```
Risultato: `build\SeviatanoEQ_artefacts\Release\VST3\Seviatano EQ.vst3`
(Il runtime C++ è statico: non serve installare il Visual C++ Redistributable.)

### Opzione C: macOS
```bash
cmake -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release
```
Risultati: `.../Release/VST3/Seviatano EQ.vst3` e `.../Release/AU/Seviatano EQ.component`.

### Opzione D: Linux
```bash
sudo apt install libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev \
                 libxinerama-dev libxcursor-dev libxcomposite-dev libgl1-mesa-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
```

### Eseguire i test
```bash
build/SeviatanoDspTests                       # (Windows: build\Release\SeviatanoDspTests.exe)
build/SeviatanoPluginTests_artefacts/Release/SeviatanoPluginTests  "<percorso>/Seviatano EQ.vst3"  screenshots  preset_export
```
Su Linux senza schermo anteporre `xvfb-run -a`.

---

## 4. Installare

### Windows + FL Studio
1. Copia l'intera cartella **`Seviatano EQ.vst3`** in `C:\Program Files\Common Files\VST3\`.
2. FL Studio → **Options → Manage plugins → Find installed plugins** (o "Start scan").
3. Lo trovi tra gli effetti come **Seviatano EQ** (produttore *Seviatano*). Caricalo in uno slot del Mixer.

**Sidechain in FL Studio (per il Dynamic EQ o l'EQ Match):**
1. Nel Mixer seleziona la traccia sorgente, poi tasto destro sulla freccia di invio verso la traccia con Seviatano EQ → **Sidechain to this track**.
2. Nel plugin: icona ingranaggio del wrapper → scheda **Processing** → sezione **Connections** → assegna l'ingresso sidechain al numero della traccia sorgente.
3. Nella banda attiva **DYN** e poi **SC**.

### macOS
Copia `Seviatano EQ.vst3` in `~/Library/Audio/Plug-Ins/VST3/` (e `Seviatano EQ.component` in `~/Library/Audio/Plug-Ins/Components/`).
Se macOS blocca il plugin non firmato:
```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Seviatano EQ.vst3"
```

### Preset utente
Si salvano con l'icona di download nella barra superiore in
`Documenti/Seviatano EQ/Presets/*.sevq` (XML). I file nella cartella `Presets/` di questo progetto sono i preset di fabbrica in formato file: copiandoli lì compaiono anche tra i preset utente (i preset di fabbrica sono comunque sempre disponibili dentro il plugin).

---

## 5. Cosa è stato verificato e cosa no

**Verificato (Linux x86_64, GCC 13, JUCE 8.0.4):**
- Compilazione del VST3 e dei due eseguibili di test, senza errori.
- `SeviatanoDspTests`: 424 417 controlli, 0 errori. Stabilità di 211 200 combinazioni tipo/pendenza/Q/guadagno/frequenza di campionamento; limiti di Nyquist; risposta contro il modello analogico; uscita del motore uguale alla curva disegnata (scarto massimo 0.0001 dB, anche con 24 bande); routing Stereo/L/R/M/S; Solo/Mute/Bypass; Dynamic EQ con detector interno e sidechain; automazione brusca senza click; cambi di frequenza di campionamento; CPU: 24 bande (8 a 96 dB/oct, 6 dinamiche) in stereo a 48 kHz = circa 1.9% di un core.
- `SeviatanoPluginTests` sul plugin vero: plugin piatto trasparente al bit; ogni tipo e pendenza misurato attraverso tutto il plugin coincide con la curva disegnata (scarto ≤ 0.006 dB con oversampling 1x/2x/4x); 24 bande attive; 3000 blocchi di automazione casuale con dimensioni di buffer casuali (anche più grandi di quelle annunciate); 44.1–192 kHz; latenza e bypass compensato; Auto Gain e Gain Match; salvataggio/ripristino stato, A/B, preset di fabbrica e utente; Undo/Redo; sidechain e layout mono; GUI: interazioni col mouse, selezione, copia/incolla/elimina e screenshot delle 5 viste; caricamento del **binario `.vst3` compilato** in un host VST3 (415 parametri visti dall'host, campana −8 dB misurata −8.000 dB, stato salvato da un'istanza e ripristinato in un'altra).

**Non verificato da me (da provare da parte tua):**
- **Caricamento in FL Studio** e nelle altre DAW: non ho a disposizione Windows né FL Studio. Il binario è stato caricato in un host VST3 standard (stessa interfaccia VST3 che usa FL Studio), ma la prova in FL Studio va fatta.
- Build Windows e macOS: il codice e il workflow sono pronti, ma le compilazioni con MSVC e Xcode non sono state eseguite da me. Se il primo run di GitHub Actions segnala un errore, incollamelo e lo correggo.
- AU (macOS): compilato dal workflow, non testato in Logic.

**Limiti dichiarati:**
- Niente modalità *Linear Phase* (non richiesta): l'EQ è a fase minima e a latenza zero (latenza solo con l'oversampling).
- Dynamic EQ disponibile per Bell, Shelf e Tilt; per cut, notch, band pass e all pass il pulsante DYN è disattivato.
- EQ Match usa solo campane (fino a 12), con un fitting iterativo sulla differenza degli spettri medi lisciati a 1/3 di ottava: ottimo per correzioni tonali, non riproduce dettagli molto stretti.
- Auto Gain stima il volume dalla curva statica (rumore rosa 20 Hz–20 kHz); Gain Match invece misura il segnale reale. Se entrambi sono attivi vince Gain Match.

---

## 6. Licenze
- Codice: tuo. JUCE è usato sotto licenza JUCE 8 (gratuita per uso personale/entrate entro i limiti della licenza "Starter"; controlla i termini su juce.com prima di distribuire).
- Font Poppins: SIL Open Font License (`Assets/fonts/OFL-Poppins.txt`).
- Immagini mascotte e pesce: fornite dall'utente.
