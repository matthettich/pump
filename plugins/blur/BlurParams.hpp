// pump BLUR: parameters and factory presets (shared by the DSP and the UI).
// BLUR is a spectral delay: an STFT whose every bin has a delay line of complex frames with feedback.
#pragma once

#include "PumpParams.hpp"
#include "dsp/Tempo.hpp"
#include <vector>

namespace pump { namespace blur {

// Parameter indices. Symbols (first column of params()) never change once released; append only.
//   kTime / kSync / kDivision   the longest delay, 10 ms - 4 s; with kSync a note division of the host tempo (limited to 4 s).
//                   Delays are whole frames of the FFT (a quarter of its size), so a time moves in steps of one hop: changes
//                   glide (the read points slew and crossfade), they never jump. The shortest delay is one hop.
//   kShape          how the delay is spread across frequency: Flat (every bin TIME), Tilt, Scatter (a delay per bin from a
//                   seeded random table), Steps (bins grouped in bands with stepped times), Zigzag (a triangle across the bins).
//   kTilt           Tilt: -100 % lows later .. +100 % highs later.   kScatter  how far each bin's delay is spread (0-100 %).
//   kSteps          the number of bands of Steps (2-32).            kZigzag   the teeth of Zigzag (1-16).
//   kFeedback       0-110 %: above 100 the loop soft-limits per bin and as a whole (it self-oscillates but stays bounded).
//   kFbTilt         how the repeats' level changes across frequency: + highs ring longer, - highs die sooner.
//   kDamp           a low-pass in the loop (each repeat loses more of the highs).
//   kFreeze         holds the delay lines: no new input, loop gain 1 (a short fade in and out).
//   kShift          -12..+12 st: the repeats' bins are moved by a phase vocoder, so repeats climb or fall.
//   kBlur           smears the repeats' magnitudes across time (0-100 %).
//   kPhase          Keep, Drift (the repeats' phases wander) or Random (a new random phase every pass: washy, dreamy).
//   kLow / kHigh    the range of frequencies that is delayed; kOutside: the rest passes (dry, time-aligned) or is muted.
//   kWidth          0-100 %: the right channel gets the mirrored curve and a longer time, the left a shorter one.
//   kFftSize        512 .. 8192 samples at 48 kHz (doubled at 88.2 kHz and up, quadrupled from 176.4 kHz): not automatable
//                   (the latency is the window), switching fades out and in.
enum Param : int {
    kTime = 0, kSync, kDivision, kShape, kTilt, kScatter, kSteps, kZigzag, kFeedback, kFbTilt, kDamp, kFreeze, kShift, kBlur,
    kPhase, kLow, kHigh, kOutside, kWidth, kFftSize, kMix, kOutGain, kBypass,
    kNumParams
};

enum Shape : int { kFlat = 0, kTiltShape, kScatterShape, kStepsShape, kZigzagShape, kNumShapes };
static const char* const kShapeNames[] = { "Flat", "Tilt", "Scatter", "Steps", "Zigzag" };
static const char* const kPhaseNames[] = { "Keep", "Drift", "Random" };
static const char* const kOutsideNames[] = { "Pass", "Mute" };

constexpr int kNumSizes = 5;
constexpr int kSizeSamples[kNumSizes] = { 512, 1024, 2048, 4096, 8192 };   // at 44.1 / 48 kHz
static const char* const kSizeNames[] = { "512", "1024", "2048", "4096", "8192" };

constexpr float kTimeMin = 10.0f, kTimeMax = 4000.0f;   // ms
constexpr float kFeedbackMax = 110.0f;
constexpr float kLowMin = 20.0f, kHighMax = 20000.0f;
constexpr int kStepsMin = 2, kStepsMax = 32, kZigMax = 16;

// The FFT size at a sample rate: the sizes are for 44.1 / 48 kHz, doubled from 88.2 kHz and quadrupled from 176.4 kHz so
// the times stay the same.
inline int sizeFor(double sr, int index)
{
    const int i = index < 0 ? 0 : (index >= kNumSizes ? kNumSizes - 1 : index);
    return kSizeSamples[i] * (sr >= 176000.0 ? 4 : (sr >= 88000.0 ? 2 : 1));
}

inline const std::vector<ParamSpec>& params()
{
    static const std::vector<ParamSpec> v = []() {
    std::vector<ParamSpec> v;
    const unsigned A = kPAutomatable;
    v.push_back({ "time", "Time", "Time", kTimeMin, kTimeMax, 400, PUnit::ms, PScale::Log, A, nullptr, 1 });
    v.push_back({ "sync", "Sync", "Sync", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean, nullptr, 1 });
    v.push_back({ "division", "Division", "Division", 0, kNumNotes - 1, kNote8, PUnit::None, PScale::Linear, A | kPInteger, kNoteNames, 1 });
    v.push_back({ "shape", "Shape", "Shape", 0, kNumShapes - 1, kTiltShape, PUnit::None, PScale::Linear, A | kPInteger, kShapeNames, 1 });
    v.push_back({ "tilt", "Tilt", "Tilt", -100, 100, 60, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "scatter", "Scatter", "Scatter", 0, 100, 70, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "steps", "Steps", "Steps", kStepsMin, kStepsMax, 8, PUnit::None, PScale::Linear, A | kPInteger, nullptr, 1 });
    v.push_back({ "zigzag", "Zigzag", "Zigzag", 1, kZigMax, 4, PUnit::None, PScale::Linear, A | kPInteger, nullptr, 1 });
    v.push_back({ "feedback", "Feedback", "Feedback", 0, kFeedbackMax, 40, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "fb_tilt", "Feedback Tilt", "FB Tilt", -100, 100, 0, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "damp", "Damp", "Damp", 0, 100, 20, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "freeze", "Freeze", "Freeze", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean, nullptr, 1 });
    v.push_back({ "shift", "Shift", "Shift", -12, 12, 0, PUnit::None, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "blur", "Blur", "Blur", 0, 100, 0, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "phase", "Phase", "Phase", 0, 2, 0, PUnit::None, PScale::Linear, A | kPInteger, kPhaseNames, 1 });
    v.push_back({ "low", "Low", "Low", kLowMin, kHighMax, kLowMin, PUnit::Hz, PScale::Log, A, nullptr, 1 });
    v.push_back({ "high", "High", "High", kLowMin, kHighMax, kHighMax, PUnit::Hz, PScale::Log, A, nullptr, 1 });
    v.push_back({ "outside", "Outside Range", "Outside", 0, 1, 0, PUnit::None, PScale::Linear, A | kPInteger, kOutsideNames, 1 });
    v.push_back({ "width", "Width", "Width", 0, 100, 30, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "fft_size", "FFT Size", "FFT", 0, kNumSizes - 1, 2, PUnit::None, PScale::Linear, kPInteger, kSizeNames, 1 });   // not automatable
    v.push_back({ "mix", "Mix", "Mix", 0, 100, 40, PUnit::Percent, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "out_gain", "Output Gain", "Output", -24, 24, 0, PUnit::dB, PScale::Linear, A, nullptr, 1 });
    v.push_back({ "bypass", "Bypass", "Bypass", 0, 1, 0, PUnit::None, PScale::Linear, A | kPBoolean | kPBypass, nullptr, 1 });
    return v;
    }();
    return v;
}

// Factory presets. Shapes: 0 Flat, 1 Tilt, 2 Scatter, 3 Steps, 4 Zigzag. FFT sizes: 0 = 512 .. 4 = 8192 (at 48 kHz).
// Notes: 5 = 1/16, 8 = 1/8, 11 = 1/4. Phase: 0 Keep, 1 Drift, 2 Random. Outside: 0 Pass, 1 Mute.
inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> v = []() {
    std::vector<Preset> v;
    auto F = [&](const char* n, std::vector<PresetValue> p) { v.push_back({ n, std::move(p) }); };
    F("Default", {});
    F("Subtle Smear", { { "shape", 2 }, { "scatter", 25 }, { "time", 90 }, { "feedback", 35 }, { "damp", 30 }, { "blur", 40 }, { "width", 40 }, { "fft_size", 2 }, { "mix", 35 } });
    F("Scattered Shimmer", { { "shape", 2 }, { "scatter", 85 }, { "time", 700 }, { "feedback", 72 }, { "damp", 30 }, { "shift", 7 }, { "phase", 1 }, { "width", 60 }, { "fft_size", 3 }, { "mix", 45 } });
    F("Climbing Bins", { { "shape", 1 }, { "tilt", 100 }, { "time", 1200 }, { "feedback", 88 }, { "fb_tilt", -20 }, { "damp", 35 }, { "shift", 2 }, { "blur", 20 }, { "width", 40 }, { "fft_size", 3 }, { "mix", 50 } });
    F("Falling Bins", { { "shape", 1 }, { "tilt", -100 }, { "time", 900 }, { "feedback", 80 }, { "damp", 25 }, { "shift", -5 }, { "width", 40 }, { "fft_size", 3 }, { "mix", 50 } });
    F("Frozen Pad", { { "shape", 2 }, { "scatter", 100 }, { "time", 1500 }, { "feedback", 100 }, { "damp", 10 }, { "blur", 60 }, { "phase", 2 }, { "width", 100 }, { "fft_size", 4 }, { "mix", 70 } });
    F("Stepped Rhythm", { { "sync", 1 }, { "division", 8 }, { "shape", 3 }, { "steps", 8 }, { "feedback", 55 }, { "damp", 15 }, { "width", 40 }, { "fft_size", 1 }, { "mix", 50 } });
    F("Zigzag Wash", { { "shape", 4 }, { "zigzag", 6 }, { "time", 500 }, { "feedback", 62 }, { "blur", 50 }, { "phase", 1 }, { "width", 50 }, { "fft_size", 3 }, { "mix", 45 } });
    F("Low Bloom", { { "shape", 1 }, { "tilt", 40 }, { "time", 1000 }, { "feedback", 75 }, { "blur", 60 }, { "high", 600 }, { "fft_size", 4 }, { "mix", 55 } });
    F("Air Trail", { { "shape", 2 }, { "scatter", 60 }, { "time", 350 }, { "feedback", 66 }, { "fb_tilt", 60 }, { "damp", 0 }, { "shift", 12 }, { "low", 3500 }, { "width", 70 }, { "fft_size", 2 }, { "mix", 40 } });
    F("Mirror Width", { { "shape", 1 }, { "tilt", 80 }, { "time", 450 }, { "feedback", 45 }, { "width", 100 }, { "fft_size", 2 }, { "mix", 50 } });
    F("Ghost Choir", { { "shape", 2 }, { "scatter", 90 }, { "time", 900 }, { "feedback", 86 }, { "damp", 30 }, { "shift", -12 }, { "blur", 70 }, { "phase", 2 }, { "low", 200 }, { "high", 3000 }, { "outside", 1 }, { "width", 80 }, { "fft_size", 3 }, { "mix", 60 } });
    F("Runaway", { { "shape", 3 }, { "steps", 12 }, { "time", 250 }, { "feedback", 110 }, { "damp", 60 }, { "shift", 7 }, { "fft_size", 2 }, { "mix", 40 } });
    return v;
    }();
    return v;
}

}} // namespace pump::blur
