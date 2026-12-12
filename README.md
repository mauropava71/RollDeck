# RollDeck

App standalone (Windows e macOS) con roll ed effetti a tempo da usare accanto a rekordbox. Uso personale.

## Installazione

GitHub > **Actions** > ultima run "Build" > **Artifacts**.

- **Windows:** scompatta `RollDeck-Windows` e avvia `RollDeck.exe`. Se SmartScreen blocca: *Ulteriori informazioni > Esegui comunque*.
- **macOS:** scompatta fino a `RollDeck.app`. L'app non è notarizzata: al primo avvio macOS la blocca; vai in *Impostazioni di Sistema > Privacy e sicurezza > Apri comunque*. Consenti microfono e rete locale.

## Sincronia con rekordbox

1. rekordbox in modalità **PERFORMANCE**.
2. Attiva **LINK** (Ableton Link) nella barra in alto, e sul deck se vuoi che segua il BPM di Link.
3. In RollDeck lascia attivo **Sync rekordbox (Link)**: lo stato deve dire "Agganciato a Link".
4. Se i colpi arrivano in anticipo o in ritardo, regola **Anticipo/ritardo**. Se il battere è sfasato, premi **BATTERE** (Invio) sul primo quarto.

Il BPM di Link può non coincidere con quello del deck: controlla che il deck sia agganciato a Link.

## Audio

Si sceglie da **Audio / MIDI...**.

| Uso | Collegamento | Impostazioni |
|---|---|---|
| Solo roll di percussioni, noise | uscita di RollDeck in un canale del mixer | tutto spento |
| Effetti e loop sul brano, in mandata | una copia del brano nell'ingresso di RollDeck | *Effetti sull'ingresso* |
| Effetti in serie (il brano passa solo da RollDeck) | brano > RollDeck > casse | *Effetti sull'ingresso* + *Ripeti ingresso pulito* |

Tremolo e tagli dei loop agiscono davvero sul brano solo nel collegamento in serie.

Per prendere l'audio di rekordbox senza cavi serve un dispositivo virtuale (VB-Cable su Windows, BlackHole su macOS). Con un controller collegato, rekordbox in genere vuole usare la scheda audio del controller: in quel caso il driver virtuale non basta e serve un ingresso fisico o una seconda scheda audio.

Su Windows usa ASIO o *Windows Audio (Low Latency / Exclusive)* per ridurre la latenza.

## In secondo piano

Il pulsante *riduci a icona* nasconde la finestra nell'area di notifica (Windows) o nella barra dei menu (macOS). Audio, MIDI e Link continuano. Un clic sull'icona la riapre (su macOS: clic > *Apri RollDeck*). La X chiude l'app.

## DDJ-400 + MPK Mini Plus

- RollDeck non apre il MIDI dei controller DDJ/XDJ/CDJ: restano a rekordbox.
- In RollDeck **non** scegliere la DDJ-400 come scheda audio: serve a rekordbox. Usa un'altra uscita.
- **Solo roll e noise:** uscita cuffie del PC > ingresso MIC della DDJ-400 (mono, parti col volume basso).
- **Effetti sul brano:** la DDJ-400 non manda il mix al PC. Serve una scheda audio con ingresso linea stereo: MASTER della DDJ-400 > scheda > RollDeck > casse, con *Effetti sull'ingresso* + *Ripeti ingresso pulito*.
- MPK Mini: usa **Impara MIDI** per assegnare i 16 pad (banchi A e B) e le manopole. Le 3 funzioni che avanzano puoi metterle sui tasti.

## Comandi

| Funzione | Tasti | MIDI predefinito |
|---|---|---|
| Kick, Snare, Clap, Hi-Hat, Pitch Roll | Q W E R T | note 36-40 (canale 10) |
| Loop 1/1, 1/2, 1/4, 1/8 | A S D F | note 41-44 |
| Noise, Tremolo, HPF/LPF/Crush Echo | G H Z X C | note 45-49 |
| Delay, Spiral, Dub Echo, Reverb, Shimmer | 1 2 3 4 5 | note 50-54 |
| Passo dei roll | frecce sinistra/destra | |
| Tap tempo, battere | Spazio, Invio | |
| Livello roll, livello effetti, feedback, volume | manopole | CC 70-73 |

I pad si tengono premuti. Con mouse e tastiera i cinque effetti viola restano accesi finché non li ripremi; via MIDI durano quanto la pressione.

**La tastiera funziona solo quando RollDeck è in primo piano.** Mentre usi rekordbox serve un controller MIDI. Per rimappare: **Impara MIDI**, clicca un pad o trascina una manopola, muovi il controller.

## Compilazione

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Usa JUCE (AGPLv3 / commerciale) e Ableton Link (GPLv2+ / commerciale). Per distribuire l'app vanno rispettate quelle licenze.
