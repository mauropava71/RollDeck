# RollDeck (RMX-1000)

App standalone (Windows e macOS) con rullate di percussioni a tempo, echo e riverbero da usare accanto a rekordbox. Uso personale.

## Installazione

GitHub > **Actions** > ultima run "Build" > **Artifacts**.

A ogni modifica si compila solo **Windows**. Per il **Mac**: GitHub > **Actions** > **Build** > **Run workflow**, spunta *Compila anche per Mac*.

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
| Levare | a metà tra due battiti (open hat) |
| 1/2, 1/4, 1/8 | due, quattro, otto colpi per battito |

Il passo comune (pad 1-4) vale per tutti i suoni. *2 e 4* e *Levare* si scelgono solo sul singolo pad: **tasto destro su un pad sonoro > Passo di questo pad** ne fissa uno solo per lui, per esempio Kick 1/1, Snare 2 e 4, Open Hat Levare. Se cambia durante una rullata, entra sul battito successivo. *2 e 4* e *Levare* richiedono il battere allineato.

## Pannello

A sinistra HOLD, BATTERE, LIVE e MIDI (Impara MIDI).

## Hold

Con **HOLD** acceso ogni suono premuto continua da solo, col passo scelto in quel momento: per esempio Kick a 1/1, poi scegli 1/2 e premi Clap, che si aggiunge. Ripremi un pad con lo stesso passo per toglierlo, con un passo diverso per cambiarlo. Ripremi **HOLD** (o Spazio) per fermare tutto. Sul controller: premi **MIDI**, clicca HOLD, premi il pulsante fisico.

Senza rekordbox (Link) il BPM si imposta con il campo e i tasti - e + in alto.

| Fila | Pad | Tasti |
|---|---|---|
| Alto (5-8) | Kick, Snare, Clap, Open Hat | Q W E R |
| Basso (1-4) | passo delle rullate 1/1, 1/2, 1/4, 1/8 | A S D F |

All'avvio nessun passo è acceso: i suoni fanno **un colpo solo**. Accendi un passo e, tenendo premuto un suono, parte la rullata. Ripremi il passo acceso per spegnerlo.

Manopole: K1 Echo, K2 Ripetizioni, K3 Riverbero, K4 Riser, K5 Volume, K6 Pitch; K7 e K8 sono libere. La finestra si può ridimensionare.

**Pitch:** al centro (tacca) è neutro; a destra sale, a sinistra scende, a semitoni fino a un'ottava. Doppio clic per azzerare.

**Manopole del controller:** premi **MIDI**, trascina la manopola a schermo, poi gira quella fisica per qualche scatto. L'app riconosce se è con fine corsa (segue la posizione) o infinita (orario aumenta, antiorario diminuisce). Se sbaglia: tasto destro sulla manopola a schermo e scegli il tipo.

## Live

Con **LIVE** acceso il pad suona appena lo premi, senza aspettare la griglia, e ripete col passo scelto a partire da quel momento. La velocità resta quella dei BPM.

In Live i pallini restano spenti finché non parte una rullata, poi contano da lì. Con HOLD, i suoni aggiunti dopo si agganciano a tempo al primo.

## Ritardo

La riga in basso mostra driver, buffer e latenza. Per rispondere in fretta serve un buffer di 128-256 campioni (**Audio / MIDI...** o pannello del driver). Driver generici come ASIO4ALL o FL Studio ASIO possono avere buffer alti: controlla il loro pannello. **Anticipo (+)**: valori positivi fanno suonare prima, negativi dopo; parti da 0.

## Suoni propri

I suoni di serie sono sintetizzati, in stile anni '80: non sono campioni di una batteria elettronica.

Tasto destro su un pad > **Carica suono...** (WAV, AIFF, FLAC, OGG, MP3; mono, massimo 10 secondi). L'app ricorda il percorso del file: non spostarlo.

## Riser

Manopola **Riser**: a zero tace, girandola salgono volume e filtro del rumore. Al drop riportala a zero.

## Comandi

Spazio: Hold. Invio: battere. I pad e i tasti dei suoni si tengono premuti. **La tastiera funziona solo quando RollDeck è in primo piano.**

Echo, riverbero e pitch agiscono sui suoni di RollDeck. **MIDI:** non ci sono assegnazioni predefinite; premi **MIDI**, clicca un pad, muovi il controller, e ripremi **MIDI** per salvare.

## Compilazione

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Usa JUCE (AGPLv3 / commerciale) e Ableton Link (GPLv2+ / commerciale). Per distribuire l'app vanno rispettate quelle licenze.
