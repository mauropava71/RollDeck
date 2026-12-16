#include "Engine.h"
#include "MidiMap.h"
#include "Selector.h"
#include <cstdio>
#include <string>
#include <vector>

namespace
{
constexpr double sr = 48000.0, bpm = 128.0;
constexpr int block = 256;
int failures = 0;

void check (bool ok, const std::string& what)
{
    if (! ok) { std::printf ("FALLITO: %s\n", what.c_str()); ++failures; }
}

struct Rig
{
    rd::Engine engine;
    double beat = 0;
    float peak = 0;
    bool finite = true;
    std::vector<float> l = std::vector<float> (block), r = l;

    Rig() { engine.prepare (sr); }

    // Ritorna l'energia RMS dell'uscita su "seconds" secondi.
    double run (double seconds)
    {
        double sum = 0;
        const int blocks = (int) (seconds * sr / block);
        for (int b = 0; b < blocks; ++b)
        {
            float* outs[] { l.data(), r.data() };
            engine.process (outs, 2, block, beat, bpm);
            beat += block * bpm / (60.0 * sr);
            for (float x : l)
            {
                finite = finite && std::isfinite (x);
                peak = std::max (peak, std::abs (x));
                sum += (double) x * x;
            }
        }
        return std::sqrt (sum / std::max (1, blocks * block));
    }
};
} // namespace

