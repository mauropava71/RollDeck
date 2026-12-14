// Assegnazioni MIDI: C++ puro, testabile senza controller.
// Codice = canale * 256 + numero (note 0..127, control change 128..255).
#pragma once
#include <array>
#include <atomic>
#include <vector>

#include "Engine.h"

namespace rd
{
// Come trasmette una manopola: posizione (con fine corsa) oppure passi (infinita).
enum Encoder
{
    Absolute,       // 0..127 = posizione
    TwosComplement, // 1 = un passo orario, 127 = un passo antiorario
    Offset          // 65 = un passo orario, 63 = un passo antiorario
};

// Riconosce il tipo dai primi valori ricevuti. Una manopola con fine corsa trasmette
// solo quando cambia posizione: due valori uguali di fila indicano una relativa.
inline Encoder detectEncoder (const std::vector<int>& values)
{
    if (values.size() < 3) return Absolute;
    bool repeated = false, twos = true, offset = true;
    for (size_t i = 0; i < values.size(); ++i)
    {
        const int v = values[i];
        repeated = repeated || (i > 0 && v == values[i - 1]);
        twos = twos && ((v >= 1 && v <= 15) || v >= 113);
        offset = offset && v >= 49 && v <= 79 && v != 64;
    }
    if (! repeated) return Absolute;
    return twos ? TwosComplement : offset ? Offset : Absolute;
}

// Passi (positivi = senso orario) trasmessi da una manopola relativa.
inline int encoderDelta (int encoder, int value)
{
    if (encoder == TwosComplement) return value < 64 ? value : value - 128;
    if (encoder == Offset) return value - 64;
    return 0;
}

struct MidiMap
{
    // I primi bersagli sono gli otto pad a schermo, poi le manopole, infine Hold e Roll.
    static constexpr int numButtons = 8;
    static constexpr int holdTarget = numButtons + NumKnobs;
    static constexpr int rollTarget = holdTarget + 1;
    static constexpr int numTargets = rollTarget + 1;

    std::array<std::atomic<int>, numTargets> code {};
    std::array<std::atomic<int>, NumKnobs> encoder {};

    MidiMap()
    {
        for (auto& c : code) c = -1;
        for (auto& e : encoder) e = Absolute;
    }

    static bool isController (int c) { return (c & 128) != 0; }

    // Le manopole accettano solo control change.
    bool learn (int target, int newCode)
    {
        if (target < 0 || target >= numTargets) return false;
        if (target >= numButtons && target < holdTarget && ! isController (newCode)) return false;
        for (auto& c : code)
            if (c == newCode) c = -1;
        code[(size_t) target] = newCode;
        return true;
    }

    // Chiama fn(bersaglio) per tutto cio' che risponde a questo codice.
    template <typename Fn>
    void forEachTarget (int incoming, Fn&& fn) const
    {
        for (int t = 0; t < numTargets; ++t)
            if (code[(size_t) t] == incoming) fn (t);
    }
};
} // namespace rd
