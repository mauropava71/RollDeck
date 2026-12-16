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
// Suoni 0-3: quelli dei pad 5-8 (si scelgono con ROLL). 4-7: quelli dei pad 1-4 senza ROLL.
// Tutti possono rullare dal menu (2 e 4, Levare); il tipo di voce coincide con l'indice.
enum Pad { Kick, Snare, Clap, OpenHat, NumPads, Crash = NumPads, Tom, Rimshot, ClosedHat, NumSounds };
constexpr int NumExtras = NumSounds - NumPads;

enum Knob { EchoAmount, EchoFeedback, ReverbAmount, Riser, MasterLevel, Pitch, EchoTime, Filter, NumKnobs };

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

// Passi comuni (pad 1-4); "2 e 4" e "Levare" si scelgono solo sul singolo pad.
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

struct Controls
{
    std::array<std::atomic<int>, NumSounds> roll {};  // passo della rullata di ogni suono (indice in steps), -1 = ferma
    std::array<std::atomic<bool>, NumSounds> tap {};  // richiesta di un colpo singolo
    std::array<std::atomic<float>, NumKnobs> knob {};
    std::array<std::atomic<float>, NumSounds> soundGain {}; // volume di ogni suono (1 = normale)
    // Con ROLL acceso Pitch e Filtro valgono solo per il suono scelto (scritti da Selector)
    std::atomic<bool> rollMode { false };
    std::atomic<int> selected { -1 };
    // LOOP, come l'Overdub dell'RMX-1000: 4 battiti in 16 passi, allineati al battere di Link
    static constexpr int loopPerBeat = 4, loopLength = 16;
    std::atomic<bool> loopOn { false };
    std::atomic<bool> loopClear { false };
    std::array<std::atomic<int>, loopLength> loopMask {}; // per passo: un bit per suono
    std::atomic<int> loopMuted { 0 };                     // un bit per suono silenziato
    std::atomic<int> loopPlayhead { -1 };                 // passo in corso, -1 = fermo
    std::array<std::atomic<bool>, NumSounds> loopMuteRequest {}, loopDeleteRequest {};
    std::atomic<bool> freeMode { false }; // senza Sync: suona subito, senza aspettare la griglia
    std::array<std::atomic<const Sample*>, NumSounds> sample {}; // nullptr = suono sintetizzato
    std::atomic<int> echoTime { 2 };       // indice in echoTimes
    // scritti dal motore, letti dall'interfaccia
    std::atomic<bool> playing { false };
    std::atomic<double> startBeat { 0.0 }; // battito in cui si e' partiti dal silenzio

    Controls()
    {
        for (auto& r : roll) r = -1;
        knob[EchoAmount] = 0.0f;
        knob[EchoFeedback] = 0.45f;
        knob[ReverbAmount] = 0.0f;
        knob[MasterLevel] = 0.85f;
        knob[Riser] = 0.0f;
        knob[Pitch] = 0.5f;
        knob[Filter] = 0.5f;
        for (auto& g : soundGain) g = 1.0f;
    }
};

constexpr double pi = 3.14159265358979323846;

