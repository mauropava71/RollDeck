#include "Engine.h"
#include <cstdio>
#include <string>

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
    std::vector<float> in = std::vector<float> (block), l = in, r = in;

    Rig() { engine.prepare (sr); }

    // Ritorna l'energia RMS dell'uscita su "seconds" secondi.
    double run (double seconds, float inputLevel = 0.0f)
    {
        double sum = 0;
        const int blocks = (int) (seconds * sr / block);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i)
                in[(size_t) i] = inputLevel * (float) std::sin (2 * rd::pi * 220.0 * (beat * 60 / bpm + i / sr));
            const float* ins[] { in.data(), in.data() };
            float* outs[] { l.data(), r.data() };
            engine.process (ins, 2, outs, 2, block, beat, bpm);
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
        rig.engine.controls.useInput = true;
        check (rig.run (1.0, 0.5f) < 1.0e-6, name + ": ingresso pulito non deve uscire");
        rig.engine.controls.pad[(size_t) p] = true;
        const double active = rig.run (3.0, 0.5f);
        if (p != rd::Tremolo)
            check (active > 0.005, name + ": nessun suono");
        rig.engine.controls.pad[(size_t) p] = false;
        rig.run (20.0);
        check (rig.run (1.0) < 0.02, name + ": la coda non si spegne");
        check (rig.finite && rig.peak <= 1.0f, name + ": uscita fuori scala");
    }

    {
        // 128 BPM, rullata 1/4 di battito per 8 battiti = 32 colpi
        Rig rig;
        rig.engine.controls.pad[rd::Kick] = true;
        rig.run (8 * 60.0 / bpm);
        check (std::abs (rig.engine.hits - 32) <= 1, "tempo della rullata: " + std::to_string (rig.engine.hits));
    }
    {
        Rig rig;
        rig.engine.controls.useInput = true;
        rig.engine.controls.passDry = true;
        check (rig.run (1.0, 0.5f) > 0.2, "con 'ingresso pulito' il segnale deve passare");
    }
    {
        // tutto insieme, a livelli massimi
        Rig rig;
        rig.engine.controls.useInput = true;
        rig.engine.controls.passDry = true;
        for (auto& k : rig.engine.controls.knob) k = 1.0f;
        for (auto& p : rig.engine.controls.pad) p = true;
        rig.run (20.0, 0.9f);
        check (rig.finite && rig.peak <= 1.0f, "tutto insieme: uscita fuori scala");
    }

    std::printf (failures == 0 ? "Tutti i test superati\n" : "%d test falliti\n", failures);
    return failures == 0 ? 0 : 1;
}
