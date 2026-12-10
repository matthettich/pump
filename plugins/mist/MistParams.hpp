// pump MIST: parameters and factory presets (shared by the DSP and the UI).
// MIST is an immersive chorus layer: a bank of slowly drifting chorus voices and a swept phaser / dispersion chain
// feed a diffuse reverb network whose delay lines drift as well, so the chorus and the reverb blur into one wash.
#pragma once

#include "PumpParams.hpp"
#include "dsp/Tempo.hpp"
#include <vector>

namespace pump { namespace mist {

// Parameter indices. Symbols (first column of params()) never change once released; append only.
//   kDecay       how long the wash rings: time to -60 dB, 50 ms (chorus only) to 60 s; the top of the range is INF
//   kDensity     sparse, airy chorus voices (2) to a dense bank (8) and a thicker, more diffuse network
//   kSpread      stereo width: 0 = mono wash, 100 = every voice and line placed apart and decorrelated
//   kScale       size of the network: the delay lengths of the voices and lines, tight and tape-like to a huge hall
//   kMotion      the modulation: rate and depth together, from still to seasick (kSync: depth only, the rate is kDivision)
//   kDisperse    the swept phaser stages and the long dispersive all-passes: chirpy, smeared, phasey
//   kResonance   regeneration around the chorus and the dispersion chain: swirling, resonant phasing (negative inverts)
//   kTone        a tilt of the wash and the darkness of the network's loop: dark to bright
//   kLowCut      high-pass on the wash (at 20 Hz it only removes DC, and still runs)
//   kFreeze      hold the network: the input is closed and the tail stops decaying
enum Param : int {
    kDecay = 0, kDensity, kSpread, kScale, kMotion, kSync, kDivision, kDisperse, kResonance, kTone, kLowCut,
    kMix, kOutGain, kFreeze, kBypass,
    kNumParams
};

constexpr float kDecayMin = 0.05f, kDecayMax = 60.0f;   // s; kDecayMax = INF
constexpr float kLowCutOff = 20.0f;
inline bool decayIsInf(double s) { return s >= kDecayMax - 0.5; }
inline bool lowCutActive(double f) { return f > kLowCutOff + 0.05; }

inline const std::vector<ParamSpec>& params()
{
    static const std::vector<ParamSpec> v = []() {
    std::vector<ParamSpec> v;
    const unsigned A = kPAutomatable;
    v.push_back({ "decay", "Decay", "Decay", kDecayMin, kDecayMax, 4.0f, PUnit::Seconds, PScale::Log, A, nullptr, 1 });
    v.push_back({ "density", "Density", "Density", 0, 100, 60, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "spread", "Spread", "Spread", 0, 100, 75, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "scale", "Scale", "Scale", 0, 100, 45, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "motion", "Motion", "Motion", 0, 100, 35, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "sync", "Sync", "Sync", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean, nullptr, 1 });
    v.push_back({ "division", "Division", "Division", 0, kNumNotes - 1, kNote1, PUnit::None, PScale::Linear, A | kPInteger, kNoteNames, 1 });
    v.push_back({ "disperse", "Disperse", "Disperse", 0, 100, 35, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "resonance", "Resonance", "Resonance", -95, 95, 0, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "tone", "Tone", "Tone", -100, 100, 0, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "low_cut", "Low Cut", "Low Cut", kLowCutOff, 1000, 80, PUnit::Hz, PScale::Log, A, nullptr, 1 });
    v.push_back({ "mix", "Mix", "Mix", 0, 100, 40, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "out_gain", "Output Gain", "Output", -24, 24, 0, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "freeze", "Freeze", "Freeze", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean, nullptr, 1 });
    v.push_back({ "bypass", "Bypass", "Bypass", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean | kPBypass, nullptr, 1 });
    return v;
    }();
    return v;
}

// Factory presets. DECAY 60 = INF. Division 11 = 1/4, 14 = 1/2, 16 = 1/1.
inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> v = []() {
    std::vector<Preset> v;
    auto F = [&](const char* n, std::vector<PresetValue> p) { v.push_back({ n, std::move(p) }); };
    F("Default", {});
    F("Tape Movement", { { "decay", 0.05f }, { "density", 25 }, { "spread", 40 }, { "scale", 5 }, { "motion", 45 }, { "disperse", 0 },
                         { "tone", -25 }, { "mix", 50 } });
    F("Gentle Widening", { { "decay", 0.2f }, { "density", 45 }, { "spread", 100 }, { "scale", 20 }, { "motion", 12 }, { "disperse", 10 },
                           { "mix", 30 } });
    F("Silk Chorus", { { "decay", 0.1f }, { "density", 70 }, { "spread", 85 }, { "scale", 30 }, { "motion", 25 }, { "disperse", 20 },
                       { "tone", 10 }, { "mix", 45 } });
    F("Airy Voices", { { "decay", 0.8f }, { "density", 10 }, { "spread", 90 }, { "scale", 40 }, { "motion", 30 }, { "disperse", 15 },
                       { "tone", 35 }, { "mix", 40 } });
    F("Seasick Pad", { { "decay", 1.5f }, { "density", 55 }, { "spread", 80 }, { "scale", 35 }, { "motion", 90 }, { "disperse", 30 },
                       { "tone", -20 }, { "mix", 50 } });
    F("Small Room Haze", { { "decay", 0.9f }, { "density", 65 }, { "spread", 70 }, { "scale", 15 }, { "motion", 20 }, { "disperse", 25 },
                           { "mix", 35 } });
    F("Dusk Plate", { { "decay", 2.8f }, { "density", 85 }, { "spread", 85 }, { "scale", 50 }, { "motion", 22 }, { "disperse", 40 },
                      { "tone", -15 }, { "low_cut", 120 }, { "mix", 40 } });
    F("Wide Hall", { { "decay", 6.0f }, { "density", 75 }, { "spread", 100 }, { "scale", 75 }, { "motion", 30 }, { "disperse", 35 },
                     { "low_cut", 100 }, { "mix", 38 } });
    F("Cathedral Wash", { { "decay", 14.0f }, { "density", 90 }, { "spread", 100 }, { "scale", 95 }, { "motion", 35 }, { "disperse", 45 },
                          { "tone", -30 }, { "low_cut", 150 }, { "mix", 42 } });
    F("Endless Mist", { { "decay", 60.0f }, { "density", 80 }, { "spread", 95 }, { "scale", 70 }, { "motion", 40 }, { "disperse", 50 },
                        { "tone", -10 }, { "low_cut", 140 }, { "mix", 45 } });
    F("Shimmer Veil", { { "decay", 8.0f }, { "density", 60 }, { "spread", 100 }, { "scale", 60 }, { "motion", 55 }, { "disperse", 60 },
                        { "tone", 55 }, { "low_cut", 200 }, { "mix", 40 } });
    F("Slow Swirl", { { "decay", 3.5f }, { "density", 55 }, { "spread", 90 }, { "scale", 45 }, { "motion", 40 }, { "disperse", 70 },
                      { "resonance", 55 }, { "mix", 45 } });
    F("Resonant Phase", { { "decay", 1.2f }, { "density", 40 }, { "spread", 85 }, { "scale", 25 }, { "motion", 50 }, { "disperse", 85 },
                          { "resonance", 80 }, { "tone", 15 }, { "mix", 50 } });
    F("Inverted Sweep", { { "decay", 2.0f }, { "density", 50 }, { "spread", 80 }, { "scale", 30 }, { "motion", 60 }, { "disperse", 75 },
                          { "resonance", -70 }, { "mix", 45 } });
    F("Glass Chirps", { { "decay", 3.0f }, { "density", 35 }, { "spread", 100 }, { "scale", 40 }, { "motion", 20 }, { "disperse", 100 },
                        { "resonance", 25 }, { "tone", 40 }, { "mix", 50 } });
    F("Drowned Bells", { { "decay", 10.0f }, { "density", 30 }, { "spread", 100 }, { "scale", 80 }, { "motion", 70 }, { "disperse", 90 },
                         { "resonance", 60 }, { "tone", -40 }, { "mix", 50 } });
    F("Synced Tides", { { "sync", 1 }, { "division", 16 }, { "decay", 5.0f }, { "density", 65 }, { "spread", 90 }, { "scale", 55 },
                        { "motion", 55 }, { "disperse", 50 }, { "resonance", 30 }, { "mix", 42 } });
    F("Held Breath", { { "decay", 30.0f }, { "density", 100 }, { "spread", 100 }, { "scale", 90 }, { "motion", 15 }, { "disperse", 20 },
                       { "tone", -35 }, { "low_cut", 120 }, { "mix", 55 } });
    return v;
    }();
    return v;
}

}} // namespace pump::mist
