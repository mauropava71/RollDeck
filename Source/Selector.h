// Logica dei pad: quale suono e' scelto e con quale passo suona. C++ puro.
// La usano l'interfaccia e il thread MIDI; il thread audio legge solo Controls.
#pragma once
#include <mutex>

#include "Engine.h"

namespace rd
{
class Selector
{
public:
    explicit Selector (Controls& c) : controls (c) {}

    // Pad 5-8: sceglie il suono. Con un passo acceso la rullata passa a lui,
    // altrimenti fa un colpo solo. Con Hold i suoni gia' avviati restano.
    void pressSound (int p)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        const int previous = sound;
        sound = p;
        if (holding)
        {
            if (previous < 0 && step >= 0 && roll (p) < 0)
                setRoll (p, step);
            else if (roll (p) < 0)
                tap (p);
            step = -1;
        }
        else if (step >= 0)
            onlySelected();
        else
            tap (p);
    }

    // Pad 1-4: accende il passo del suono scelto; ripremendolo lo spegne.
    void pressStep (int s)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        if (holding && sound >= 0)
        {
            setRoll (sound, roll (sound) == s ? -1 : s);
            return;
        }
        step = step == s ? -1 : s;
        if (! holding)
            onlySelected();
    }

    // Passi scelti dal menu di un suono (2 e 4, Levare).
    void useStep (int p, int s)
    {
        {
            const std::lock_guard<std::mutex> lock (mutex);
            sound = p;
            if (! holding)
                onlySelected(); // ferma la rullata del suono precedente
        }
        pressStep (s);
    }

    // Spegnendo Hold si ferma tutto.
    void setHold (bool on)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        if (on == holding) return;
        holding = on;
        if (on && sound >= 0)
            step = -1;
        if (! on)
        {
            step = -1;
            for (int q = 0; q < NumPads; ++q)
                setRoll (q, -1);
        }
    }

    bool hold() const         { const std::lock_guard<std::mutex> lock (mutex); return holding; }
    int selectedSound() const { const std::lock_guard<std::mutex> lock (mutex); return sound; }

    // Il passo da mostrare acceso: con Hold ogni suono ha il suo.
    int shownStep() const
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return holding && sound >= 0 ? roll (sound) : step;
    }

private:
    int roll (int p) const      { return controls.roll[(size_t) p].load(); }
    void setRoll (int p, int s) { controls.roll[(size_t) p] = s; }
    void tap (int p)            { controls.tap[(size_t) p] = true; }
    void onlySelected()
    {
        for (int q = 0; q < NumPads; ++q)
            setRoll (q, q == sound ? step : -1);
    }

    Controls& controls;
    mutable std::mutex mutex;
    int sound = -1, step = -1;
    bool holding = false;
};
} // namespace rd
