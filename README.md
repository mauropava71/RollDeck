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
3. In RollDeck premi **LINK**: quando è agganciato il tasto si accende e i pallini scorrono.
4. Se i colpi arrivano in anticipo o in ritardo, regola **Ritardo** (da 0 a 200 ms). Se il battere è sfasato, premi **1.2.3.4.** (Invio) sul primo quarto.

Il BPM di Link può non coincidere con quello del deck: controlla che il deck sia agganciato a Link.

## Audio

RollDeck non usa ingressi: genera solo suoni. Scegli l'uscita da **Audio/MIDI**.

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

*2 e 4* e *Levare* non hanno un pad: **tasto destro su un suono > Rullata 2 e 4 / Rullata Levare**; un pad 1-4 tenuto premuto la sostituisce per quel momento. Se il passo cambia durante una rullata, entra sul battito successivo. *2 e 4* e *Levare* richiedono LINK e il battere allineato. Non si possono tenere premuti: restano attivi finché non li togli dal menu (o spegni HOLD).

## Pannello

| Fila | Pad | Tasti |
|---|---|---|
| Alto (5-8) | suoni: Kick, Snare, Clap, Open Hat | Q W E R |
| Basso (1-4) | rullata 1/1, 1/2, 1/4, 1/8 | A S D F |

A sinistra i quattro tasti **LINK**, **1.2.3.4.**, **HOLD** e **ROLL**.

- **ROLL spento:** i pad 5-8 fanno un colpo solo e non restano accesi; i pad 1-4 suonano Crash, Tom, Rimshot e Closed Hat (il Closed Hat chiude l'Open Hat). Con il tasto destro su un pad 1-4 (ROLL spento) puoi caricare un tuo suono al posto di quello originale. Come sui pad 5-8, il tasto destro offre anche Rullata 2 e 4 / Levare per quel suono. Su ogni pad il tasto destro ha anche **Volume del suono**: scrivi una percentuale (100 = originale) per abbassare i campioni troppo forti.
- **ROLL acceso:** un pad 5-8 sceglie il suono senza suonarlo; tieni premuto un pad 1-4 per la rullata.

## Loop

**LOOP** funziona come l'Overdub dell'RMX-1000 e richiede LINK. Premilo e suona un pad: il primo colpo fa partire un loop di 4 battiti in 16 passi numerati da 1 a 16, allineati al battere: il "1" e' il primo quarto che hai segnato con 1.2.3.4. Ogni pad che suoni mentre gira si aggiunge; i colpi vengono agganciati al passo piu' vicino (una rullata 1/8 si fonde due colpi per passo), e anche le rullate si registrano come colpi singoli. Nella griglia ogni passo mostra un mini pannello con i pad che suonano; il riquadro bianco e' il passo in corso.

**EDIT** (accanto a LOOP) cambia a ogni clic: spento, **MUTE** (il pad che premi silenzia o riattiva il suo suono nel loop, contorno vuoto), **DELETE** (toglie quel suono dal loop). Con EDIT acceso i pad non suonano. Spegnendo LOOP il registrato resta in memoria; tasto destro su LOOP: *Cancella il loop registrato*.

Nel LOOP con ROLL spento, il primo tocco su un suono diverso da quello di prima lo sceglie soltanto: non suona e non si registra. Dal secondo tocco suona e si registra. Se un colpo dal vivo cade dove il loop ha già quel suono, non si raddoppia.

## Hold

Premendo **HOLD** si accende anche ROLL: la rullata resta anche dopo aver rilasciato il passo, e i suoni si sommano: Kick, premi 1/1; poi Clap, premi 1/2. Per toglierne uno, sceglilo e ripremi il suo passo. Spegnendo ROLL i cicli continuano e puoi suonarci sopra dei colpi singoli. Ripremi **HOLD** (o Spazio) per fermare tutto.

Senza rekordbox (Link) il BPM si imposta con il campo e i tasti - e + in alto.

## Tastiera

Il tasto **?** nella barra del titolo mostra l'elenco. Oltre ai pad: Spazio HOLD, Invio 1.2.3.4., **Z X C** pitch (-1, azzera, +1), **V B** volume (giù, su).

Manopole: K7 Filtro (passa-basso a sinistra, passa-alto a destra, spento al centro), K1 Echo, K2 Ripetizioni, K3 Tempo echo, K4 Riverbero, K5 Volume, K6 Pitch, K8 Riser; K7 è libera. La finestra si può ridimensionare.

**Pitch:** al centro (tacca) è neutro; a destra sale, a sinistra scende, a semitoni fino a un'ottava. Doppio clic per azzerare.

**Manopole del controller:** premi **MIDI Learn**, trascina la manopola a schermo, poi gira quella fisica per qualche scatto. L'app riconosce se è con fine corsa (segue la posizione) o infinita (orario aumenta, antiorario diminuisce). Se sbaglia: tasto destro sulla manopola a schermo e scegli il tipo.

## Tempo

I pallini scorrono, e le rullate si agganciano alla griglia, solo quando il tasto **LINK** è acceso (collegato a rekordbox; mentre aspetta compare *In attesa di rekordbox...*). Senza, tutto parte appena premi. Il tasto **1.2.3.4.** (battere) serve solo con LINK.

## Ritardo

La riga in basso mostra driver, buffer e latenza. La latenza è quella **totale** dichiarata dal driver, non solo il buffer: FL Studio ASIO passa per l'audio di Windows e ne aggiunge molta. In **Audio/MIDI** puoi provare *Windows Audio (Low Latency Mode)* o *(Exclusive Mode)*. Per rispondere in fretta serve un buffer di 128-256 campioni (**Audio/MIDI** o pannello del driver). Driver generici come ASIO4ALL o FL Studio ASIO possono avere buffer alti: controlla il loro pannello. **Ritardo**: da 0 a 200 ms, parti da 0; fa suonare i colpi più tardi, utile se rekordbox risponde con un suo ritardo.

## Suoni propri

I suoni di serie sono sintetizzati, in stile anni '80: non sono campioni di una batteria elettronica.

Tasto destro su un pad > **Carica suono...** (WAV, AIFF, FLAC, OGG, MP3; mono, massimo 10 secondi). L'app ricorda il percorso del file: non spostarlo.

## Riser

Manopola **Riser**: a zero tace, girandola salgono volume e filtro del rumore. Al drop riportala a zero.

## Comandi

Spazio: Hold. Invio: 1.2.3.4. **La tastiera funziona solo quando RollDeck è in primo piano.**

Echo, riverbero e pitch agiscono sui suoni di RollDeck. **MIDI Learn:** non ci sono assegnazioni predefinite; premi **MIDI Learn**, clicca un pad, muovi il controller, e ripremi **MIDI Learn** per salvare.

## Compilazione

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Usa JUCE (AGPLv3 / commerciale) e Ableton Link (GPLv2+ / commerciale). Per distribuire l'app vanno rispettate quelle licenze.
