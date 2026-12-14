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
        check (! sel.soundLit (rd::Kick) && ! sel.stepLit (1) && hitsIn (4.0) == 0, mode + "all'avvio tutto spento");

        sel.pressSound (rd::Kick);
        sel.releaseSound (rd::Kick);
        check (hitsIn (4.0) == 1 && sel.soundLit (rd::Kick), mode + "colpo singolo, il suono resta scelto");

        // i passi valgono solo finche' tenuti
        sel.pressStep (1);
        check (sel.stepLit (1), mode + "passo acceso mentre premuto");
        rig.run (1.0);
        int n = hitsIn (8.0);
        check (n >= 7 && n <= 9, mode + "rullata 1/1, colpi " + std::to_string (n));
        sel.pressStep (3);
        rig.run (1.0);
        n = hitsIn (8.0);
        check (n >= 15 && n <= 17, mode + "vince l'ultimo passo premuto, colpi " + std::to_string (n));
        sel.releaseStep (3);
        check (c.roll[rd::Kick] == 1, mode + "rilasciato torna al passo ancora tenuto");
        sel.releaseStep (1);
        rig.run (1.0);
        check (hitsIn (8.0) == 0 && ! c.playing && ! sel.stepLit (1), mode + "rilasciato si ferma");

        // Hold: restano, ognuno col suo passo
        sel.setHold (true);
        sel.pressStep (1);
        sel.releaseStep (1);
        tap (rd::Clap);
        sel.pressStep (3);
        sel.releaseStep (3);
        rig.run (1.0);
        n = hitsIn (8.0);
        check (n >= 22 && n <= 26, mode + "Hold: kick 1/1 + clap 1/2, colpi " + std::to_string (n));
        sel.pressStep (3);
        sel.releaseStep (3);
        check (c.roll[rd::Clap] == -1 && c.roll[rd::Kick] == 1, mode + "Hold: stesso passo toglie il suono");
        sel.setHold (false);
        rig.run (1.0);
        check (hitsIn (8.0) == 0 && c.roll[rd::Kick] == -1, mode + "spegnendo Hold si ferma tutto");

        // menu: 2 e 4 e Levare restano finche' non li togli
        sel.toggleLatch (rd::OpenHat, 2);
        check (c.roll[rd::OpenHat] == 2, mode + "Levare dal menu");
        sel.toggleLatch (rd::OpenHat, 2);
        check (c.roll[rd::OpenHat] == -1, mode + "Levare tolto");
    }
    {
        Rig rig;
        auto& c = rig.engine.controls;
        rd::Selector sel (c);
        sel.setLive (true);
        sel.pressSound (rd::Snare);
        check (sel.soundLit (rd::Snare), "Live: acceso mentre premuto");
        sel.releaseSound (rd::Snare);
        check (! sel.soundLit (rd::Snare), "Live: il suono non resta scelto");
        sel.pressStep (4);
        check (c.roll[rd::Snare] == -1, "Live: il passo da solo non suona");
        sel.pressSound (rd::Kick);
        check (c.roll[rd::Kick] == 4, "Live: suono + passo tenuti = rullata");
        sel.releaseSound (rd::Kick);
        check (c.roll[rd::Kick] == -1, "Live: rilasciato il suono si ferma");
        sel.releaseStep (4);
        sel.setHold (true);
        sel.pressSound (rd::Kick);
        sel.pressStep (4);
        sel.releaseStep (4);
        sel.releaseSound (rd::Kick);
        check (c.roll[rd::Kick] == 4, "Live con Hold: la rullata resta");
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
