// pump VINTAGE: parameters, the sampler models and the factory presets (shared by the DSP and the UI).
#pragma once

#include "PumpParams.hpp"
#include <vector>

namespace pump { namespace vintage {

// Parameter indices. Symbols (first column of params()) never change once released; append only.
//   kModel    which sampler's converters (kModels).
//   kDrive    level into the converter; positive drive is taken off again after it.
//   kFilter   the output filter: 0 = RAW (the held steps and their images), 1..100 % darker.
//   kRate     scales the model's own sample rate down (25..100 %): the pitched-down sound.
//   kNoise    hiss, and 60 Hz hum on the models that have it.
enum Param : int { kModel = 0, kDrive, kFilter, kRate, kNoise, kMix, kOutGain, kBypass, kNumParams };

struct Model {
    double rate;          // the machine's sample rate (Hz)
    int bits;
    bool companded;       // µ-law style curve: finer steps when quiet
    double antiAlias;     // input low-pass cut as a fraction of the rate (0: none, so it aliases)
    bool softClip;        // converter stage clips softly (tanh) instead of hard
    double hiss, hum;     // relative noise amounts
};
constexpr int kNumModels = 8;
// Order and numbers are those of Thunder Plus's `vsamp` effect: never reorder (sessions store the index).
static constexpr Model kModels[kNumModels] = {
    { 26040.0, 12, false, 0.0,  false, 0.6,  0.2 },   // a 12-bit drum sampler with no anti-alias filter
    { 27500.0, 12, false, 0.0,  false, 0.6,  0.2 },   // its predecessor, a little faster
    { 40000.0, 12, false, 0.42, true,  0.5,  0.3 },   // a 12-bit sampling drum workstation with a soft front end
    { 31250.0, 16, false, 0.42, false, 0.3,  0.0 },   // a phrase sampler's four quality grades: best,
    { 15630.0, 16, false, 0.42, false, 0.3,  0.0 },   //   standard,
    {  7810.0, 16, false, 0.42, false, 0.35, 0.0 },   //   low 1,
    {  3910.0, 16, false, 0.42, false, 0.4,  0.0 },   //   low 2
    { 27778.0,  8, true,  0.4,  false, 0.8,  0.3 },   // an 8-bit companded keyboard sampler
};
static const char* const kModelNames[kNumModels] = { "12-BIT 26K", "12-BIT 27K", "12-BIT 40K SOFT", "16-BIT 31K", "16-BIT 15K",
                                                     "16-BIT 7.8K", "16-BIT 3.9K", "8-BIT 27K COMPANDED" };

// ---- parameter values -> the core's values (Thunder Plus's 0..255 controls) ------------------------------------------
// DRIVE dB -> 0..255 (128 = 0 dB, 128 steps = 12 dB; +12 dB is the top step, 255 = +11.9 dB)
inline int coreDrive(double db) { return (int)std::max(0.0, std::min(255.0, std::floor(128.0 + db * (128.0 / 12.0) + 0.5))); }
// FILTER % -> 0..255 (0 is RAW; anything above 0 filters)
inline int coreFilter(double pc) { return pc > 0.0 ? (int)std::max(1.0, std::min(255.0, std::floor(pc * 2.55 + 0.5))) : 0; }
inline double coreRate(double pc) { return std::max(0.25, std::min(1.0, pc / 100.0)); }
// NOISE and MIX % -> 0..1; a value within float rounding of one of the 255 steps is that step exactly (n / 255)
inline double coreUnit(double pc)
{
    const double s = pc * 2.55, n = std::floor(s + 0.5);
    return std::max(0.0, std::min(1.0, std::fabs(s - n) < 1e-4 ? n / 255.0 : pc / 100.0));
}
// a 0..255 step as the percentage a parameter holds
constexpr float step255(int n) { return (float)(n * 100.0 / 255.0); }
constexpr float driveDbOf(int d) { return (float)((d - 128) * 12.0 / 128.0); }

inline const std::vector<ParamSpec>& params()
{
    static const std::vector<ParamSpec> v = []() {
    std::vector<ParamSpec> v;
    const unsigned A = kPAutomatable;
    v.push_back({ "model", "Model", "Model", 0, kNumModels - 1, 0, PUnit::None, PScale::Linear, A | kPInteger, kModelNames, 1 });
    v.push_back({ "drive", "Drive", "Drive", -12, 12, 0, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "filter", "Filter", "Filter", 0, 100, step255(120), PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "rate", "Rate", "Rate", 25, 100, 100, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "noise", "Noise", "Noise", 0, 100, step255(70), PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "mix", "Mix", "Mix", 0, 100, 100, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "out_gain", "Output Gain", "Output", -24, 24, 0, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "bypass", "Bypass", "Bypass", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean | kPBypass, nullptr, 1 });
    return v;
    }();
    return v;
}

// Factory presets. The first nine after Default are Thunder Plus's (FX_FACTORY.vsamp), with its 0..255 values.
inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> v = []() {
    std::vector<Preset> v;
    auto F = [&](const char* n, std::vector<PresetValue> p) { v.push_back({ n, std::move(p) }); };
    auto M = [&](const char* n, std::vector<PresetValue> p) { v.push_back({ n, std::move(p), "MORE" }); };
    F("Default", {});
    F("12-bit 26K filtered", { { "model", 0 }, { "filter", step255(150) } });
    F("12-bit 26K raw", { { "model", 0 }, { "filter", 0 } });
    F("12-bit pitched down", { { "model", 0 }, { "filter", step255(110) }, { "rate", 25 } });
    F("40K soft warm", { { "model", 2 }, { "drive", driveDbOf(170) }, { "filter", step255(120) } });
    F("16-bit standard", { { "model", 4 }, { "filter", step255(90) } });
    F("16-bit lo-fi 1", { { "model", 5 }, { "filter", step255(60) }, { "noise", step255(110) } });
    F("16-bit lo-fi 2", { { "model", 6 }, { "filter", step255(40) }, { "noise", step255(130) } });
    F("Companded 8-bit", { { "model", 7 }, { "filter", step255(110) } });
    F("12-bit 27K dusty", { { "model", 1 }, { "filter", step255(130) }, { "noise", step255(150) } });
    M("Hot into the converter", { { "model", 0 }, { "drive", 9 }, { "filter", step255(100) } });
    M("Half speed drums", { { "model", 1 }, { "drive", 4.5f }, { "filter", 0 }, { "rate", 50 } });
    M("Grit underneath", { { "model", 7 }, { "drive", 6 }, { "filter", step255(80) }, { "rate", 60 }, { "mix", 35 } });
    M("Clean-ish, no noise", { { "model", 3 }, { "filter", step255(30) }, { "noise", 0 } });
    return v;
    }();
    return v;
}

}} // namespace pump::vintage