int main()
{
    for (int p = 0; p < rd::NumPads; ++p)
    {
        const auto name = "pad " + std::to_string (p);
        Rig rig;
        check (rig.run (1.0) < 1.0e-6, name + ": a riposo deve tacere");
        rig.engine.controls.roll[(size_t) p] = rd::defaultStep;
        check (rig.run (3.0) > 0.005, name + ": nessun suono");
        rig.engine.controls.roll[(size_t) p] = -1;
        rig.run (3.0);
        check (rig.run (1.0) < 1.0e-4, name + ": non si spegne");
        check (rig.finite && rig.peak <= 1.0f, name + ": uscita fuori scala");
    }

    {
        // 128 BPM, rullata 1/4 di battito per 8 battiti = 32 colpi
        Rig rig;
        rig.engine.controls.roll[rd::Kick] = rd::defaultStep;
        rig.run (8 * 60.0 / bpm);
        check (std::abs (rig.engine.hits - 32) <= 1, "tempo della rullata: " + std::to_string (rig.engine.hits));
    }
    for (const auto knob : { rd::EchoAmount, rd::ReverbAmount })
    {
        const auto name = std::string (knob == rd::EchoAmount ? "echo" : "riverbero");
        Rig rig;
        rig.engine.controls.knob[knob] = 1.0f;
        rig.engine.controls.roll[rd::Snare] = rd::defaultStep;
        rig.run (2.0);
        rig.engine.controls.roll[rd::Snare] = -1;
        rig.run (0.65);
        check (rig.run (0.5) > 1.0e-3, name + ": manca la coda");
        rig.run (20.0);
        check (rig.run (1.0) < 1.0e-3, name + ": la coda non si spegne");
    }
    {
        constexpr int note = 10 * 256 + 36, cc = 256 + 128 + 70;
        const auto targets = [] (const rd::MidiMap& m, int code)
        {
            std::vector<int> found;
            m.forEachTarget (code, [&found] (int t) { found.push_back (t); });
            return found;
        };
        rd::MidiMap map;
        check (targets (map, note).empty() && targets (map, 256 + 128 + 1).empty(), "MIDI: niente di predefinito");
        check (! map.learn (rd::MidiMap::numButtons, note), "MIDI: le manopole non accettano note");
        check (map.learn (0, note) && targets (map, note) == std::vector<int> { 0 }, "MIDI: pad imparato");
        check (map.learn (rd::MidiMap::numButtons + rd::Pitch, cc)
                   && targets (map, cc) == std::vector<int> { rd::MidiMap::numButtons + rd::Pitch }, "MIDI: manopola imparata");

        check (map.learn (rd::MidiMap::holdTarget, 36) && targets (map, 36) == std::vector<int> { rd::MidiMap::holdTarget },
               "MIDI: Hold accetta una nota");

        check (map.learn (rd::MidiMap::rollTarget, 37) && targets (map, 37) == std::vector<int> { rd::MidiMap::rollTarget },
               "MIDI: Roll accetta una nota");

        check (rd::detectEncoder ({ 1, 1, 1, 1 }) == rd::TwosComplement, "encoder: orario 1/127");
        check (rd::detectEncoder ({ 127, 127, 126 }) == rd::TwosComplement, "encoder: antiorario 1/127");
        check (rd::detectEncoder ({ 65, 65, 63 }) == rd::Offset, "encoder: 65/63");
        check (rd::detectEncoder ({ 1, 2, 3, 4 }) == rd::Absolute, "encoder: assoluta dal minimo");
        check (rd::detectEncoder ({ 62, 63, 64, 65 }) == rd::Absolute, "encoder: assoluta al centro");
        check (rd::encoderDelta (rd::TwosComplement, 1) == 1 && rd::encoderDelta (rd::TwosComplement, 127) == -1
                   && rd::encoderDelta (rd::TwosComplement, 3) == 3, "encoder: passi 1/127");
        check (rd::encoderDelta (rd::Offset, 65) == 1 && rd::encoderDelta (rd::Offset, 63) == -1, "encoder: passi 65/63");
        check (rd::pitchSemitones (0.5f) == 0 && rd::pitchSemitones (64.0f / 127.0f) == 0 && rd::pitchSemitones (0.0f) == -12
                   && rd::pitchSemitones (1.0f) == 12, "pitch: semitoni");
    }
    {
        check (rd::pitchFactor (0.5f) == 1.0 && std::abs (rd::pitchFactor (1.0f) - 2.0) < 1.0e-9
                   && std::abs (rd::pitchFactor (0.0f) - 0.5) < 1.0e-9, "pitch: un'ottava giu' e su");
        const auto crossings = [] (double pitch)
        {
            rd::DrumVoice voice;
            voice.trigger (rd::Kick, pitch, sr);
            int count = 0;
            float last = 0;
            for (int i = 0; i < 9600; ++i)
            {
                const float x = voice.next (sr);
                if (x * last < 0) ++count;
                if (x != 0) last = x;
            }
            return count;
        };
        check (crossings (2.0) > crossings (1.0) && crossings (1.0) > crossings (0.5), "pitch: il kick deve cambiare intonazione");
    }
    for (bool free : { false, true })
    {
        const std::string mode = free ? "subito: " : "a griglia: ";
        Rig rig;
        auto& c = rig.engine.controls;
        rd::Selector sel (c);
        c.freeMode = free;
        const auto hitsIn = [&rig] (double beats)
        {
            const int before = rig.engine.hits;
            rig.run (beats * 60.0 / bpm);
            return rig.engine.hits - before;
        };
        const auto tap = [&] (int p)
        {
            sel.pressSound (p);
            rig.run (0.05);
            sel.releaseSound (p);
            rig.run (0.05);
        };
        rig.run (0.13);
        check (! sel.rollOn() && ! sel.soundLit (rd::Kick) && hitsIn (4.0) == 0, mode + "all'avvio tutto spento");

        // ROLL spento: colpo solo, niente resta acceso, i passi non fanno nulla
        sel.pressSound (rd::Kick);
        check (sel.soundLit (rd::Kick), mode + "acceso mentre premuto");
        check (hitsIn (4.0) == 1, mode + "colpo singolo");
        sel.releaseSound (rd::Kick);
        check (! sel.soundLit (rd::Kick), mode + "il suono non resta acceso");
        sel.pressStep (1);
        check (c.roll[rd::Kick] == -1 && hitsIn (4.0) == 0, mode + "senza ROLL i passi non suonano");
        sel.releaseStep (1);

        // ROLL acceso: il suono si sceglie in silenzio e suona solo coi passi
        sel.setRoll (true);
        tap (rd::Kick);
        check (sel.soundLit (rd::Kick) && hitsIn (4.0) == 0, mode + "ROLL: scegliere non suona");
        sel.pressStep (1);
        rig.run (1.0);
        int n = hitsIn (8.0);
        check (n >= 7 && n <= 9, mode + "rullata 1/1, colpi " + std::to_string (n));
        sel.pressStep (3);
        rig.run (1.0);
        n = hitsIn (8.0);
        check (n >= 15 && n <= 17, mode + "vince l'ultimo passo premuto, colpi " + std::to_string (n));
        sel.releaseStep (3);
        sel.releaseStep (1);
        rig.run (1.0);
        check (hitsIn (8.0) == 0 && ! c.playing, mode + "rilasciato si ferma");

        // Hold accende anche ROLL
        sel.setRoll (false);
        sel.setHold (true);
        check (sel.rollOn(), mode + "Hold accende ROLL");
        sel.pressStep (1);
        sel.releaseStep (1);
        tap (rd::Clap);
        sel.pressStep (3);
        sel.releaseStep (3);
        rig.run (1.0);
        n = hitsIn (8.0);
        check (n >= 22 && n <= 26, mode + "Hold: kick 1/1 + clap 1/2, colpi " + std::to_string (n));
        sel.setRoll (false);
        check (c.roll[rd::Kick] == 1 && c.roll[rd::Clap] == 3, mode + "Hold: spegnendo ROLL i cicli restano");
        rig.run (0.2);
        sel.setRoll (true);
        sel.pressStep (3);
        sel.releaseStep (3);
        check (c.roll[rd::Clap] == -1 && c.roll[rd::Kick] == 1, mode + "Hold: stesso passo toglie il suono");
        sel.setHold (false);
        rig.run (1.0);
        check (hitsIn (8.0) == 0 && c.roll[rd::Kick] == -1, mode + "spegnendo Hold si ferma tutto");

        sel.toggleLatch (rd::OpenHat, 2);
        check (c.roll[rd::OpenHat] == 2, mode + "Levare dal menu");
        sel.toggleLatch (rd::OpenHat, 2);
        check (c.roll[rd::OpenHat] == -1, mode + "Levare tolto");
    }
    {
        // pad 1-4 senza ROLL: colpi singoli, e il Closed Hat chiude l'Open Hat
        for (int x = 0; x < rd::NumExtras; ++x)
        {
            Rig rig;
            rig.run (0.05);
            rig.engine.controls.tap[(size_t) (rd::NumPads + x)] = true;
            const double e = rig.run (0.2);
            check (rig.engine.hits == 1 && e > 1.0e-3, "extra " + std::to_string (x) + " suona");
        }
        {
            // suono personalizzato su un pad senza ROLL
            Rig rig;
            rd::Sample sample;
            sample.data.assign (4800, 0.5f);
            sample.rate = 48000.0;
            rig.engine.controls.sample[rd::Tom] = &sample;
            rig.run (0.05);
            rig.engine.controls.tap[rd::Tom] = true;
            check (rig.run (0.05) > 0.3, "extra con suono personalizzato");
        }
        {
            // il Rimshot rulla in levare dal menu, come gli altri suoni
            Rig rig;
            rd::Selector sel (rig.engine.controls);
            rig.engine.controls.freeMode = true;
            sel.toggleLatch (rd::Rimshot, 2);
            const int before = rig.engine.hits;
            rig.run (1.0);
            check (rig.engine.hits - before >= 1, "Rimshot rulla in levare");
            sel.toggleLatch (rd::Rimshot, 2);
            check (rig.engine.controls.roll[rd::Rimshot] == -1 && sel.selectedSound() == -1, "Rimshot: levare tolto, nessun suono scelto");
        }
        {
            // accendendo ROLL le rullate dei suoni dei pad 1-4 si fermano
            Rig rig;
            rd::Selector sel (rig.engine.controls);
            sel.toggleLatch (rd::Tom, 2);
            check (rig.engine.controls.roll[rd::Tom] == 2, "Tom rulla");
            sel.setRoll (true);
            check (rig.engine.controls.roll[rd::Tom] == -1, "ROLL acceso ferma le rullate dei pad 1-4");
        }
        {
            // con ROLL il filtro agisce solo sul suono scelto
            const auto level = [] (bool roll)
            {
                Rig rig;
                rd::Selector sel (rig.engine.controls);
                sel.setRoll (roll);
                if (roll) sel.pressSound (rd::Kick);
                sel.releaseSound (rd::Kick);
                rig.engine.controls.knob[rd::Filter] = 0.0f; // passa-basso stretto
                rig.run (0.05);
                rig.engine.controls.tap[rd::OpenHat] = true; // un suono non scelto
                return rig.run (0.2);
            };
            check (level (true) > level (false) * 3.0, "ROLL: il filtro non tocca gli altri suoni");
        }
        const auto tail = [] (bool closed)
        {
            Rig rig;
            rig.run (0.05);
            rig.engine.controls.tap[rd::OpenHat] = true;
            rig.run (0.1);
            if (closed) rig.engine.controls.tap[rd::ClosedHat] = true;
            rig.run (0.3); // il Closed Hat suona e finisce
            return rig.run (0.2);
        };
        check (tail (true) < tail (false) * 0.2, "il Closed Hat chiude l'Open Hat");
    }

    {
        // LOOP: il primo colpo avvia, 16 passi = 4 battiti allineati al battere, si ripete e si puo' silenziare o togliere
        Rig rig;
        auto& c = rig.engine.controls;
        c.loopOn = true;
        rig.run (0.5 * 60.0 / bpm); // attesa: niente succede da solo
        check (rig.engine.hits == 0 && c.loopPlayhead == -1, "LOOP: in attesa del primo colpo");
        c.tap[rd::Kick] = true;
        rig.run (0.02);
        check (c.loopPlayhead >= 0, "LOOP: parte col primo colpo");
        int steps = 0;
        for (const auto& m : c.loopMask) steps += (m.load() & (1 << rd::Kick)) ? 1 : 0;
        check (steps == 1, "LOOP: il colpo e' registrato su un passo, " + std::to_string (steps));
        const int before = rig.engine.hits;
        rig.run (12.0 * 60.0 / bpm); // 3 giri
        const int replayed = rig.engine.hits - before;
        check (replayed >= 2 && replayed <= 3, "LOOP: il kick si ripete a ogni giro, " + std::to_string (replayed));
        {
            // una rullata 1/1 sul battere cade sui numeri (passi 0, 4, 8, 12), mai sul levare
            Rig roll;
            roll.engine.controls.loopOn = true;
            roll.run (0.2);
            roll.engine.controls.roll[rd::Kick] = 1;
            roll.run (8.0 * 60.0 / bpm);
            int ok = 0, bad = 0;
            for (int s = 0; s < 16; ++s)
                if (roll.engine.controls.loopMask[(size_t) s].load() & (1 << rd::Kick)) (s % 4 == 0 ? ok : bad)++;
            check (ok == 4 && bad == 0, "LOOP: rullata 1/1 sul battere, " + std::to_string (ok) + "/" + std::to_string (bad));
        }
        c.loopMuteRequest[rd::Kick] = true;
        rig.run (0.01);
        const int mutedFrom = rig.engine.hits;
        rig.run (8.0 * 60.0 / bpm);
        check (rig.engine.hits == mutedFrom, "LOOP: MUTE tace");
        c.loopMuteRequest[rd::Kick] = true;
        rig.run (0.01);
        const int unmutedFrom = rig.engine.hits;
        rig.run (8.0 * 60.0 / bpm);
        check (rig.engine.hits - unmutedFrom >= 1, "LOOP: MUTE di nuovo riattiva");
        c.loopDeleteRequest[rd::Kick] = true;
        rig.run (0.01);
        const int deletedFrom = rig.engine.hits;
        rig.run (8.0 * 60.0 / bpm);
        check (rig.engine.hits == deletedFrom, "LOOP: DELETE toglie il suono");
        c.loopOn = false;
        c.tap[rd::Snare] = true;
        rig.run (0.3);
        int total = 0;
        for (const auto& m : c.loopMask) total += m.load();
        check (total == 0, "LOOP spento: i colpi non si registrano");
        // senza Link (modo libero) il loop non registra
        c.loopOn = true;
        c.freeMode = true;
        c.tap[rd::Clap] = true;
        rig.run (0.3);
        total = 0;
        for (const auto& m : c.loopMask) total += m.load();
        check (total == 0 && c.loopPlayhead == -1, "LOOP: senza Link non registra");
    }

    {
        // una rullata dal vivo sopra il loop registrato non raddoppia i colpi
        Rig rig;
        auto& c = rig.engine.controls;
        c.loopOn = true;
        rig.run (0.2);
        c.roll[rd::Kick] = 1; // 1/1: un colpo per battito
        rig.run (8.0 * 60.0 / bpm); // il primo giro si registra
        const int before = rig.engine.hits;
        rig.run (8.0 * 60.0 / bpm);
        const int second = rig.engine.hits - before;
        check (second >= 7 && second <= 9, "LOOP: rullata sopra il loop senza raddoppi, colpi " + std::to_string (second));
    }
    {
        // volume del suono
        const auto level = [] (float gain)
        {
            Rig rig;
            rd::Sample sample;
            sample.data.assign (4800, 0.5f);
            sample.rate = 48000.0;
            rig.engine.controls.sample[rd::Tom] = &sample;
            rig.engine.controls.soundGain[rd::Tom] = gain;
            rig.run (0.05);
            rig.engine.controls.tap[rd::Tom] = true;
            return rig.run (0.05);
        };
        const double full = level (1.0f), half = level (0.5f);
        check (half > full * 0.4 && half < full * 0.6, "volume del suono: 50% dimezza il livello");
    }

    {
        // tutto insieme, a livelli massimi
        Rig rig;
        for (auto& k : rig.engine.controls.knob) k = 1.0f;
        for (auto& p : rig.engine.controls.roll) p = rd::defaultStep;
        rig.run (20.0);
        check (rig.finite && rig.peak <= 1.0f, "tutto insieme: uscita fuori scala");
    }

    std::printf (failures == 0 ? "Tutti i test superati\n" : "%d test falliti\n", failures);
    return failures == 0 ? 0 : 1;
}
