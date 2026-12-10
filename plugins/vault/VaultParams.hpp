// pump VAULT: parameters and factory presets (shared by the DSP and the UI).
// VAULT is a convolution reverb: an impulse response (one of the built-in spaces pump makes itself, or a file) is
// shaped without touching the file (START, LENGTH, STRETCH, REVERSE, ATTACK, DECAY, the cuts and TILT) and
// convolved with the input with no latency; PRE-DELAY, MOD, FREEZE, GATE, DUCK and WIDTH work on the result.
#pragma once

#include "PumpParams.hpp"
#include "dsp/Tempo.hpp"
#include <vector>

namespace pump { namespace vault {

// Parameter indices. Symbols (first column of params()) never change once released; append only.
enum Param : int {
    kSource = 0, kLibrary, kStart, kLength, kStretch, kReverse, kAttack, kDecay,
    kPredelay, kSync, kDivision, kLowCut, kHighCut, kTilt, kWidth, kMod, kFreeze,
    kDuck, kDuckRelease, kThresh, kGate, kMix, kOutGain, kBypass,
    kNumParams
};
// The parameters that change the impulse response itself (the shape is rebuilt off the audio thread when one moves):
// kSource .. kDecay and kLowCut .. kTilt.
inline bool isShapeParam(int i) { return (i >= kSource && i <= kDecay) || (i >= kLowCut && i <= kTilt); }

enum Source : int { kFromLibrary = 0, kFromFile };
static const char* const kSourceNames[] = { "LIBRARY", "FILE" };

// The built-in spaces (pump renders them itself: no recordings, no third-party files). Append only.
enum Lib : int {
    kSmallHall = 0, kConcertHall, kGrandHall, kWarmHall,
    kBooth, kWoodRoom, kLiveRoom, kTiledRoom,
    kStoneChamber, kEchoChamber,
    kBrightPlate, kDarkPlate,
    kShortSpring, kLongSpring,
    kChapel, kCathedral, kBasilica,
    kTunnel, kUnderpass,
    kSteelTank, kWaterTank, kCistern,
    kMetalSheet, kOilDrum, kBellChamber, kTinCan,
    kGlassCave, kIceCavern, kSwarm, kBlackHole, kCloud, kResonantHull,
    kNumLib
};
static const char* const kLibNames[] = {
    "Small Hall", "Concert Hall", "Grand Hall", "Warm Hall",
    "Booth", "Wood Room", "Live Room", "Tiled Room",
    "Stone Chamber", "Echo Chamber",
    "Bright Plate", "Dark Plate",
    "Short Spring", "Long Spring",
    "Chapel", "Cathedral", "Basilica",
    "Tunnel", "Underpass",
    "Steel Tank", "Water Tank", "Cistern",
    "Metal Sheet", "Oil Drum", "Bell Chamber", "Tin Can",
    "Glass Cave", "Ice Cavern", "Swarm", "Black Hole", "Cloud", "Resonant Hull"
};
static_assert(sizeof(kLibNames) / sizeof(kLibNames[0]) == kNumLib, "one name per built-in space");
// the families, for the menu's headings and the window
static const char* const kLibFamilies[] = { "HALLS", "ROOMS", "CHAMBERS", "PLATES", "SPRINGS", "CHURCHES", "TUNNELS", "TANKS", "METAL", "STRANGE" };
inline int libFamily(int l)
{
    if (l <= kWarmHall) return 0;
    if (l <= kTiledRoom) return 1;
    if (l <= kEchoChamber) return 2;
    if (l <= kDarkPlate) return 3;
    if (l <= kLongSpring) return 4;
    if (l <= kBasilica) return 5;
    if (l <= kUnderpass) return 6;
    if (l <= kCistern) return 7;
    if (l <= kTinCan) return 8;
    return 9;
}

constexpr float kStartMax = 95.0f;
constexpr float kLengthMin = 0.05f, kLengthMax = 20.0f;        // seconds; the top is ALL
constexpr float kStretchMin = 0.25f, kStretchMax = 4.0f;
constexpr float kAttackMax = 2000.0f;                           // ms
constexpr float kDecayMin = 0.1f, kDecayMax = 20.0f;            // seconds (T60 of the added envelope); the top is OFF
constexpr float kPredelayMax = 500.0f, kMaxSyncedMs = 1000.0f;
constexpr float kLowCutOff = 20.0f, kHighCutOff = 20000.0f;     // the end stops mean off
constexpr float kGateOff = 10.0f, kGateMax = 2000.0f;
constexpr int kMaxSyncNote = pump::kNote2;                      // up to a half note

inline bool lengthIsAll(double s) { return s >= kLengthMax - 0.05; }
inline bool decayIsOff(double s) { return s >= kDecayMax - 0.05; }
inline bool lowCutActive(double f) { return f > kLowCutOff + 0.5; }
inline bool highCutActive(double f) { return f < kHighCutOff - 100.0; }
inline bool gateActive(double ms) { return ms > kGateOff + 0.5; }

inline const std::vector<ParamSpec>& params()
{
    static const std::vector<ParamSpec> v = []() {
    std::vector<ParamSpec> v;
    const unsigned A = kPAutomatable;
    v.push_back({ "source", "Source", "Source", 0, 1, 0, PUnit::None, PScale::Linear, A | kPInteger, kSourceNames, 1 });
    v.push_back({ "library", "Library", "Library", 0, kNumLib - 1, kConcertHall, PUnit::None, PScale::Linear, A | kPInteger, kLibNames, 1 });
    v.push_back({ "start", "Start", "Start", 0, kStartMax, 0, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "length", "Length", "Length", kLengthMin, kLengthMax, kLengthMax, PUnit::Seconds, PScale::Log, A, nullptr, 1 });
    v.push_back({ "stretch", "Stretch", "Stretch", kStretchMin, kStretchMax, 1, PUnit::None, PScale::Log, A, nullptr, 1 });
    v.push_back({ "reverse", "Reverse", "Reverse", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean, nullptr, 1 });
    v.push_back({ "attack", "Attack", "Attack", 0, kAttackMax, 0, PUnit::ms, PScale::Power, A, nullptr, 3 });
    v.push_back({ "decay", "Decay", "Decay", kDecayMin, kDecayMax, kDecayMax, PUnit::Seconds, PScale::Log, A, nullptr, 1 });
    v.push_back({ "predelay", "Pre-delay", "Pre-delay", 0, kPredelayMax, 0, PUnit::ms, PScale::Power, A, nullptr, 2 });
    v.push_back({ "sync", "Pre-delay Sync", "Sync", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean, nullptr, 1 });
    v.push_back({ "division", "Pre-delay Division", "Division", 0, kMaxSyncNote, kNote16, PUnit::None, PScale::Linear, A | kPInteger, kNoteNames, 1 });
    v.push_back({ "low_cut", "Low Cut", "Low Cut", kLowCutOff, 1000, kLowCutOff, PUnit::Hz, PScale::Log, A, nullptr, 1 });
    v.push_back({ "high_cut", "High Cut", "High Cut", 1000, kHighCutOff, kHighCutOff, PUnit::Hz, PScale::Log, A, nullptr, 1 });
    v.push_back({ "tilt", "Tilt", "Tilt", -12, 12, 0, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "width", "Width", "Width", 0, 200, 100, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "mod", "Mod", "Mod", 0, 100, 0, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "freeze", "Freeze", "Freeze", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean, nullptr, 1 });
    v.push_back({ "duck", "Duck", "Duck", 0, 100, 0, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "duck_release", "Duck Release", "Release", 30, 1500, 250, PUnit::ms, PScale::Log, A, nullptr, 1 });
    v.push_back({ "thresh", "Threshold", "Threshold", -60, 0, -30, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "gate", "Gate", "Gate", kGateOff, kGateMax, kGateOff, PUnit::ms, PScale::Log, A, nullptr, 1 });
    v.push_back({ "mix", "Mix", "Mix", 0, 100, 30, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "out_gain", "Output Gain", "Output", -24, 24, 0, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "bypass", "Bypass", "Bypass", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean | kPBypass, nullptr, 1 });
    return v;
    }();
    return v;
}

// Factory presets: every one picks a built-in space (a preset never touches the file).
inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> v = []() {
    std::vector<Preset> v;
    auto F = [&](const char* n, std::vector<PresetValue> p) {
        if (!p.empty()) p.insert(p.begin(), { "source", (float)kFromLibrary });   // (a preset picks a built-in space, even over a loaded file)
        v.push_back({ n, std::move(p) });
    };
    F("Default", {});
    F("Concert Hall", { { "library", kConcertHall }, { "predelay", 18 }, { "low_cut", 90 }, { "mix", 26 } });
    F("Small Booth", { { "library", kBooth }, { "mix", 20 }, { "low_cut", 120 } });
    F("Warm Wood Room", { { "library", kWoodRoom }, { "predelay", 6 }, { "tilt", -2 }, { "mix", 24 } });
    F("Bright Plate", { { "library", kBrightPlate }, { "predelay", 12 }, { "low_cut", 140 }, { "mix", 24 } });
    F("Long Spring", { { "library", kLongSpring }, { "low_cut", 160 }, { "mod", 15 }, { "mix", 28 } });
    F("Stone Chapel", { { "library", kChapel }, { "predelay", 25 }, { "low_cut", 110 }, { "mix", 30 } });
    F("Cathedral Swell", { { "library", kCathedral }, { "attack", 350 }, { "predelay", 40 }, { "low_cut", 150 }, { "mix", 34 } });
    F("Reverse Hall", { { "library", kGrandHall }, { "reverse", 1 }, { "length", 2.6f }, { "mix", 38 } });
    F("Gated Plate", { { "library", kBrightPlate }, { "gate", 260 }, { "thresh", -32 }, { "low_cut", 180 }, { "mix", 40 } });
    F("Ducked Hall", { { "library", kConcertHall }, { "duck", 70 }, { "duck_release", 320 }, { "sync", 1 }, { "division", kNote16 }, { "mix", 34 } });
    F("Steel Tank", { { "library", kSteelTank }, { "low_cut", 100 }, { "mix", 28 } });
    F("Tunnel Echo", { { "library", kTunnel }, { "high_cut", 9000 }, { "mix", 30 } });
    F("Bell Chamber", { { "library", kBellChamber }, { "predelay", 10 }, { "mix", 30 } });
    F("Endless Cloud", { { "library", kCloud }, { "mod", 55 }, { "low_cut", 120 }, { "width", 150 }, { "mix", 40 } });
    F("Black Hole", { { "library", kBlackHole }, { "stretch", 1.4f }, { "low_cut", 80 }, { "mix", 45 } });
    F("Tiny Metal Box", { { "library", kTinCan }, { "stretch", 0.6f }, { "high_cut", 12000 }, { "mix", 34 } });
    F("Glass Shimmer", { { "library", kGlassCave }, { "tilt", 4 }, { "mod", 40 }, { "low_cut", 200 }, { "mix", 32 } });
    F("Wide Live Room", { { "library", kLiveRoom }, { "width", 170 }, { "predelay", 8 }, { "mix", 26 } });
    return v;
    }();
    return v;
}

}} // namespace pump::vault