// Manopola Pitch -> fattore di intonazione, a semitoni: -12 .. +12, al centro neutro.
inline int pitchSemitones (float value) { return (int) std::lround (std::clamp (value, 0.0f, 1.0f) * 24.0f) - 12; }
inline double pitchFactor (float value) { return std::pow (2.0, pitchSemitones (value) / 12.0); }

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
    double chokeT = -1; // >= 0: il suono viene chiuso (hat chiuso su hat aperto)
    float gain = 1.0f;

    void trigger (int newType, double newPitch, double sr, const Sample* custom = nullptr)
    {
        sample = custom;
        chokeT = -1;
        type = newType;
        t = 0;
        phase = 0;
        osc = {};
        pitch = newPitch;
        filter = {};
        if (type == Kick) filter.set (3000, sr);
        else if (type == Clap) filter.set (1100 * pitch, sr, 1.6f);
        else if (type == OpenHat) filter.set (7000 * pitch, sr);
        else if (type == Crash) filter.set (5200 * pitch, sr);
        else if (type == ClosedHat) filter.set (7500 * pitch, sr);
        else if (type == Rimshot) filter.set (2600 * pitch, sr, 1.2f);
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

    void choke() { chokeT = 0; }

    float next (double sr)
    {
        float out = render (sr) * gain;
        if (chokeT >= 0 && type >= 0)
        {
            out *= (float) std::max (0.0, 1.0 - chokeT / 0.01);
            chokeT += 1.0 / sr;
            if (chokeT >= 0.01) type = -1;
        }
        return out;
    }

    float render (double sr)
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
        else if (type == OpenHat)
        {
            filter.process (crush (metal (520.0 * pitch, dt) * 0.8f + rnd.next() * 0.45f));
            out = filter.high * (float) std::exp (-t * 8.0) * 0.65f;
        }
        else if (type == Crash)
        {
            // piatto: parziali metallici e rumore, coda lunga
            length = 1.8;
            filter.process (crush (metal (410.0 * pitch, dt) * 0.7f + rnd.next() * 0.7f));
            out = filter.high * (float) (std::exp (-t * 2.8) * (0.35 + 0.65 * std::exp (-t * 40.0))) * 0.6f;
        }
        else if (type == Tom)
        {
            length = 0.7;
            filter.process (rnd.next());
            phase += 2 * pi * 105.0 * pitch * (1.0 + 0.7 * std::exp (-t * 22.0)) * dt;
            out = (float) (std::sin (phase) * std::exp (-t * 8.0)) * 0.95f + filter.high * (float) std::exp (-t * 300.0) * 0.25f;
        }
        else if (type == Rimshot)
        {
            length = 0.2;
            filter.process (rnd.next());
            phase += 2 * pi * 480.0 * pitch * dt;
            const double ping = std::sin (phase) + std::sin (phase * 3.4);
            out = (float) (ping * std::exp (-t * 90.0)) * 0.5f + filter.band * (float) std::exp (-t * 160.0) * 0.8f;
        }
        else if (type == ClosedHat)
        {
            length = 0.15;
            filter.process (crush (metal (520.0 * pitch, dt) * 0.8f + rnd.next() * 0.45f));
            out = filter.high * (float) std::exp (-t * 60.0) * 0.6f;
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
        active.fill (-1);
        for (auto& line : echo)
            line.prepare ((size_t) (sr * 2.0));
        reverb.prepare (sr);
        echoTimeSamples = 0;
        echoGain = reverbGain = 0;
        riserAmount = 0;
        riserFilter = {};
        filter = {};
        filterFreq = 0;
        previousPosition = 0;
        loopRunning = false;
    }

    // beat: posizione musicale del primo campione; bpm: tempo corrente.
    void process (float* const* out, int numOut, int numSamples, double beat, double bpm)
    {
        if (sr <= 0 || numOut <= 0) return;
        bpm = std::clamp (bpm, 40.0, 250.0);
        const double beatInc = bpm / (60.0 * sr);
        const double samplesPerBeat = sr * 60.0 / bpm;

        const bool free = controls.freeMode.load (std::memory_order_relaxed);
        const float master = controls.knob[MasterLevel];
        const float riserTarget = controls.knob[Riser];
        const float smooth = (float) (1.0 - std::exp (-1.0 / (0.02 * sr)));
        const double pitch = pitchFactor (controls.knob[Pitch]);
        const bool rollMode = controls.rollMode.load();
        const int selected = controls.selected.load();
        const float echoTarget = controls.knob[EchoAmount], reverbTarget = controls.knob[ReverbAmount];
        const float feedback = 0.85f * controls.knob[EchoFeedback];
        const double echoBeats = echoTimes[(size_t) std::clamp (controls.echoTime.load(), 0, 3)];
        const double delayTarget = echoBeats * samplesPerBeat;
        if (echoTimeSamples <= 0) echoTimeSamples = delayTarget;

        const float fk = controls.knob[Filter];
        const int filterMode = fk < 0.47f ? -1 : fk > 0.53f ? 1 : 0;
        const double filterTarget = filterMode < 0 ? 200.0 * std::pow (90.0, (double) (fk - 0.0f) / 0.47)
                                                   : 30.0 * std::pow (150.0, (double) (fk - 0.53f) / 0.47);
        if (filterMode == 0) filterFreq = filterTarget;
        else if (filterFreq <= 0) filterFreq = filterTarget;

        // LOOP: serve il tempo di Link. Mute e delete valgono anche a loop fermo.
        const bool loopActive = controls.loopOn.load() && ! free;
        if (controls.loopClear.exchange (false))
        {
            for (auto& m : controls.loopMask) m = 0;
            controls.loopMuted = 0;
            skipOnce.fill (0);
            loopStarted = false;
        }
        for (int p = 0; p < NumSounds; ++p)
        {
            const int bit = 1 << p;
            if (controls.loopMuteRequest[(size_t) p].exchange (false))
                controls.loopMuted = controls.loopMuted.load() ^ bit;
            if (controls.loopDeleteRequest[(size_t) p].exchange (false))
            {
                for (auto& m : controls.loopMask) m = m.load() & ~bit;
                controls.loopMuted = controls.loopMuted.load() & ~bit;
            }
        }
        if (! (loopActive && loopStarted)) loopRunning = false;

        std::array<int, NumSounds> wanted {};
        std::array<bool, NumSounds> single {};
        bool any = false, continuing = false;
        for (size_t p = 0; p < NumSounds; ++p)
        {
            wanted[p] = std::clamp (controls.roll[p].load(), -1, numSteps - 1);
            single[p] = controls.tap[p].exchange (false);
            any = any || wanted[p] >= 0;
            continuing = continuing || (wanted[p] >= 0 && active[p] >= 0);
        }
        // Si parte dal silenzio (o si passa a un altro suono): questo e' il nuovo inizio.
        if (any && ! continuing)
            controls.startBeat = beat;
        controls.playing = any;
        // Senza Sync si conta dall'inizio, a tempo si segue il battito; chi si aggiunge dopo resta in griglia.
        const double origin = free ? controls.startBeat.load() : 0.0;
        if (any && ! continuing)
            previousPosition = beat - origin - beatInc;

        for (int i = 0; i < numSamples; ++i, beat += beatInc)
        {
            // Con una rullata in corso il nuovo passo entra sul battito successivo.
            const double from = beat - origin;
            const bool newBeat = (long long) std::floor (from) != (long long) std::floor (previousPosition);
            previousPosition = from;

            const auto hit = [&] (int p, bool user)
            {
                // il colpo suonato si registra sul passo piu' vicino
                if (user && loopActive)
                {
                    if (! loopStarted)
                    {
                        loopStarted = true; // il loop parte dal primo colpo, ma i passi seguono il battere (1.2.3.4.)
                        loopStart = 0.0;
                        loopRunning = true;
                        prevLoopStep = (long long) std::floor ((beat - loopStart) * Controls::loopPerBeat);
                    }
                    const double pos = (beat - loopStart) * Controls::loopPerBeat;
                    const long long q = (long long) std::floor (pos + 0.5 + 1.0e-6);
                    const auto idx = (size_t) (((q % Controls::loopLength) + Controls::loopLength) % Controls::loopLength);
                    controls.loopMask[idx] = controls.loopMask[idx].load() | (1 << p);
                    if ((double) q > pos + 1.0e-6) // il passo e' un attimo dopo: il colpo gia' suonato non si ripete
                        skipOnce[idx] |= (uint8_t) (1 << p);
                }
                const long long now = clockBase + i;
                if (! user) lastLoopHit[(size_t) p] = now;
                // se il loop ha appena suonato questo suono, il colpo dal vivo non si raddoppia
                else if (loopActive && now - lastLoopHit[(size_t) p] < (long long) (0.035 * sr))
                    return;
                const auto* custom = controls.sample[(size_t) p].load (std::memory_order_acquire);
                if (p == ClosedHat) // chiude l'hat aperto
                    for (auto& v : voices)
                        if (v.type == OpenHat) v.choke();
                voices[(size_t) nextVoice].trigger (p, (rollMode && p != selected) ? 1.0 : pitch, sr, custom);
                voices[(size_t) nextVoice].gain = controls.soundGain[(size_t) p].load();
                nextVoice = (nextVoice + 1) % (int) voices.size();
                lastHitBeat = beat;
                ++hits;
            };

            // Il loop registrato rientra a ogni passo.
            if (loopActive && loopStarted)
            {
                const long long now = (long long) std::floor ((beat - loopStart) * Controls::loopPerBeat);
                if (! loopRunning) { loopRunning = true; prevLoopStep = now; }
                else if (now != prevLoopStep)
                {
                    prevLoopStep = now;
                    const auto idx = (size_t) (((now % Controls::loopLength) + Controls::loopLength) % Controls::loopLength);
                    const int mask = controls.loopMask[idx].load() & ~controls.loopMuted.load() & ~(int) skipOnce[idx];
                    skipOnce[idx] = 0;
                    for (int p = 0; p < NumSounds; ++p)
                        if (mask & (1 << p)) hit (p, false);
                }
            }

            // Colpi singoli e rullate agganciate alla griglia del tempo.
            float drums = 0, selectedMix = 0;
            for (int p = 0; p < NumSounds; ++p)
            {
                const auto idx = (size_t) p;
                if (i == 0 && single[idx]) hit (p, true);
                if (wanted[idx] < 0) { active[idx] = -1; continue; }

                const bool starting = active[idx] < 0;
                const bool changing = ! starting && active[idx] != wanted[idx] && newBeat;
                if (starting || changing)
                    active[idx] = wanted[idx];
                const auto& grid = steps[(size_t) active[idx]];
                const double step = std::floor ((from - grid.offset) / grid.period);
                if (starting)
                {
                    lastStep[idx] = step;
                    // subito solo se si e' appena dopo un colpo della griglia
                    if ((from - grid.offset - step * grid.period) * samplesPerBeat < 0.03 * sr)
                        hit (p, true);
                    continue;
                }
                if (changing)
                    lastStep[idx] = std::floor ((from - beatInc - grid.offset) / grid.period);
                if (step > lastStep[idx] || step < lastStep[idx] - 1)
                {
                    lastStep[idx] = step;
                    hit (p, true);
                }
            }
            for (auto& v : voices)
            {
                const float sample = v.next (sr);
                if (rollMode && v.type == selected) selectedMix += sample;
                else drums += sample;
            }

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
            // Filtro: sotto il centro passa-basso, sopra passa-alto, al centro spento.
            // Con ROLL acceso agisce solo sul suono scelto, altrimenti su tutto.
            float dry = drums * 0.8f + riser;
            float toFilter = rollMode ? selectedMix * 0.8f : dry;
            if (filterMode != 0)
            {
                if ((i & 15) == 0)
                {
                    filterFreq += (filterTarget - filterFreq) * 0.15;
                    filter.set (filterFreq, sr, 0.9f);
                }
                filter.process (toFilter);
                toFilter = filterMode < 0 ? filter.low : filter.high;
            }
            dry = rollMode ? dry + toFilter : toFilter;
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

        clockBase += numSamples;
        controls.loopPlayhead = (loopActive && loopStarted)
            ? (int) (((long long) std::floor ((beat - loopStart) * Controls::loopPerBeat) % Controls::loopLength + Controls::loopLength) % Controls::loopLength)
            : -1;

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
    double previousPosition = 0;
    Svf riserFilter, filter;
    double filterFreq = 0;
    Random random;
    long long clockBase = 0;
    std::array<long long, NumSounds> lastLoopHit { -1000000000LL, -1000000000LL, -1000000000LL, -1000000000LL,
                                                   -1000000000LL, -1000000000LL, -1000000000LL, -1000000000LL };
    bool loopStarted = false, loopRunning = false;
    double loopStart = 0;
    long long prevLoopStep = 0;
    std::array<uint8_t, Controls::loopLength> skipOnce {};
    std::array<int, NumSounds> active { -1, -1, -1, -1, -1, -1, -1, -1 }; // passo in corso di ogni suono
    std::array<double, NumSounds> lastStep {};
};
} // namespace rd
