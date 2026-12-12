// Motore audio di RollDeck: C++ puro, senza dipendenze, testabile offline.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <algorithm>

namespace rd
{
enum Pad { Kick, Snare, Clap, HiHat, PitchRoll, Noise, NumPads };

enum Knob { RollLevel, MasterLevel, NumKnobs };

// Passo delle rullate, in battiti.
constexpr std::array<double, 4> divisions { 1.0, 0.5, 0.25, 0.125 };
constexpr std::array<const char*, 4> divisionNames { "1/1", "1/2", "1/4", "1/8" };

struct Controls
{
    std::array<std::atomic<bool>, NumPads> pad {};      // mouse e tastiera
    std::array<std::atomic<bool>, NumPads> midiPad {};  // controller MIDI
    std::array<std::atomic<float>, NumKnobs> knob {};
    std::atomic<int> rollDivision { 2 };   // indice in divisions

    Controls()
    {
        knob[RollLevel] = 0.8f;
        knob[MasterLevel] = 0.85f;
    }
};

constexpr double pi = 3.14159265358979323846;

// Filtro a stato variabile (TPT).
struct Svf
{
    float ic1 = 0, ic2 = 0, g = 0.1f, k = 1.4f;
    float low = 0, band = 0, high = 0;

    void set (double freq, double sr, float q = 0.707f)
    {
        g = (float) std::tan (pi * std::clamp (freq, 20.0, sr * 0.45) / sr);
        k = 1.0f / q;
    }
    void process (float x)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + g * a1 * v3;
        const float v2 = ic2 + g * v1;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        low = v2;
        band = v1;
        high = x - k * v1 - v2;
    }
};

struct Random
{
    uint32_t s = 0x1234567u;
    float next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (float) (int32_t) s * (1.0f / 2147483648.0f);
    }
};

// Percussioni sintetizzate (nessun campione esterno).
struct DrumVoice
{
    int type = -1;
    double t = 0, phase = 0, pitch = 1.0;
    Svf filter;
    Random rnd;

    void trigger (int newType, double newPitch, double sr)
    {
        type = newType;
        t = 0;
        phase = 0;
        pitch = newPitch;
        filter = {};
        if (type == Kick) filter.set (8000, sr);
        else if (type == Clap) filter.set (1200 * pitch, sr, 1.2f);
        else if (type == HiHat) filter.set (7500 * pitch, sr);
        else filter.set (1800 * pitch, sr);
    }

    float next (double sr)
    {
        if (type < 0) return 0.0f;
        const double dt = 1.0 / sr;
        float out = 0;
        if (type == Kick)
        {
            phase += 2 * pi * (48.0 + 130.0 * std::exp (-t * 32.0)) * pitch * dt;
            out = (float) (std::sin (phase) * std::exp (-t * 9.0));
        }
        else if (type == Clap)
        {
            filter.process (rnd.next());
            const double env = t < 0.03 ? std::exp (-std::fmod (t, 0.01) * 300.0) : std::exp (-(t - 0.03) * 22.0);
            out = filter.band * (float) env * 1.3f;
        }
        else if (type == HiHat)
        {
            filter.process (rnd.next());
            out = filter.high * (float) std::exp (-t * 55.0) * 0.7f;
        }
        else // Snare e PitchRoll
        {
            filter.process (rnd.next());
            phase += 2 * pi * 185.0 * pitch * dt;
            out = filter.high * (float) std::exp (-t * 18.0) * 0.65f
                + (float) (std::sin (phase) * std::exp (-t * 24.0)) * 0.55f;
        }
        t += dt;
        if (t > 0.6) type = -1;
        return out;
    }
};

class Engine
{
public:
    Controls controls;

    void prepare (double newSampleRate)
    {
        sr = newSampleRate;
        voices = {};
        held = {};
        noiseGain = 0;
        noiseFilter = {};
    }

