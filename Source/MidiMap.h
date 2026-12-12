// Assegnazioni MIDI: C++ puro, testabile senza controller.
// Codice = canale * 256 + numero (note 0..127, control change 128..255).
#pragma once
#include <array>
#include <atomic>

#include "Engine.h"

namespace rd
{
struct MidiMap
{
    // Un bersaglio e' un pad, una manopola oppure il passo delle rullate.
    static constexpr int stepTarget = NumPads + NumKnobs;
    static constexpr int numTargets = stepTarget + 1;
    static constexpr int modWheel = 1; // CC standard della rotella di modulazione

    std::array<std::atomic<int>, numTargets> code {};

    MidiMap() { for (auto& c : code) c = -1; }

    static bool isController (int c) { return (c & 128) != 0; }

    // Manopole e passo accettano solo control change.
    bool learn (int target, int newCode)
    {
        if (target < 0 || target >= numTargets) return false;
        if (target >= NumPads && ! isController (newCode)) return false;
        for (auto& c : code)
            if (c == newCode) c = -1;
        code[(size_t) target] = newCode;
        return true;
    }

    // Chiama fn(bersaglio) per tutto cio' che risponde a questo codice.
    template <typename Fn>
    void forEachTarget (int incoming, Fn&& fn) const
    {
        bool used = false;
        for (int t = 0; t < numTargets; ++t)
            if (code[(size_t) t] == incoming) { used = true; fn (t); }

        // La rotella di modulazione regola il passo anche senza apprendimento,
        // finche' non la si assegna ad altro o non si assegna il passo ad altro.
        if (! used && code[(size_t) stepTarget] < 0 && isController (incoming) && (incoming & 127) == modWheel)
            fn (stepTarget);
    }
};
} // namespace rd
