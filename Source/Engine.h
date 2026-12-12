// Motore audio di RollDeck: C++ puro, senza dipendenze, testabile offline.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rd
{
enum Pad
{
    Kick, Snare, Clap, HiHat, PitchRoll,
    Loop1, Loop2, Loop4, Loop8,
    Noise, Tremolo, HpfEcho, LpfEcho, CrushEcho,
    Delay, Spiral, DubEcho, Reverb, Shimmer,
    NumPads
};
constexpr int firstMixerFx = Delay;

enum Knob { RollLevel, FxLevel, FxFeedback, MasterLevel, NumKnobs };

// Durate selezionabili, in battiti.
constexpr std::array<double, 5> divisions { 1.0, 0.5, 0.25, 0.125, 0.75 };
constexpr std::array<const char*, 5> divisionNames { "1/1", "1/2", "1/4", "1/8", "3/4" };

struct Controls
{
    std::array<std::atomic<bool>, NumPads> pad {};      // mouse e tastiera
    std::array<std::atomic<bool>, NumPads> midiPad {};  // controller MIDI
    std::array<std::atomic<float>, NumKnobs> knob {};
    std::atomic<int> rollDivision { 2 };   // indice in divisions (0..3)
    std::atomic<int> fxDivision { 4 };     // indice in divisions
    std::atomic<bool> useInput { false };  // elabora l'ingresso audio
    std::atomic<bool> passDry { false };   // rimanda in uscita anche l'ingresso pulito

    Controls()
    {
        knob[RollLevel] = 0.8f;
        knob[FxLevel] = 0.6f;
        knob[FxFeedback] = 0.55f;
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

struct DelayLine
{
    std::vector<float> buf;
    size_t pos = 0;

    void prepare (size_t n) { buf.assign (n, 0.0f); pos = 0; }
    float read (double samples) const
    {
        const double n = (double) buf.size();
        double r = (double) pos - std::clamp (samples, 1.0, n - 2.0);
        if (r < 0) r += n;
        const auto i = (size_t) r;
        const float f = (float) (r - (double) i);
        return buf[i % buf.size()] * (1.0f - f) + buf[(i + 1) % buf.size()] * f;
    }
    void write (float x)
    {
        buf[pos] = x;
        pos = (pos + 1) % buf.size();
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

// Riverbero stereo: 4 comb smorzati + 2 allpass per canale.
struct Reverberator
{
    struct Channel
    {
        std::array<DelayLine, 4> comb;
        std::array<DelayLine, 2> ap;
        std::array<float, 4> damp {};
        std::array<double, 4> combLen {};
        std::array<double, 2> apLen {};
    };
    std::array<Channel, 2> ch;

    void prepare (double sr)
    {
        static constexpr double combs[] { 1116, 1277, 1422, 1617 };
        static constexpr double aps[] { 556, 341 };
        for (size_t c = 0; c < 2; ++c)
        {
            for (size_t i = 0; i < 4; ++i)
            {
                ch[c].combLen[i] = (combs[i] + (double) c * 23) * sr / 44100.0;
                ch[c].comb[i].prepare ((size_t) ch[c].combLen[i] + 4);
                ch[c].damp[i] = 0;
            }
            for (size_t i = 0; i < 2; ++i)
            {
                ch[c].apLen[i] = (aps[i] + (double) c * 23) * sr / 44100.0;
                ch[c].ap[i].prepare ((size_t) ch[c].apLen[i] + 4);
            }
        }
    }

    float process (size_t c, float x, float feedback)
    {
        auto& s = ch[c];
        float sum = 0;
        for (size_t i = 0; i < 4; ++i)
        {
            const float y = s.comb[i].read (s.combLen[i]);
            s.damp[i] = y * 0.7f + s.damp[i] * 0.3f;
            s.comb[i].write (x + s.damp[i] * feedback);
            sum += y;
        }
        sum *= 0.25f;
        for (size_t i = 0; i < 2; ++i)
        {
            const float y = s.ap[i].read (s.apLen[i]);
            s.ap[i].write (sum + y * 0.5f);
            sum = y - sum * 0.5f;
        }
        return sum;
    }
};

// Trasposizione di un'ottava (per lo shimmer): due testine di lettura incrociate.
struct OctaveUp
{
    DelayLine line;
    double phase = 0, window = 2000;

    void prepare (double sr)
    {
        window = sr * 0.05;
        line.prepare ((size_t) window + 8);
        phase = 0;
    }
    float process (float x)
    {
        line.write (x);
        phase += 1.0;
        if (phase >= window) phase -= window;
        const double p2 = std::fmod (phase + window * 0.5, window);
        const auto gain = [this] (double p) { return (float) std::sin (pi * p / window); };
        return line.read (window - phase + 1) * gain (phase) + line.read (window - p2 + 1) * gain (p2);
    }
};

class Engine
{
public:
    Controls controls;

    void prepare (double newSampleRate)
    {
        sr = newSampleRate;
        const auto maxDelay = (size_t) (sr * 2.5);
        for (auto& e : echo)
            for (auto& line : e.line)
                line.prepare (maxDelay);
        for (auto& e : echo)
        {
            e.filter = {};
            e.time = 0;
        }
        for (size_t c = 0; c < 2; ++c)
        {
            history[c].assign ((size_t) (sr * 4.0), 0.0f);
            loop[c].assign ((size_t) (sr * 2.5), 0.0f);
        }
        reverb.prepare (sr);
        shimmerVerb.prepare (sr);
        octave.prepare (sr);
        voices = {};
        held = {};
        gain = {};
        writePos = 0;
        activeLoop = -1;
        loopMix = 0;
        shimmerFeed = 0;
        noiseFilter = {};
    }

    // beat: posizione musicale del primo campione; bpm: tempo corrente.
    // in puo' essere nullptr o avere un solo canale.
    void process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                  double beat, double bpm)
    {
        if (sr <= 0 || numOut <= 0) return;
        bpm = std::clamp (bpm, 40.0, 250.0);
        const double beatInc = bpm / (60.0 * sr);
        const double samplesPerBeat = sr * 60.0 / bpm;

        std::array<bool, NumPads> on {};
        for (size_t p = 0; p < NumPads; ++p)
            on[p] = controls.pad[p].load (std::memory_order_relaxed) || controls.midiPad[p].load (std::memory_order_relaxed);

        const float rollLevel = controls.knob[RollLevel], fxLevel = controls.knob[FxLevel];
        const float feedback = controls.knob[FxFeedback], master = controls.knob[MasterLevel];
        const double rollStep = divisions[(size_t) std::clamp (controls.rollDivision.load(), 0, 3)];
        const double fxBeats = divisions[(size_t) std::clamp (controls.fxDivision.load(), 0, 4)];
        const bool useInput = controls.useInput && in != nullptr && numIn > 0;
        const bool passDry = useInput && controls.passDry;
        const float smooth = (float) (1.0 - std::exp (-1.0 / (0.004 * sr)));

        startOrStopLoop (on, beat, samplesPerBeat);

        for (int i = 0; i < numSamples; ++i, beat += beatInc)
        {
            float input[2] { 0, 0 };
            if (useInput)
            {
                input[0] = in[0][i];
                input[1] = in[numIn > 1 ? 1 : 0][i];
            }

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
            drums *= rollLevel;

            // Rumore bianco con filtro che sale finche' si tiene premuto.
            ramp (Noise, on, smooth);
            float noise = 0;
            if (on[Noise] && ! held[Noise]) { held[Noise] = true; heldSince[Noise] = beat; }
            if (! on[Noise]) held[Noise] = false;
            if (gain[Noise] > 1.0e-4f)
            {
                if ((i & 15) == 0)
                    noiseFilter.set (300.0 * std::pow (30.0, std::clamp ((beat - heldSince[Noise]) / 16.0, 0.0, 1.0)), sr, 1.5f);
                noiseFilter.process (random.next());
                noise = noiseFilter.high * gain[Noise] * rollLevel * 0.35f;
            }

            // Beat repeat di quello che sta passando (ingresso + percussioni).
            float source[2], bus[2];
            for (size_t c = 0; c < 2; ++c)
            {
                source[c] = input[c] + drums + noise;
                history[c][writePos] = source[c];
            }
            writePos = (writePos + 1) % history[0].size();

            loopMix += ((activeLoop >= 0 ? 1.0f : 0.0f) - loopMix) * smooth;
            float looped[2] { 0, 0 };
            if (loopMix > 1.0e-4f && loopLength > 0)
            {
                double phase = std::fmod (beat * samplesPerBeat, (double) loopLength);
                if (phase < 0) phase += (double) loopLength;
                const auto idx = std::min ((size_t) phase, loopLength - 1);
                const double edge = 0.003 * sr;
                const float fade = (float) std::clamp (std::min (phase, (double) loopLength - phase) / edge, 0.0, 1.0);
                for (size_t c = 0; c < 2; ++c)
                    looped[c] = loop[c][idx] * fade;
            }

            // Tremolo: taglio ritmico.
            ramp (Tremolo, on, smooth);
            const double cycle = beat / rollStep - std::floor (beat / rollStep);
            tremGain += ((cycle < 0.5 ? 1.0f : 0.0f) - tremGain) * smooth;
            const float trem = 1.0f - gain[Tremolo] * (1.0f - tremGain);

            for (size_t c = 0; c < 2; ++c)
                bus[c] = (source[c] * (1.0f - loopMix) + looped[c] * loopMix) * trem;

            // Echi e riverberi: la mandata si chiude al rilascio, la coda continua.
            float wet[2] { 0, 0 };
            for (int p = HpfEcho; p <= DubEcho; ++p)
            {
                ramp ((Pad) p, on, smooth);
                processEcho ((Pad) p, i, bus, wet, fxBeats * samplesPerBeat, feedback);
            }

            ramp (Reverb, on, smooth);
            ramp (Shimmer, on, smooth);
            const float mono = (bus[0] + bus[1]) * 0.5f;
            const float shimmerIn = mono * gain[Shimmer] + std::tanh (shimmerFeed) * (0.03f + 0.04f * feedback);
            float shimmerOut = 0;
            for (size_t c = 0; c < 2; ++c)
            {
                wet[c] += reverb.process (c, bus[c] * gain[Reverb], 0.72f + 0.25f * feedback);
                const float s = shimmerVerb.process (c, shimmerIn, 0.82f);
                wet[c] += s;
                shimmerOut += s * 0.5f;
            }
            shimmerFeed = octave.process (shimmerOut);

            // In uscita: quello che si e' generato, piu' l'ingresso solo se richiesto.
            for (size_t c = 0; c < 2; ++c)
            {
                float y = bus[c];
                if (useInput && ! passDry)
                    y -= input[c] * (1.0f - loopMix) * trem;
                y = (y + wet[c] * fxLevel) * master;
                if ((int) c < numOut)
                    out[c][i] = limit (y);
            }
        }

        for (int c = 2; c < numOut; ++c)
            std::fill (out[c], out[c] + numSamples, 0.0f);
    }

    // Numero di colpi di percussione suonati (per i test).
    int hits = 0;

private:
    struct Echo
    {
        std::array<DelayLine, 2> line;
        std::array<Svf, 2> filter;
        std::array<float, 2> crushed {};
        int crushCount = 0;
        double time = 0;
    };

    // Trasparente sotto 0.8, poi satura senza superare 1.
    static float limit (float x)
    {
        const float a = std::abs (x);
        if (! std::isfinite (x)) return 0.0f;
        if (a <= 0.8f) return x;
        return std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
    }

    void ramp (Pad p, const std::array<bool, NumPads>& on, float coeff)
    {
        gain[p] += ((on[p] ? 1.0f : 0.0f) - gain[p]) * coeff;
    }

    void startOrStopLoop (const std::array<bool, NumPads>& on, double beat, double samplesPerBeat)
    {
        int wanted = -1;
        for (int p = Loop8; p >= Loop1; --p)
            if (on[(size_t) p]) { wanted = p; break; }

        if (wanted == activeLoop) return;
        if (wanted >= 0)
        {
            // cattura la fetta che termina sull'ultimo punto di griglia
            const double step = divisions[(size_t) (wanted - Loop1)];
            const size_t size = history[0].size();
            const auto length = std::min ((size_t) (step * samplesPerBeat), loop[0].size());
            const double sinceGrid = (beat - std::floor (beat / step) * step) * samplesPerBeat;
            const auto back = std::min ((size_t) sinceGrid + length, size - 1);
            for (size_t c = 0; c < 2; ++c)
                for (size_t n = 0; n < length; ++n)
                    loop[c][n] = history[c][(writePos + size - back + n) % size];
            loopLength = length;
        }
        activeLoop = wanted;
    }

    void processEcho (Pad p, int i, const float* bus, float* wet, double target, float feedback)
    {
        auto& e = echo[(size_t) (p - HpfEcho)];
        if (p == DubEcho) target *= 1.5;
        if (e.time <= 0) e.time = target;
        // Spiral: mentre e' attivo il ritardo si accorcia e l'intonazione sale.
        if (p == Spiral) target *= 1.0 - 0.5 * (double) gain[Spiral];
        e.time += (target - e.time) * (p == Spiral ? 0.6 / sr : 12.0 / sr);

        const float fb = p == Spiral ? 0.6f + 0.35f * feedback
                       : p == DubEcho ? 0.5f + 0.4f * feedback
                       : 0.25f + 0.65f * feedback;

        if (p == CrushEcho && --e.crushCount <= 0) e.crushCount = 6;

        for (size_t c = 0; c < 2; ++c)
        {
            float y = e.line[c].read (e.time);
            auto& f = e.filter[c];
            if ((i & 31) == 0)
                f.set (p == HpfEcho ? 900 : p == LpfEcho ? 1100 : p == DubEcho ? 1600 : 12000, sr);

            float back = y;
            if (p == HpfEcho) { f.process (y); back = f.high; }
            if (p == LpfEcho) { f.process (y); back = f.low; }
            if (p == DubEcho) { f.process (y); back = std::tanh (f.low * 1.4f) / 1.4f - f.low * 0.02f; }
            if (p == CrushEcho)
            {
                if (e.crushCount == 6) e.crushed[c] = std::trunc (y * 12.0f) / 12.0f;
                back = e.crushed[c];
            }
            if (p == Delay || p == Spiral) back = y;

            e.line[c].write (bus[c] * gain[p] + std::clamp (back * fb, -1.5f, 1.5f));
            wet[c] += back;
        }
    }

    double sr = 0;
    std::array<Echo, 6> echo;   // HPF, LPF, Crush, Delay, Spiral, Dub
    std::array<std::vector<float>, 2> history, loop;
    size_t writePos = 0, loopLength = 0;
    int activeLoop = -1, nextVoice = 0;
    float loopMix = 0, tremGain = 0, shimmerFeed = 0;
    std::array<DrumVoice, 8> voices;
    std::array<bool, NumPads> held {};
    std::array<double, NumPads> heldSince {}, lastStep {};
    std::array<float, NumPads> gain {};
    Reverberator reverb, shimmerVerb;
    OctaveUp octave;
    Svf noiseFilter;
    Random random;
};
} // namespace rd
