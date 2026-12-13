#include "Engine.h"
#include "MidiMap.h"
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
        rig.engine.controls.pad[(size_t) p] = true;
        if (p == rd::Free)
            check (rig.run (3.0) < 1.0e-6, name + ": senza campione deve tacere");
        else
            check (rig.run (3.0) > 0.005, name + ": nessun suono");
        rig.engine.controls.pad[(size_t) p] = false;
        rig.run (3.0);
        check (rig.run (1.0) < 1.0e-4, name + ": non si spegne");
        check (rig.finite && rig.peak <= 1.0f, name + ": uscita fuori scala");
    }

    {
        // 128 BPM, rullata 1/4 di battito per 8 battiti = 32 colpi
        Rig rig;
        rig.engine.controls.pad[rd::Kick] = true;
        rig.run (8 * 60.0 / bpm);
        check (std::abs (rig.engine.hits - 32) <= 1, "tempo della rullata: " + std::to_string (rig.engine.hits));
    }
    for (const auto knob : { rd::EchoAmount, rd::ReverbAmount })
    {
        const auto name = std::string (knob == rd::EchoAmount ? "echo" : "riverbero");
        Rig rig;
        rig.engine.controls.knob[knob] = 1.0f;
        rig.engine.controls.pad[rd::Snare] = true;
        rig.run (2.0);
        rig.engine.controls.pad[rd::Snare] = false;
        rig.run (0.65);
        check (rig.run (0.5) > 1.0e-3, name + ": manca la coda");
        rig.run (20.0);
        check (rig.run (1.0) < 1.0e-3, name + ": la coda non si spegne");
    }
    {
        int step = 0;
        for (int v = 0; v <= 127; ++v) step = rd::divisionForWheel ((float) v / 127.0f, step);
        check (rd::commonSteps[(size_t) step] == 5, "rotella su: 1/8");
        for (int v = 127; v >= 0; --v) step = rd::divisionForWheel ((float) v / 127.0f, step);
        check (step == 0, "rotella giu': 1/1");
        check (rd::divisionForWheel (0.6f, 0) == 2, "rotella: salto diretto");
    }
    {
        constexpr int wheelCc = 256 + 128 + 1, note = 10 * 256 + 36, otherCc = 256 + 128 + 70;
        const auto targets = [] (const rd::MidiMap& m, int code)
        {
            std::vector<int> found;
            m.forEachTarget (code, [&found] (int t) { found.push_back (t); });
            return found;
        };
        rd::MidiMap map;
        check (targets (map, wheelCc) == std::vector<int> { rd::MidiMap::stepTarget }, "MIDI: modulazione senza apprendimento");
        check (targets (map, note).empty(), "MIDI: nessuna nota predefinita");
        check (! map.learn (rd::MidiMap::stepTarget, note), "MIDI: il passo non accetta note");
        check (map.learn (rd::Kick, note) && targets (map, note) == std::vector<int> { rd::Kick }, "MIDI: pad imparato");
        check (map.learn (rd::MidiMap::stepTarget, otherCc) && targets (map, wheelCc) == std::vector<int> { rd::MidiMap::stepTarget }, "MIDI: la modulazione resta attiva");
        check (targets (map, otherCc) == std::vector<int> { rd::MidiMap::stepTarget }, "MIDI: passo imparato");
        rd::MidiMap second;
        second.learn (rd::NumPads + rd::EchoAmount, wheelCc);
        check (targets (second, wheelCc) == std::vector<int> { rd::NumPads + rd::EchoAmount }, "MIDI: modulazione assegnata ad altro");
    }
    {
        const int expected[] { 4, 8, 8, 16, 32, 64 };
        for (int d = 0; d < rd::numSteps; ++d)
        {
            Rig rig;
            rig.engine.controls.rollDivision = d;
            rig.engine.controls.pad[rd::HiHat] = true;
            rig.run (8 * 60.0 / bpm);
            const auto name = std::string (rd::steps[(size_t) d].name);
            check (std::abs (rig.engine.hits - expected[d]) <= 1, "passo " + name + ": " + std::to_string (rig.engine.hits) + " colpi");
            const double phase = std::fmod (rig.engine.lastHitBeat - rd::steps[(size_t) d].offset, rd::steps[(size_t) d].period);
            check (phase < 0.01, "passo " + name + ": colpo fuori griglia");
        }
    }
    {
        // il cambio di passo a meta' battito aspetta il battito successivo
        Rig rig;
        rig.engine.controls.rollDivision = 1; // 1/1
        rig.engine.controls.pad[rd::Kick] = true;
        rig.run (1.3 * 60.0 / bpm);
        const int before = rig.engine.hits;
        rig.engine.controls.rollDivision = 4; // 1/4
        rig.run (0.6 * 60.0 / bpm);
        check (rig.engine.hits == before, "cambio passo: non deve suonare prima del battito");
        rig.run (1.0 * 60.0 / bpm);
        check (rig.engine.hits >= before + 3, "cambio passo: dal battito successivo vale il nuovo");
    }
    {
        rd::Sample custom;
        custom.rate = sr;
        custom.data.assign (4800, 0.5f);
        Rig rig;
        rig.engine.controls.sample[rd::Ride] = &custom;
        rig.engine.controls.pad[rd::Ride] = true;
        check (rig.run (2.0) > 0.01 && rig.finite, "campione caricato: nessun suono");
        rig.engine.controls.pad[rd::Ride] = false;
        rig.run (1.0);
        check (rig.run (1.0) < 1.0e-4, "campione caricato: non si spegne");
    }
    {
        Rig rig;
        rig.engine.controls.knob[rd::Riser] = 0.3f;
        check (rig.run (1.0) > 0.01, "riser: nessun suono");
        rig.engine.controls.knob[rd::Riser] = 1.0f;
        check (rig.run (1.0) > 0.01 && rig.peak <= 1.0f, "riser al massimo");
        rig.engine.controls.knob[rd::Riser] = 0.0f;
        rig.run (1.0);
        check (rig.run (1.0) < 1.0e-4, "riser: a zero deve tacere");
    }
    {
        // tre pad insieme, ognuno col suo passo: 8 + 4 + 8 colpi in 8 battiti
        Rig rig;
        rig.engine.controls.padStep[rd::Kick] = 1;
        rig.engine.controls.padStep[rd::Snare] = 0;
        rig.engine.controls.padStep[rd::HiHat] = 2;
        for (auto p : { rd::Kick, rd::Snare, rd::HiHat }) rig.engine.controls.pad[p] = true;
        rig.run (8 * 60.0 / bpm);
        check (std::abs (rig.engine.hits - 20) <= 2, "passi per pad: " + std::to_string (rig.engine.hits) + " colpi");
        const int before = rig.engine.hits;
        rig.engine.controls.rollDivision = 5; // la rotella non tocca i pad con passo fisso
        rig.run (8 * 60.0 / bpm);
        check (std::abs (rig.engine.hits - before - 20) <= 2, "passi per pad: la rotella non deve cambiarli");
    }
    {
        // modo libero: suona subito anche fuori griglia, poi a intervalli dalla pressione
        Rig rig;
        rig.run (0.3 * 60.0 / bpm);
        rig.engine.controls.freeMode = true;
        rig.engine.controls.rollDivision = 1; // 1/1
        const double pressed = rig.beat;
        rig.engine.controls.pad[rd::Kick] = true;
        rig.run (block / sr * 1.5);
        check (rig.engine.hits == 1 && rig.engine.lastHitBeat - pressed < 0.001, "modo libero: deve suonare subito");
        rig.run (3.2 * 60.0 / bpm);
        const double since = rig.engine.lastHitBeat - pressed;
        check (rig.engine.hits == 4 && std::abs (since - std::round (since)) < 0.01, "modo libero: intervalli dalla pressione");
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
    {
        // tutto insieme, a livelli massimi
        Rig rig;
        for (auto& k : rig.engine.controls.knob) k = 1.0f;
        for (auto& p : rig.engine.controls.pad) p = true;
        rig.run (20.0);
        check (rig.finite && rig.peak <= 1.0f, "tutto insieme: uscita fuori scala");
    }

    std::printf (failures == 0 ? "Tutti i test superati\n" : "%d test falliti\n", failures);
    return failures == 0 ? 0 : 1;
}
