// pump SUB: parameters and factory presets (shared by the DSP and the UI).
#pragma once

#include "PumpParams.hpp"
#include <vector>

namespace pump { namespace sub {

// Parameter indices. Symbols (first column of params()) never change once released; append only.
//   kMode        DIVIDE: a flip-flop divider on the zero crossings of the detector band (gritty, imperfect tracking is the
//                character). TRACK: a clean sine at the tracked pitch. HIT: a thump triggered by each onset (kicks).
//   kOctave      -1, -2 or both (DIVIDE and TRACK).
//   kRangeLo/Hi  the detector band (about 30-300 Hz). kAttack / kRelease: its envelope follower. kGate: the level below
//                which the sub fades out (OFF at the bottom stop; in HIT it is the lowest onset that triggers).
//   kShape       DIVIDE: 0 = the raw square, 100 = filtered to nearly a sine. TRACK: 0 = triangle, 100 = pure sine.
//   kGlide       TRACK: how fast the sub follows the tracked pitch.
//   kNote..kDecay    HIT: the note of the thump, PUNCH (how far above it the pitch starts) falling over PUNCH TIME, DECAY.
//   kDrive       saturation on the sub only, level-compensated. kTone: low-pass on the sub.
//   kSubLevel / kDryLevel   the two levels; the dry goes to OFF. kDryLowCut: high-pass on the dry (OFF at the bottom stop)
//                so the generated sub can replace the original low end.
enum Param : int {
    kMode = 0, kOctave, kRangeLo, kRangeHi, kAttack, kRelease, kGate, kShape, kGlide, kNote, kPunch, kPunchTime, kDecay,
    kDrive, kTone, kSubLevel, kDryLevel, kDryLowCut, kBypass,
    kNumParams
};

enum Mode : int { kDivide = 0, kTrack, kHit, kNumModes };
enum Octave : int { kOct1 = 0, kOct2, kOctBoth, kNumOctaves };
static const char* const kModeNames[] = { "Divide", "Track", "Hit" };
static const char* const kOctaveNames[] = { "-1", "-2", "Both" };

constexpr float kRangeMin = 30.0f, kRangeMax = 300.0f;
constexpr float kGateOff = -80.0f;         // GATE's bottom stop: no gate
constexpr float kDryOff = -60.0f;          // DRY's bottom stop: no dry
constexpr float kDryLowCutOff = 20.0f;     // DRY LOW CUT's bottom stop: no high-pass
constexpr int kFirstNote = 21;             // NOTE's first value, MIDI 21 = A0 (C4 = 60)
constexpr int kNumNoteChoices = 40;        // A0 .. C4
inline bool gateActive(double db) { return db > kGateOff + 0.05; }
inline bool dryActive(double db) { return db > kDryOff + 0.05; }
inline bool dryLowCutActive(double hz) { return hz > kDryLowCutOff + 0.05; }

// "A0" .. "C4" (names as the pitch tracker prints them: MIDI 60 is C4)
static const char* const kNoteChoices[kNumNoteChoices] = {
    "A0", "A#0", "B0", "C1", "C#1", "D1", "D#1", "E1", "F1", "F#1", "G1", "G#1", "A1", "A#1", "B1", "C2", "C#2", "D2", "D#2", "E2",
    "F2", "F#2", "G2", "G#2", "A2", "A#2", "B2", "C3", "C#3", "D3", "D#3", "E3", "F3", "F#3", "G3", "G#3", "A3", "A#3", "B3", "C4" };
inline int noteIndex(int midi) { return midi - kFirstNote; }

inline const std::vector<ParamSpec>& params()
{
    static const std::vector<ParamSpec> v = []() {
    std::vector<ParamSpec> v;
    const unsigned A = kPAutomatable;
    // the mode and octave switches crossfade (10 ms), so they stay automatable
    v.push_back({ "mode", "Mode", "Mode", 0, kNumModes - 1, kDivide, PUnit::None, PScale::Linear, A | kPInteger, kModeNames, 1 });
    v.push_back({ "octave", "Octave", "Octave", 0, kNumOctaves - 1, kOct1, PUnit::None, PScale::Linear, A | kPInteger, kOctaveNames, 1 });
    v.push_back({ "range_lo", "Range Low", "Range Lo", kRangeMin, kRangeMax, 45, PUnit::Hz, PScale::Log, A, nullptr, 1 });
    v.push_back({ "range_hi", "Range High", "Range Hi", kRangeMin, kRangeMax, 160, PUnit::Hz, PScale::Log, A, nullptr, 1 });
    v.push_back({ "attack", "Attack", "Attack", 0.5f, 50.0f, 5.0f, PUnit::ms, PScale::Log, A, nullptr, 1 });
    v.push_back({ "release", "Release", "Release", 10.0f, 500.0f, 90.0f, PUnit::ms, PScale::Log, A, nullptr, 1 });
    v.push_back({ "gate", "Gate", "Gate", kGateOff, -20.0f, -55.0f, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "shape", "Shape", "Shape", 0, 100, 60, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "glide", "Glide", "Glide", 0, 300, 40, PUnit::ms, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "note", "Note", "Note", 0, kNumNoteChoices - 1, (float)noteIndex(33), PUnit::None, PScale::Linear, A | kPInteger, kNoteChoices, 1 });
    v.push_back({ "punch", "Punch", "Punch", 0, 100, 40, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "punch_time", "Punch Time", "Punch T", 5.0f, 300.0f, 45.0f, PUnit::ms, PScale::Log, A, nullptr, 1 });
    v.push_back({ "decay", "Decay", "Decay", 50.0f, 2000.0f, 400.0f, PUnit::ms, PScale::Log, A, nullptr, 1 });
    v.push_back({ "drive", "Drive", "Drive", 0, 100, 15, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "tone", "Tone", "Tone", 40.0f, 400.0f, 180.0f, PUnit::Hz, PScale::Log, A, nullptr, 1 });
    v.push_back({ "sub_level", "Sub Level", "Sub", -24, 12, 0, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "dry_level", "Dry Level", "Dry", kDryOff, 6, 0, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "dry_low_cut", "Dry Low Cut", "Dry Low Cut", kDryLowCutOff, 200.0f, kDryLowCutOff, PUnit::Hz, PScale::Log, A, nullptr, 1 });
    v.push_back({ "bypass", "Bypass", "Bypass", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean | kPBypass, nullptr, 1 });
    return v;
    }();
    return v;
}

// Factory presets. NOTE is an index from A0 (= MIDI note - 21): 7 E1, 10 G1, 12 A1.
inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> v = []() {
    std::vector<Preset> v;
    auto F = [&](const char* n, std::vector<PresetValue> p) { v.push_back({ n, std::move(p) }); };
    auto T = [&](const char* n, std::vector<PresetValue> p) { v.push_back({ n, std::move(p), "THICKEN" }); };
    auto G = [&](const char* n, std::vector<PresetValue> p) { v.push_back({ n, std::move(p), "GRIT" }); };
    auto K = [&](const char* n, std::vector<PresetValue> p) { v.push_back({ n, std::move(p), "HITS" }); };
    F("Default", {});
    T("Deep Track", { { "mode", 1 }, { "octave", 0 }, { "range_lo", 40 }, { "range_hi", 130 }, { "shape", 85 }, { "glide", 60 }, { "drive", 10 }, { "tone", 130 }, { "sub_level", -1 } });
    T("Two Down", { { "mode", 1 }, { "octave", 1 }, { "range_lo", 40 }, { "range_hi", 150 }, { "shape", 95 }, { "glide", 90 }, { "drive", 8 }, { "tone", 95 }, { "sub_level", 1 } });
    T("Bass Thickener", { { "mode", 1 }, { "octave", 0 }, { "range_lo", 45 }, { "range_hi", 250 }, { "shape", 55 }, { "drive", 35 }, { "tone", 200 }, { "sub_level", -6 }, { "dry_level", 0 } });
    T("Replace Low End", { { "mode", 0 }, { "octave", 0 }, { "shape", 75 }, { "drive", 20 }, { "tone", 200 }, { "dry_low_cut", 120 }, { "sub_level", -1 } });
    T("Rumble", { { "mode", 1 }, { "octave", 2 }, { "range_lo", 35 }, { "range_hi", 120 }, { "shape", 100 }, { "release", 300 }, { "glide", 120 }, { "tone", 70 }, { "sub_level", 3 }, { "dry_level", -9 } });
    T("Sub Only", { { "mode", 1 }, { "octave", 0 }, { "shape", 90 }, { "tone", 140 }, { "dry_level", -60 }, { "sub_level", 0 } });
    G("Octave Grit", { { "mode", 0 }, { "octave", 2 }, { "shape", 25 }, { "drive", 45 }, { "tone", 260 }, { "sub_level", -2 } });
    G("Dirty Divider", { { "mode", 0 }, { "octave", 2 }, { "range_hi", 220 }, { "attack", 2 }, { "release", 60 }, { "shape", 0 }, { "drive", 60 }, { "tone", 330 }, { "sub_level", -3 } });
    K("Kick Thump", { { "mode", 2 }, { "note", 12 }, { "punch", 55 }, { "punch_time", 38 }, { "decay", 300 }, { "gate", -45 }, { "drive", 20 }, { "tone", 160 } });
    K("Short Boom", { { "mode", 2 }, { "note", 7 }, { "punch", 80 }, { "punch_time", 25 }, { "decay", 160 }, { "gate", -45 }, { "drive", 30 }, { "tone", 220 }, { "sub_level", 1 } });
    K("Long Tail", { { "mode", 2 }, { "note", 10 }, { "punch", 30 }, { "punch_time", 70 }, { "decay", 1300 }, { "gate", -48 }, { "drive", 12 }, { "tone", 120 } });
    return v;
    }();
    return v;
}

}} // namespace pump::sub
