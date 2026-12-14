// Logica dei pad: quali suoni suonano in rullata e con quale passo. C++ puro.
// La usano l'interfaccia e il thread MIDI; il thread audio legge solo Controls.
//
// Pad 1-4 (passi): valgono solo finche' li tieni premuti.
// Pad 5-8 (suoni): il suono resta scelto; in Live conta solo finche' lo tieni.
// Con Hold le rullate restano attive anche dopo aver rilasciato.
#pragma once
#include <algorithm>
#include <mutex>
#include <vector>

#include "Engine.h"

namespace rd
{
class Selector
{
public:
    explicit Selector (Controls& c) : controls (c) { latched.fill (-1); }

    void pressSound (int p)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        down[(size_t) p] = true;
        if (! live) sound = p;
        if (holding && topStep() >= 0) latched[(size_t) p] = topStep();
        apply();
        // senza rullata il pad fa un colpo solo
        if (roll (p) < 0) controls.tap[(size_t) p] = true;
    }

    void releaseSound (int p)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        down[(size_t) p] = false;
        apply();
    }

    void pressStep (int s)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        erase (s);
        heldSteps.push_back (s);
        // con Hold il passo si fissa sul suono; ripremendo lo stesso si toglie
        if (holding)
            for (int p = 0; p < NumPads; ++p)
                if (target (p))
                    latched[(size_t) p] = latched[(size_t) p] == s ? -1 : s;
        apply();
    }

    void releaseStep (int s)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        erase (s);
        apply();
    }

    // Passi dal menu di un suono (2 e 4, Levare): non si possono tenere premuti,
    // quindi restano attivi finche' non li togli.
    void toggleLatch (int p, int s)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        if (! live) sound = p;
        latched[(size_t) p] = latched[(size_t) p] == s ? -1 : s;
        apply();
    }

    // Spegnendo Hold si fermano tutte le rullate fissate.
    void setHold (bool on)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        if (on == holding) return;
        holding = on;
        for (int p = 0; p < NumPads; ++p)
        {
            if (! on) latched[(size_t) p] = -1;
            else if (target (p) && topStep() >= 0) latched[(size_t) p] = topStep();
        }
        apply();
    }

    void setLive (bool on)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        if (on == live) return;
        live = on;
        sound = -1;
        apply();
    }

    bool hold() const { const std::lock_guard<std::mutex> lock (mutex); return holding; }

    bool soundLit (int p) const
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return live ? down[(size_t) p] : sound == p;
    }

    bool stepLit (int s) const
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return std::find (heldSteps.begin(), heldSteps.end(), s) != heldSteps.end();
    }

private:
    bool target (int p) const { return live ? down[(size_t) p] : sound == p; }
    int topStep() const       { return heldSteps.empty() ? -1 : heldSteps.back(); }
    int roll (int p) const    { return controls.roll[(size_t) p].load(); }
    void erase (int s)        { heldSteps.erase (std::remove (heldSteps.begin(), heldSteps.end(), s), heldSteps.end()); }

    void apply()
    {
        for (int p = 0; p < NumPads; ++p)
        {
            int r = latched[(size_t) p];
            if (! holding && target (p) && topStep() >= 0) r = topStep();
            controls.roll[(size_t) p] = r;
        }
    }

    Controls& controls;
    mutable std::mutex mutex;
    std::array<bool, NumPads> down {};
    std::array<int, NumPads> latched {};
    std::vector<int> heldSteps; // in ordine di pressione: comanda l'ultimo
    int sound = -1;
    bool holding = false, live = false;
};
} // namespace rd
