# RollDeck (RMX-1000)

App standalone (Windows e macOS) con rullate di percussioni a tempo, echo e riverbero da usare accanto a rekordbox. Uso personale.

## Installazione

GitHub > **Actions** > ultima run "Build" > **Artifacts**.

- **Windows:** scompatta `RollDeck-Windows` e avvia `RollDeck.exe`. Se SmartScreen blocca: *Ulteriori informazioni > Esegui comunque*.
- **macOS:** scompatta fino a `RollDeck.app`. L'app non è notarizzata: al primo avvio macOS la blocca; vai in *Impostazioni di Sistema > Privacy e sicurezza > Apri comunque*. Consenti la rete locale.

## Sincronia con rekordbox

1. rekordbox in modalità **PERFORMANCE**.
2. Attiva **LINK** (Ableton Link) nella barra in alto, e sul deck se vuoi che segua il BPM di Link.
3. In RollDeck lascia attivo **Sync rekordbox (Link)**: lo stato deve dire "Agganciato a Link".
4. Se i colpi arrivano in anticipo o in ritardo, regola **Anticipo (+)**. Se il battere è sfasato, premi **BATTERE** (Invio) sul primo quarto.

Il BPM di Link può non coincidere con quello del deck: controlla che il deck sia agganciato a Link.

## Audio

RollDeck non usa ingressi: genera solo suoni. Scegli l'uscita da **Audio / MIDI...**.

## In secondo piano

Il pulsante *riduci a icona* nasconde la finestra nell'area di notifica (Windows) o nella barra dei menu (macOS). Audio, MIDI e Link continuano. Un clic sull'icona la riapre (su macOS: clic > *Apri RollDeck*). La X chiude l'app.

## DDJ-400 + MPK Mini Plus

- RollDeck non apre il MIDI dei controller DDJ/XDJ/CDJ: restano a rekordbox.
- In RollDeck **non** scegliere la DDJ-400 come scheda audio: serve a rekordbox. Usa un'altra uscita.
- Collegamento: uscita cuffie del PC > ingresso MIC della DDJ-400 (mono, parti col volume basso).

**Aggiornando:** prima chiudi la versione vecchia (icona nella tray > **Esci**). Il numero di versione è nel titolo della finestra. In basso l'app mostra il controller aperto e l'ultimo messaggio MIDI ricevuto.

## Passi

| Passo | Quando suona |
|---|---|
| 2 e 4 | secondo e quarto battito (snare) |
| 1/1 | ogni battito |
| Levare | a metà tra due battiti (hi-hat) |
| 1/2, 1/4, 1/8 | due, quattro, otto colpi per battito |

Il passo comune (menu, frecce, rotella: 1/1, 1/2, 1/4, 1/8) vale per tutti i pad. *2 e 4* e *Levare* si scelgono solo sul singolo pad. Con **tasto destro su un pad > Passo di questo pad** se ne fissa uno solo per lui: per esempio Kick 1/1, Snare 2 e 4, Hi-Hat Levare. Se cambia durante una rullata, entra sul battito successivo. *2 e 4* e *Levare* richiedono il battere allineato.

## Pannello

A sinistra TAP, BATTERE, LIBERO e MIDI (Impara MIDI). In mezzo i pad 1-8 (1-4 in basso). A destra le manopole: K1 Echo, K2 Ripetizioni, K3 Riverbero, K4 Riser, K5 Passo roll, K6 Pitch, K8 Volume; K7 è ancora libera. La finestra si può ridimensionare: il pannello si scala.

**Pitch:** al centro è neutro, agli estremi un'ottava giù o su; doppio clic per azzerarlo.

## Modo libero

Con **Modo libero** il pad suona appena lo premi, anche fuori dai quattro pallini, e ripete col passo scelto a partire da quel momento. La velocità resta quella dei BPM.

## Ritardo

La riga in basso mostra driver, buffer e latenza. Per rispondere in fretta serve un buffer di 128-256 campioni (**Audio / MIDI...** o pannello del driver). Driver generici come ASIO4ALL o FL Studio ASIO possono avere buffer alti: controlla il loro pannello. **Anticipo (+)**: valori positivi fanno suonare prima, negativi dopo; parti da 0.

## Suoni propri

I suoni di serie sono sintetizzati, in stile anni '80: non sono campioni di una batteria elettronica.

Tasto destro su un pad > **Carica suono...** (WAV, AIFF, FLAC, OGG, MP3; mono, massimo 10 secondi). L'app ricorda il percorso del file: non spostarlo.

## Riser

Manopola **Riser**: a zero tace, girandola salgono volume e filtro del rumore. Al drop riportala a zero.

## Comandi

Due file da quattro pad, come sull'MPK Mini Plus:

| Fila | Pad | Tasti |
|---|---|---|
| Alto | Open Hat, Ride, Crash, Libero (solo campione tuo) | Q W E R |
| Basso | Kick, Snare, Clap, Hi-Hat | A S D F |

Frecce su/giù: passo dei roll. Spazio: tap tempo. Invio: battere. I pad si tengono premuti. **La tastiera funziona solo quando RollDeck è in primo piano.**

Echo e riverbero agiscono sulle percussioni di RollDeck; a zero sono spenti.

**MIDI:** non ci sono assegnazioni predefinite. Premi **MIDI** (Impara MIDI), clicca un pad, una manopola o il menu **Passo roll**, muovi il controller; ripeti per gli altri e ripremi **MIDI** (Impara MIDI) per salvare.

**Passo roll sulla rotella di modulazione** (CC 1, funziona anche senza Impara MIDI): la corsa è divisa in quattro zone, dal basso 1/1, 1/2, 1/4, 1/8.

## Compilazione

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Usa JUCE (AGPLv3 / commerciale) e Ableton Link (GPLv2+ / commerciale). Per distribuire l'app vanno rispettate quelle licenze.
