// Motore audio di RollDeck: C++ puro, senza dipendenze, testabile offline.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace rd
{
// L'ordine segue i pad: fila in basso da sinistra, poi fila in alto.
// Free non ha un suono di serie: serve per un campione dell'utente.
enum Pad { Kick, Snare, Clap, HiHat, OpenHat, Ride, Crash, Free, NumPads };

enum Knob { EchoAmount, EchoFeedback, ReverbAmount, Riser, MasterLevel, Pitch, NumKnobs };

// Passo delle rullate: ogni quanti battiti e con quale sfasamento dal battere.
struct Step
{
    const char* name;
    double period, offset;
};
constexpr std::array<Step, 6> steps { { { "2 e 4", 2.0, 1.0 },
                                        { "1/1", 1.0, 0.0 },
                                        { "Levare", 1.0, 0.5 },
                                        { "1/2", 0.5, 0.0 },
                                        { "1/4", 0.25, 0.0 },
                                        { "1/8", 0.125, 0.0 } } };
constexpr int numSteps = (int) steps.size();
constexpr int defaultStep = 4; // 1/4

// Passi del menu comune (frecce e rotella); "2 e 4" e "Levare" si scelgono solo sul singolo pad.
constexpr std::array<int, 4> commonSteps { 1, 3, 4, 5 };
constexpr int numCommonSteps = (int) commonSteps.size();

// Campione caricato dall'utente, gia' ridotto a mono.
struct Sample
{
    std::vector<float> data;
    double rate = 44100.0;
};

// Durate dell'echo, in battiti.
constexpr std::array<double, 4> echoTimes { 0.25, 0.5, 0.75, 1.0 };
constexpr std::array<const char*, 4> echoTimeNames { "1/4", "1/2", "3/4", "1/1" };

// Zona della rotella (0..1) -> posizione nel menu comune, con un margine per non oscillare sul confine.
inline int divisionForWheel (float value, int current)
{
    const float scaled = std::clamp (value, 0.0f, 1.0f) * (float) numCommonSteps;
    const int zone = std::min (numCommonSteps - 1, (int) scaled);
    if (std::abs (zone - current) == 1 && std::abs (scaled - (float) std::max (zone, current)) < 0.08f)
        return current;
    return zone;
}

struct Controls
{
    std::array<std::atomic<bool>, NumPads> pad {};      // mouse e tastiera
    std::array<std::atomic<bool>, NumPads> midiPad {};  // controller MIDI
    std::array<std::atomic<float>, NumKnobs> knob {};
    std::atomic<bool> freeMode { false }; // suona subito, senza aspettare la griglia
    std::atomic<int> rollDivision { defaultStep };   // indice in steps
    std::array<std::atomic<const Sample*>, NumPads> sample {}; // nullptr = suono sintetizzato
    std::array<std::atomic<int>, NumPads> padStep {};         // passo fisso del pad, -1 = segue la rotella
    std::atomic<int> echoTime { 2 };       // indice in echoTimes

    Controls()
    {
        for (auto& own : padStep) own = -1;
        knob[EchoAmount] = 0.0f;
        knob[EchoFeedback] = 0.45f;
        knob[ReverbAmount] = 0.0f;
        knob[MasterLevel] = 0.85f;
        knob[Riser] = 0.0f;
        knob[Pitch] = 0.5f;
    }
};

constexpr double pi = 3.14159265358979323846;

// Manopola Pitch -> fattore di intonazione: un'ottava giu' e su, con zona neutra al centro.
inline double pitchFactor (float value)
{
    if (std::abs (value - 0.5f) < 0.03f) return 1.0;
    return std::pow (2.0, (std::clamp (value, 0.0f, 1.0f) - 0.5f) * 2.0);
}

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
    std::array<double, 6> osc {};
    Svf filter;
    Random rnd;
    const Sample* sample = nullptr;

    void trigger (int newType, double newPitch, double sr, const Sample* custom = nullptr)
    {
        sample = custom;
        type = newType;
        t = 0;
        phase = 0;
        osc = {};
        pitch = newPitch;
        filter = {};
        if (type == Kick) filter.set (3000, sr);
        else if (type == Clap) filter.set (1100 * pitch, sr, 1.6f);
        else if (type == HiHat || type == OpenHat) filter.set (7000 * pitch, sr);
        else if (type == Ride) filter.set (4500 * pitch, sr);
        else if (type == Crash) filter.set (3800 * pitch, sr);
        else filter.set (2200 * pitch, sr, 0.8f);
    }

    // Parziali inarmoniche a onda quadra: il timbro "metallico" dei piatti.
    float metal (double base, double dt)
    {
        static constexpr double ratios[] { 1.0, 1.342, 1.2312, 1.6532, 1.9523, 2.1523 };
        float sum = 0;
        for (size_t i = 0; i < osc.size(); ++i)
        {
            osc[i] += base * ratios[i] * dt;
            osc[i] -= std::floor (osc[i]);
            sum += osc[i] < 0.5 ? 1.0f : -1.0f;
        }
        return sum / 6.0f;
    }

    // Grana da pochi bit, tipica dei piatti digitali dell'epoca.
    static float crush (float x) { return std::round (x * 24.0f) / 24.0f; }

    float next (double sr)
    {
        if (type < 0) return 0.0f;
        const double dt = 1.0 / sr;
        float out = 0;
        double length = 0.6;
        if (sample != nullptr)
        {
            const double position = t * sample->rate * pitch;
            const auto i = (size_t) position;
            if (i + 1 >= sample->data.size()) { type = -1; return 0.0f; }
            const float frac = (float) (position - (double) i);
            t += dt;
            return sample->data[i] * (1.0f - frac) + sample->data[i + 1] * frac;
        }
        // Timbri ispirati alle batterie elettroniche anni '80, calcolati al volo.
        if (type == Kick)
        {
            // corpo con caduta rapida d'intonazione, saturato, piu' il "click" d'attacco
            phase += 2 * pi * (50.0 + 90.0 * std::exp (-t * 28.0) + 160.0 * std::exp (-t * 220.0)) * pitch * dt;
            filter.process (rnd.next());
            out = (float) (std::tanh (2.2 * std::sin (phase)) * std::exp (-t * 7.0)) * 0.95f
                + filter.low * (float) std::exp (-t * 350.0) * 0.5f;
        }
        else if (type == Clap)
        {
            filter.process (rnd.next());
            const double burst = t < 0.033 ? std::exp (-std::fmod (t, 0.011) * 420.0) : 0.0;
            const double tail = t < 0.033 ? 0.0 : std::exp (-(t - 0.033) * 16.0);
            out = filter.band * (float) (burst + tail * 0.8) * 1.4f;
        }
        else if (type == HiHat)
        {
            filter.process (crush (metal (520.0 * pitch, dt) * 0.8f + rnd.next() * 0.45f));
            out = filter.high * (float) std::exp (-t * 48.0) * 0.75f;
        }
        else if (type == OpenHat)
        {
            filter.process (crush (metal (520.0 * pitch, dt) * 0.8f + rnd.next() * 0.45f));
            out = filter.high * (float) std::exp (-t * 8.0) * 0.65f;
        }
        else if (type == Ride)
        {
            filter.process (crush (metal (640.0 * pitch, dt) * 0.9f + rnd.next() * 0.15f));
            phase += 2 * pi * 3400.0 * pitch * dt;
            out = filter.high * (float) std::exp (-t * 3.2) * 0.55f
                + (float) (std::sin (phase) * std::exp (-t * 5.0)) * 0.14f;
            length = 1.4;
        }
        else if (type == Crash)
        {
            filter.process (crush (rnd.next() * 0.75f + metal (410.0 * pitch, dt) * 0.65f));
            out = filter.high * (float) std::exp (-t * 2.2) * 0.55f;
            length = 2.2;
        }
        else // Snare: due toni per la pelle, rumore per la cordiera
        {
            filter.process (rnd.next());
            phase += 2 * pi * 185.0 * pitch * (1.0 + 0.35 * std::exp (-t * 60.0)) * dt;
            const double body = std::sin (phase) + 0.5 * std::sin (phase * 1.78);
            out = (filter.high * 0.6f + filter.band * 0.3f) * (float) std::exp (-t * 15.0)
                + (float) (body * std::exp (-t * 28.0)) * 0.5f;
        }
        t += dt;
        // sfumatura finale per non sentire il taglio
        out *= (float) std::min (1.0, std::max (0.0, (length - t) / 0.05));
        if (t > length) type = -1;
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

class Engine
{
public:
    Controls controls;

    void prepare (double newSampleRate)
    {
        sr = newSampleRate;
        voices = {};
        held = {};
        for (auto& line : echo)
            line.prepare ((size_t) (sr * 2.0));
        reverb.prepare (sr);
        echoTimeSamples = 0;
        echoGain = reverbGain = 0;
        riserAmount = 0;
        riserFilter = {};
        activeStep = -1;
        previousBeat = 0;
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

        const bool free = controls.freeMode.load (std::memory_order_relaxed);
        const float master = controls.knob[MasterLevel];
        const int wantedStep = std::clamp (controls.rollDivision.load(), 0, numSteps - 1);
        const float riserTarget = controls.knob[Riser];
        const float smooth = (float) (1.0 - std::exp (-1.0 / (0.02 * sr)));
        const double pitch = pitchFactor (controls.knob[Pitch]);
        const float echoTarget = controls.knob[EchoAmount], reverbTarget = controls.knob[ReverbAmount];
        const float feedback = 0.85f * controls.knob[EchoFeedback];
        const double echoBeats = echoTimes[(size_t) std::clamp (controls.echoTime.load(), 0, 3)];
        const double delayTarget = echoBeats * samplesPerBeat;
        if (echoTimeSamples <= 0) echoTimeSamples = delayTarget;

        for (int i = 0; i < numSamples; ++i, beat += beatInc)
        {
            // Con una rullata in corso il nuovo passo entra sul battito successivo.
            const bool newBeat = (long long) std::floor (beat) != (long long) std::floor (previousBeat);
            previousBeat = beat;
            bool rolling = false;
            for (int p = 0; p < NumPads; ++p)
                rolling = rolling || (on[(size_t) p] && held[(size_t) p]);
            if (activeStep != wantedStep && (activeStep < 0 || ! rolling || newBeat))
            {
                activeStep = wantedStep;
                const auto& next = steps[(size_t) activeStep];
                for (size_t p = 0; p < NumPads; ++p)
                    if (controls.padStep[p].load() < 0)
                        lastStep[p] = std::floor ((beat - beatInc - next.offset) / next.period);
            }

            // Rullate di percussioni, agganciate alla griglia del tempo.
            float drums = 0;
            for (int p = 0; p < NumPads; ++p)
            {
                const auto idx = (size_t) p;
                if (! on[idx]) { held[idx] = false; continue; }

                const int own = controls.padStep[idx].load (std::memory_order_relaxed);
                const auto& grid = steps[(size_t) (own < 0 ? activeStep : std::min (own, numSteps - 1))];
                const double step = std::floor ((beat - grid.offset) / grid.period);
                bool fire = false;
                if (! held[idx])
                {
                    held[idx] = true;
                    lastStep[idx] = step;
                    freePhase[idx] = 0;
                    // libero: subito. A tempo: subito solo se premuto appena dopo il colpo
                    fire = free || (beat - grid.offset - step * grid.period) * samplesPerBeat < 0.03 * sr;
                }
                else if (free)
                {
                    // conta dal momento della pressione, non dai battiti
                    freePhase[idx] += beatInc / grid.period;
                    if (freePhase[idx] >= 1.0)
                    {
                        freePhase[idx] -= 1.0;
                        fire = true;
                    }
                    lastStep[idx] = step;
                }
                else if (step > lastStep[idx] || step < lastStep[idx] - 1)
                {
                    lastStep[idx] = step;
                    fire = true;
                }
                const auto* custom = controls.sample[idx].load (std::memory_order_acquire);
                if (fire && (p != Free || custom != nullptr))
                {
                    voices[(size_t) nextVoice].trigger (p, pitch, sr, custom);
                    nextVoice = (nextVoice + 1) % (int) voices.size();
                    lastHitBeat = beat;
                    ++hits;
                }
            }
            for (auto& v : voices)
                drums += v.next (sr);

            // Echo e riverbero sulle percussioni: le manopole regolano la mandata.
            // Riser: solo rumore; la manopola alza insieme volume e filtro.
            riserAmount += (riserTarget - riserAmount) * smooth;
            float riser = 0;
            if (riserAmount > 1.0e-4f)
            {
                if ((i & 15) == 0)
                    riserFilter.set (300.0 * std::pow (30.0, (double) riserAmount), sr, 2.5f);
                riserFilter.process (random.next());
                riser = riserFilter.band * 0.45f * std::min (1.0f, riserAmount * 3.0f);
            }
            const float dry = drums * 0.8f + riser;
            echoGain += (echoTarget - echoGain) * smooth;
            reverbGain += (reverbTarget - reverbGain) * smooth;
            echoTimeSamples += (delayTarget - echoTimeSamples) * (12.0 / sr);
            for (int c = 0; c < std::min (numOut, 2); ++c)
            {
                const auto ch = (size_t) c;
                const float repeat = echo[ch].read (echoTimeSamples);
                echo[ch].write (dry * echoGain + repeat * feedback);
                const float tail = reverb.process (ch, dry * reverbGain, 0.84f);
                out[c][i] = limit ((dry + repeat + tail * 0.9f) * master);
            }
        }

        for (int c = 2; c < numOut; ++c)
            std::fill (out[c], out[c] + numSamples, 0.0f);
    }

    // Numero di colpi di percussione suonati (per i test).
    int hits = 0;
    double lastHitBeat = 0;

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
    std::array<DrumVoice, 24> voices;
    std::array<DelayLine, 2> echo;
    Reverberator reverb;
    double echoTimeSamples = 0;
    float echoGain = 0, reverbGain = 0, riserAmount = 0;
    double previousBeat = 0;
    int activeStep = -1;
    Svf riserFilter;
    Random random;
    std::array<bool, NumPads> held {};
    std::array<double, NumPads> lastStep {}, freePhase {};
};
} // namespace rd