    // beat: posizione musicale del primo campione; bpm: tempo corrente.
    void process (float* const* out, int numOut, int numSamples, double beat, double bpm)
    {
        if (sr <= 0 || numOut <= 0) return;
        bpm = std::clamp (bpm, 40.0, 250.0);
        const double beatInc = bpm / (60.0 * sr);
        const double samplesPerBeat = sr * 60.0 / bpm;

        std::array<bool, NumPads> on {};
        for (size_t p = 0; p < NumPads; ++p)
            on[p] = controls.pad[p].load (std::memory_order_relaxed) || controls.midiPad[p].load (std::memory_order_relaxed);

        const float rollLevel = controls.knob[RollLevel], master = controls.knob[MasterLevel];
        const double rollStep = divisions[(size_t) std::clamp (controls.rollDivision.load(), 0, 3)];
        const float smooth = (float) (1.0 - std::exp (-1.0 / (0.004 * sr)));

        for (int i = 0; i < numSamples; ++i, beat += beatInc)
        {
            // Rullate di percussioni, agganciate alla griglia del tempo.
            float drums = 0;
            for (int p = Kick; p <= PitchRoll; ++p)
            {
                const auto idx = (size_t) p;
                if (! on[idx]) { held[idx] = false; continue; }

                const double step = std::floor (beat / rollStep);
                bool fire = false;
                if (! held[idx])
                {
                    held[idx] = true;
                    heldSince[idx] = beat;
                    lastStep[idx] = step;
                    // premuto appena dopo il colpo: suona subito, altrimenti al prossimo
                    fire = (beat - step * rollStep) * samplesPerBeat < 0.07 * sr;
                }
                else if (step > lastStep[idx] || step < lastStep[idx] - 1)
                {
                    lastStep[idx] = step;
                    fire = true;
                }
                if (fire)
                {
                    const double pitch = p == PitchRoll ? std::pow (2.0, std::min (beat - heldSince[idx], 8.0) / 8.0 * 1.5) : 1.0;
                    voices[(size_t) nextVoice].trigger (p, pitch, sr);
                    nextVoice = (nextVoice + 1) % (int) voices.size();
                    ++hits;
                }
            }
            for (auto& v : voices)
                drums += v.next (sr);

            // Rumore bianco con filtro che sale finche' si tiene premuto.
            noiseGain += ((on[Noise] ? 1.0f : 0.0f) - noiseGain) * smooth;
            float noise = 0;
            if (on[Noise] && ! held[Noise]) { held[Noise] = true; heldSince[Noise] = beat; }
            if (! on[Noise]) held[Noise] = false;
            if (noiseGain > 1.0e-4f)
            {
                if ((i & 15) == 0)
                    noiseFilter.set (300.0 * std::pow (30.0, std::clamp ((beat - heldSince[Noise]) / 16.0, 0.0, 1.0)), sr, 1.5f);
                noiseFilter.process (random.next());
                noise = noiseFilter.high * noiseGain * 0.35f;
            }

            const float y = limit ((drums + noise) * rollLevel * master);
            for (int c = 0; c < std::min (numOut, 2); ++c)
                out[c][i] = y;
        }

        for (int c = 2; c < numOut; ++c)
            std::fill (out[c], out[c] + numSamples, 0.0f);
    }

    // Numero di colpi di percussione suonati (per i test).
    int hits = 0;

private:
    // Trasparente sotto 0.8, poi satura senza superare 1.
    static float limit (float x)
    {
        const float a = std::abs (x);
        if (! std::isfinite (x)) return 0.0f;
        if (a <= 0.8f) return x;
        return std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
    }

    double sr = 0;
    int nextVoice = 0;
    float noiseGain = 0;
    std::array<DrumVoice, 8> voices;
    std::array<bool, NumPads> held {};
    std::array<double, NumPads> heldSince {}, lastStep {};
    Svf noiseFilter;
    Random random;
};
} // namespace rd
