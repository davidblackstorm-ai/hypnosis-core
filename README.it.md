# HYPNOSIS CORE

[English version](README.md)

Effetto audio VOLT MACHYNE per techno ipnotica: micro-movimenti lenti che non si ripetono mai, un generatore
di rumble mono che segue la cassa e una sola manopola che fa salire la tensione. VST3 e programma a sé stante
per Windows; VST3, AU e programma a sé stante per macOS. Latenza dichiarata zero, nessun accesso alla rete,
nessun account.

Percorso del suono: ingresso → Hypnotic Engine → Rumble Shaper → Tension → Output → A/B.

## Stato

- **Windows:** provato in Ableton Live 12.4: suono, sidechain, BPM del progetto, A/B, automazione, salvataggio.
- **macOS: beta.** È compilato e controllato in automatico, ma non è ancora stato provato in Ableton Live né in
  Logic Pro.

## Comandi

| Comando | Che cosa fa |
|---|---|
| HYPNOSIS, RATE | Quantità e velocità (0,1-5 Hz) del movimento guidato da un attrattore di Lorenz |
| PITCH MOD, PHASE | Quanto il movimento agisce su intonazione (mai oltre ±4 centesimi) e fase |
| CHAOS MODE | Aggiunge una seconda orbita, più veloce |
| SYNC | Aggancia la velocità alle divisioni musicali del tempo del progetto |
| MIX, CROSSOVER, CUTOFF | Livello del rumble, banda che lo alimenta (120-300 Hz) e suo passa-basso (60-400 Hz) |
| PHASE ALIGN, SUB PHASE LOCK | Ruota la fase del rumble; il lock misura la cassa e tiene il rumble in fase |
| DUCKING | Fa spazio alla cassa |
| CAVITY: CONCRETE / STEEL / BUNKER | Risonanze di tre ambienti |
| TENSION | Saturazione, echi a tempo, larghezza e filtro che si chiude, in una manopola |
| OUTPUT | Da -24 a +12 dB. Non c'è un limiter |
| OVERSAMPLE 4X | Saturazione più pulita, più lavoro per il processore |
| MIDI | Le note in arrivo comandano il ducking |
| SC: AUTO / INTERNAL / EXTERNAL | Da dove arriva il segnale che comanda il ducking |
| A / B | A = plugin, B = originale intatto |

48 preset di fabbrica in sei banchi, più i tuoi (salva, rinomina, elimina nel Cestino, importa, esporta).
Doppio clic per tornare al valore iniziale, Shift per i movimenti fini, clic su un numero per scriverlo.

## Sidechain in Ableton Live

1. Metti HYPNOSIS CORE (VST3) sulla traccia da lavorare.
2. Nella barra del titolo del dispositivo apri la sezione Sidechain, accendila e scegli la traccia della cassa
   in "Audio From".
3. Lascia SC su AUTO: il plugin usa il proprio ingresso finché dal sidechain non arriva un segnale vero, poi
   segue la cassa. EXTERNAL usa solo il sidechain; INTERNAL lo ignora. Con "No Input" AUTO continua a
   lavorare sul segnale interno.

Per usare le note: su una traccia MIDI imposta "MIDI To" sulla traccia che ospita il plugin, scegli
HYPNOSIS CORE nella casella sotto e accendi MIDI nel plugin.

## Installazione

**Windows 10/11, 64 bit.** Se la pagina delle versioni offre un installer, avvialo. Se compili da solo, copia
tutta la cartella `HYPNOSIS CORE.vst3` in `C:\Program Files\Common Files\VST3` e ripeti la ricerca dei plugin.

**macOS (beta).** Intel con macOS 10.13 o successivo, Apple Silicon con macOS 11 o successivo. Copia
`HYPNOSIS CORE.vst3` in `~/Library/Audio/Plug-Ins/VST3` e `HYPNOSIS CORE.component` in
`~/Library/Audio/Plug-Ins/Components`.

**La versione Mac non è firmata con un certificato Apple e non è autenticata (notarizzata)**: ha solo una firma
ad-hoc, quindi macOS la blocca al primo avvio. Secondo le
[indicazioni di Apple](https://support.apple.com/it-it/102445): prova ad aprirla una volta, poi vai in
Impostazioni di Sistema > Privacy e sicurezza, scorri fino a Sicurezza e fai clic su "Apri comunque". Prima
controlla la somma SHA-256 pubblicata e non disattivare Gatekeeper. Nel pacchetto ci sono i passi completi.

L'AU è di tipo `aufx` (effetto), quindi Logic Pro lo elenca fra i normali effetti audio. In Logic perciò il
comando MIDI non riceve note. Il sidechain audio è previsto, ma non è stato provato in Logic.

## Compilazione

Servono CMake 3.22 o successivo e [JUCE 9.0.1](https://github.com/juce-framework/JUCE/tree/9.0.1) in una
cartella a scelta. Non viene scaricato niente in automatico.

    # Windows, Visual Studio 2022
    cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DJUCE_LOCAL_DIR=<cartella di JUCE>
    cmake --build build --config Release

    # macOS, Xcode 16.4, universale
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_LOCAL_DIR=<cartella di JUCE>
    cmake --build build

I plugin sono in `build/HypnosisCore_artefacts/Release`. I tre programmi di prova (`DspTests`, `PluginTests`,
`GraficaTests`) si avviano dalla cartella principale; su macOS o in Git Bash si può usare
`strumenti/esegui_prove.sh`.

## Compilazione automatica per Mac

`.github/workflows/macos.yml` compila la versione universale su un Mac Intel ed esegue lì le prove, poi prova
lo stesso pacchetto su Apple Silicon. Controlla l'AU con `auval` e i plugin con pluginval a livello 10 e lascia
il pacchetto fra gli artefatti dell'esecuzione. Solo per l'AU sono ammessi due avvisi di pluginval, sempre
riportati nel riepilogo: "Current program is -1" e "Disabling non-main buses failed". Dipendono dal modo in cui
JUCE ospita gli Audio Unit. Le prove sul tempo del processore mantengono i limiti originali, ma su macchine condivise un
loro fallimento, da solo, è mostrato come avviso. Sono controlli automatici: non sostituiscono un ascolto in una
DAW vera.

## Licenza

Copyright (C) 2026 VOLT MACHYNE. Codice con licenza GNU Affero General Public License, versione 3: vedi
[LICENSE](LICENSE). Nessuna garanzia. Nome e logo VOLT MACHYNE sono esclusi: vedi
[MARCHI-TRADEMARKS.md](MARCHI-TRADEMARKS.md). Licenze di terzi: [LICENZE-TERZI](LICENZE-TERZI/LEGGIMI-README.md).
