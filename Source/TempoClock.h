// Tempo: da Ableton Link (rekordbox) oppure manuale / tap.
#pragma once
#include <ableton/Link.hpp>
#include <ableton/link/HostTimeFilter.hpp>
#include <atomic>
#include <cmath>

namespace rd
{
class TempoClock
{
public:
    std::atomic<double> manualBpm { 128.0 };
    std::atomic<double> offsetMs { 0.0 };     // correzione fine della latenza
    std::atomic<bool> alignRequest { false }; // "questo e' il battere"
    std::atomic<double> currentBpm { 128.0 }, currentBeat { 0.0 };

    TempoClock() : link (128.0) {}

    void setLink (bool shouldBeOn) { link.enable (shouldBeOn); }
    bool isLinkOn() const { return link.isEnabled(); }
    int peers() const { return (int) link.numPeers(); }

    void reset()
    {
        filter.reset();
        sampleTime = 0;
    }

    // Chiamata dal thread audio. Ritorna il battito del primo campione del blocco.
    double advance (int numSamples, double sampleRate, double outputLatencySeconds, double& bpm)
    {
        const auto host = filter.sampleTimeToHostTime (sampleTime);
        sampleTime += numSamples;
        const auto at = host + std::chrono::microseconds ((long long) ((outputLatencySeconds + offsetMs.load() * 0.001) * 1.0e6));
        const bool align = alignRequest.exchange (false);
        double beat;

        if (link.isEnabled() && link.numPeers() > 0)
        {
            const auto state = link.captureAudioSessionState();
            bpm = state.tempo();
            // BATTERE sceglie quale battito e' il primo: si sposta di battiti interi,
            // cosi' resta la fase di Link e non entrano i riflessi di chi preme.
            if (align) linkShift = -std::round (state.beatAtTime (host, 4.0));
            beat = state.beatAtTime (at, 4.0) + linkShift;
            manualPosition = beat;
        }
        else
        {
            bpm = manualBpm.load();
            // senza Link il battito 0 e' l'istante della pressione, latenza compresa
            const double lead = (outputLatencySeconds + offsetMs.load() * 0.001) * bpm / 60.0;
            if (align) manualPosition = lead;
            beat = manualPosition;
            manualPosition += numSamples * bpm / (60.0 * sampleRate);
        }

        currentBpm = bpm;
        currentBeat = beat;
        return beat;
    }

private:
    ableton::Link link;
    ableton::link::HostTimeFilter<ableton::Link::Clock> filter;
    double sampleTime = 0, manualPosition = 0, linkShift = 0;
};
} // namespace rd
