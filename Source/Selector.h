// Logica dei pad: quali suoni suonano in rullata e con quale passo. C++ puro.
// La usano l'interfaccia e il thread MIDI; il thread audio legge solo Controls.
//
// Con ROLL acceso i pad 5-8 scelgono il suono (resta acceso) senza suonarlo,
// e suonano in rullata finche' tieni un pad 1-4.
// Con ROLL spento i pad 5-8 fanno un colpo solo e non restano accesi.
// Accendendo Hold si accende anche ROLL e le rullate restano attive anche dopo aver rilasciato.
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
        if (p >= NumPads) // i suoni dei pad 1-4 non si scelgono: si suonano e basta
        {
            controls.tap[(size_t) p] = true;
            return;
        }
        sound = p;
        if (holding && rolling && topStep() >= 0) latched[(size_t) p] = topStep();
        apply();
        if (! rolling) controls.tap[(size_t) p] = true;
    }

    // Solo per far accendere il pad (nel LOOP il primo tocco di un nuovo suono non suona)
    void selectSilently (int p)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        down[(size_t) p] = true;
    }

    void releaseSound (int p)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        down[(size_t) p] = false;
    }

    // Il tasto ROLL. Le rullate fissate da Hold continuano anche spegnendolo.
    void setRoll (bool on)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        rolling = on;
        if (on) stopExtras();
        apply();
    }

    int selectedSound() const { const std::lock_guard<std::mutex> lock (mutex); return sound; }
    bool rollOn() const { const std::lock_guard<std::mutex> lock (mutex); return rolling; }

    void pressStep (int s)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        erase (s);
        heldSteps.push_back (s);
        // con Hold il passo si fissa sul suono; ripremendo lo stesso si toglie
        if (holding && rolling)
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
        if (p < NumPads) sound = p;
        latched[(size_t) p] = latched[(size_t) p] == s ? -1 : s;
        apply();
    }

    // Spegnendo Hold si fermano tutte le rullate fissate.
    void setHold (bool on)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        if (on == holding) return;
        holding = on;
        if (on) { rolling = true; stopExtras(); } // senza ROLL il tasto Hold non avrebbe effetto
        for (int p = 0; p < NumSounds; ++p)
        {
            if (! on) latched[(size_t) p] = -1;
            else if (rolling && target (p) && topStep() >= 0) latched[(size_t) p] = topStep();
        }
        apply();
    }

    bool hold() const { const std::lock_guard<std::mutex> lock (mutex); return holding; }

    bool soundLit (int p) const
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return (rolling && p < NumPads) ? sound == p : down[(size_t) p];
    }

    bool stepLit (int s) const
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return std::find (heldSteps.begin(), heldSteps.end(), s) != heldSteps.end();
    }

private:
    bool target (int p) const { return sound == p; }
    // Con ROLL acceso i pad 1-4 sono passi: le rullate dei loro suoni si fermano.
    void stopExtras() { for (int p = NumPads; p < NumSounds; ++p) latched[(size_t) p] = -1; }
    int topStep() const       { return heldSteps.empty() ? -1 : heldSteps.back(); }
    int roll (int p) const    { return controls.roll[(size_t) p].load(); }
    void erase (int s)        { heldSteps.erase (std::remove (heldSteps.begin(), heldSteps.end(), s), heldSteps.end()); }

    void apply()
    {
        controls.rollMode = rolling;
        controls.selected = sound;
        for (int p = 0; p < NumSounds; ++p)
        {
            int r = latched[(size_t) p];
            if (rolling && ! holding && target (p) && topStep() >= 0) r = topStep();
            controls.roll[(size_t) p] = r;
        }
    }

    Controls& controls;
    mutable std::mutex mutex;
    std::array<int, NumSounds> latched {};
    std::vector<int> heldSteps; // in ordine di pressione: comanda l'ultimo
    std::array<bool, NumSounds> down {};
    int sound = -1;
    bool rolling = false;
    bool holding = false;
};
} // namespace rd
