// pump CHIP: parameters and factory presets (shared by the DSP, the UI, the tests and the web build).
//
// ONE chip per instance. The CHIP parameter picks it; each chip family has its own patch (the registers of ONE channel,
// copied to every channel of the chip, so every voice is the same sound), kept apart so switching chips inside a family keeps the patch:
//   OPL   (OPL, OPL2, OPL3, Nuked OPL3)   Connection, Feedback, tremolo / vibrato depth, 2 or 4 operators with waves
//   OPLL  (YM2413)                        Instrument 0..15 (0 = the custom one: operators 1 and 2 of the OPL patch)
//   OPN   (OPN, OPNA, OPNB, OPN2, YM3438, Nuked OPN2)   Algorithm, Feedback, 4 operators with SSG-EG, LFO / AMS / FMS
//   OPM   (OPM, OPZ, Nuked OPM)           Algorithm, Feedback, 4 operators with DT2 (and OPZ's waves), LFO, PMD / AMD, noise
// Parameters are only ever added at the end (VST3 / CLAP ids are the index).
#pragma once

#include "PumpParams.hpp"
#include "ChipBackend.hpp"
#include "dsp/Util.hpp"
#include <deque>
#include <string>
#include <vector>

namespace pump { namespace chip {

enum Family : int { kFamOpl = 0, kFamOpll, kFamOpn, kFamOpm };

struct ChipInfo { const char* name; const char* tag; Family fam; double rate; int channels; const char* note; };
// the chip's frame rate (Hz) is what its own clock gives: master clock / the divider ymfm (or Nuked) reports
inline const ChipInfo& chipInfo(int id)
{
    static const ChipInfo t[kNumChips] = {
        { "Nuked OPL3 (YMF262)", "NUKED OPL3", kFamOpl, 14318180.0 / 288.0, 18, "Nuked OPL3 1.8 (LGPL, separate library). 18 two-operator or 6 four-operator voices." },
        { "Nuked OPN2 (YM2612)", "NUKED OPN2", kFamOpn, 53693175.0 / 7.0 / 144.0, 6, "Nuked OPN2 1.0.9 (LGPL, separate library). 6 voices; DAC: YM2612 ladder, YM3438 or clean." },
        { "Nuked OPM (YM2151)", "NUKED OPM", kFamOpm, 3579545.0 / 64.0, 8, "Nuked OPM 1.0 (LGPL, separate library). 8 voices (heavy on the CPU)." },
        { "ymfm OPL (YM3526)", "OPL", kFamOpl, 3579545.0 / 72.0, 9, "ymfm OPL: sine only, 2-operator, 9 voices." },
        { "ymfm OPL2 (YM3812)", "OPL2", kFamOpl, 3579545.0 / 72.0, 9, "ymfm OPL2: 4 waves, 2-operator, 9 voices." },
        { "ymfm OPL3 (YMF262)", "OPL3", kFamOpl, 14318181.0 / 288.0, 18, "ymfm OPL3: 8 waves, 18 two-operator or 6 four-operator voices." },
        { "ymfm OPLL (YM2413)", "OPLL", kFamOpll, 3579545.0 / 72.0, 9, "ymfm OPLL: 15 built-in instruments and one custom one, 9 voices." },
        { "ymfm OPN (YM2203)", "OPN", kFamOpn, 3579545.0 / 72.0, 3, "ymfm OPN: FM part only, 3 voices, no LFO." },
        { "ymfm OPNA (YM2608)", "OPNA", kFamOpn, 7987200.0 / 144.0, 6, "ymfm OPNA: FM part only, 6 voices." },
        { "ymfm OPNB (YM2610)", "OPNB", kFamOpn, 8000000.0 / 144.0, 4, "ymfm OPNB: FM channels 1, 2, 4, 5 only, 4 voices." },
        { "ymfm OPN2 (YM2612)", "OPN2", kFamOpn, 7670454.0 / 144.0, 6, "ymfm OPN2: 6 voices, with the chip's crossover step." },
        { "ymfm OPN2C (YM3438)", "YM3438", kFamOpn, 7670454.0 / 144.0, 6, "ymfm YM3438: 6 voices, the CMOS chip without the step." },
        { "ymfm OPM (YM2151)", "OPM", kFamOpm, 3579545.0 / 64.0, 8, "ymfm OPM: 8 voices." },
        { "ymfm OPZ (YM2414)", "OPZ", kFamOpm, 3579545.0 / 64.0, 8, "ymfm OPZ: the OPM plus eight waves per operator (partly guessed by ymfm), 8 voices." },
    };
    return t[id < 0 ? 0 : (id >= kNumChips ? kNumChips - 1 : id)];
}
inline bool isNuked(int id) { return id >= kNkOpl3 && id <= kNkOpm; }

static const char* const kChipNames[] = { "Nuked OPL3", "Nuked OPN2", "Nuked OPM", "ymfm OPL", "ymfm OPL2", "ymfm OPL3", "ymfm OPLL", "ymfm OPN", "ymfm OPNA", "ymfm OPNB",
                                          "ymfm OPN2", "ymfm YM3438", "ymfm OPM", "ymfm OPZ" };
static const char* const kDacNames[] = { "Chip", "Clean", "Alt" };
static const char* const kOplModes[] = { "2-op FM", "2-op AM", "4-op 1>2>3>4", "4-op 1+(2>3>4)", "4-op (1>2)+(3>4)", "4-op 1+(2>3)+4" };
static const char* const kOplWaves[] = { "Sine", "Half sine", "Abs sine", "Pulse sine", "Alt sine", "Camel sine", "Square", "Log saw" };
static const char* const kLfoNames[] = { "Off", "3.8 Hz", "5.3 Hz", "5.8 Hz", "6.1 Hz", "6.6 Hz", "9.2 Hz", "46 Hz", "69 Hz" };
static const char* const kSsgNames[] = { "Off", "Mode 0", "Mode 1", "Mode 2", "Mode 3", "Mode 4", "Mode 5", "Mode 6", "Mode 7" };
static const char* const kLfwNames[] = { "Saw", "Square", "Triangle", "Noise" };
static const char* const kDt2Names[] = { "0", "+600c", "+781c", "+950c" };
static const char* const kOpllNames[] = { "Custom", "Violin", "Guitar", "Piano", "Flute", "Clarinet", "Oboe", "Trumpet", "Organ", "Horn", "Synthesizer", "Harpsichord",
                                          "Vibraphone", "Synth bass", "Acoustic bass", "Electric guitar" };
static const char* const kNoYes[] = { "Off", "On" };

// ---- parameter indices (append only) -------------------------------------------------------------------------------
constexpr int kOplFields = 12, kOpnFields = 11, kOpmFields = 12;
enum OplField : int { kOMul = 0, kOWave, kOTl, kOKsl, kOAr, kODr, kOSl, kORr, kOSus, kOKsr, kOAm, kOVib };
enum OpnField : int { kNMul = 0, kNDt, kNTl, kNKs, kNAr, kND1r, kND2r, kND1l, kNRr, kNAm, kNSsg };
enum OpmField : int { kMMul = 0, kMDt1, kMDt2, kMTl, kMKs, kMAr, kMD1r, kMD2r, kMD1l, kMRr, kMAm, kMWave };
enum Param : int {
    kChip = 0, kDac, kVolume, kSoft, kBend, kVelocity, kTune, kOctave, kVoices,
    kOpllInst,
    kOplMode, kOplFb, kOplAmDepth, kOplVibDepth,
    kOplOp,                                   // 4 x 12
    kOpnAlg = kOplOp + 4 * kOplFields, kOpnFb, kOpnLfo, kOpnAms, kOpnFms,
    kOpnOp,                                   // 4 x 11
    kOpmAlg = kOpnOp + 4 * kOpnFields, kOpmFb, kOpmLfr, kOpmLfw, kOpmPmd, kOpmAmd, kOpmPms, kOpmAms, kOpmNoi, kOpmNfq,
    kOpmOp,                                   // 4 x 12
    kNumParams = kOpmOp + 4 * kOpmFields
};
inline int oplP(int op, int f) { return kOplOp + op * kOplFields + f; }
inline int opnP(int op, int f) { return kOpnOp + op * kOpnFields + f; }
inline int opmP(int op, int f) { return kOpmOp + op * kOpmFields + f; }

// defaults per operator (chain 1>2>3>4): a soft electric piano
static const int kOplDef[4][kOplFields] = { { 2, 0, 22, 0, 15, 5, 4, 6, 0, 0, 0, 0 }, { 1, 0, 0, 0, 15, 4, 3, 6, 0, 0, 0, 0 }, { 1, 0, 20, 0, 15, 5, 4, 6, 0, 0, 0, 0 }, { 1, 0, 0, 0, 15, 4, 3, 6, 0, 0, 0, 0 } };
static const int kOpnDef[4][kOpnFields] = { { 1, 0, 42, 0, 31, 10, 0, 4, 6, 0, 0 }, { 1, 0, 38, 0, 31, 9, 0, 4, 6, 0, 0 }, { 1, 0, 30, 0, 31, 8, 0, 4, 6, 0, 0 }, { 1, 0, 0, 0, 31, 6, 0, 4, 6, 0, 0 } };
static const int kOpmDef[4][kOpmFields] = { { 1, 0, 0, 42, 0, 31, 10, 0, 4, 6, 0, 0 }, { 1, 0, 0, 38, 0, 31, 9, 0, 4, 6, 0, 0 }, { 1, 0, 0, 30, 0, 31, 8, 0, 4, 6, 0, 0 }, { 1, 0, 0, 0, 0, 31, 6, 0, 4, 6, 0, 0 } };

inline const std::vector<ParamSpec>& params()
{
    static std::deque<std::string> text;
    static const std::vector<ParamSpec> v = []() {
        std::vector<ParamSpec> v;
        const unsigned A = kPAutomatable, I = kPAutomatable | kPInteger, B = kPAutomatable | kPBoolean, S = kPInteger;
        auto s = [&](const std::string& x) { text.push_back(x); return text.back().c_str(); };
        auto P = [&](const char* sym, const char* name, const char* sh, float lo, float hi, float def, PUnit u, unsigned fl, const char* const* ch = nullptr) {
            v.push_back({ sym, name, sh, lo, hi, def, u, PScale::Linear, fl, ch, 1 }); };
        P("chip", "Chip", "Chip", 0, kNumChips - 1, (float)kYmOpl3, PUnit::None, S, kChipNames);
        P("dac", "DAC", "DAC", 0, 2, 0, PUnit::None, I, kDacNames);
        P("volume", "Volume", "Volume", -36, 12, 0, PUnit::dB, A);
        P("soft", "Soft Limit", "Soft", 0, 1, 1, PUnit::None, B);
        P("bend", "Bend Range", "Bend", 0, 24, 2, PUnit::None, I);
        P("velocity", "Velocity Sensitivity", "Velocity", 0, 100, 50, PUnit::Percent, A);
        P("tune", "Fine Tune", "Tune", -100, 100, 0, PUnit::None, A);
        P("octave", "Octave", "Octave", -3, 3, 0, PUnit::None, I);
        P("voices", "Voices", "Voices", 1, 18, 18, PUnit::None, I);
        P("opll_inst", "OPLL Instrument", "Inst", 0, 15, 0, PUnit::None, I, kOpllNames);
        P("opl_mode", "OPL Connection", "Conn", 0, 5, 0, PUnit::None, I, kOplModes);
        P("opl_fb", "OPL Feedback", "FB", 0, 7, 0, PUnit::None, I);
        P("opl_am", "OPL Deep Tremolo", "AM Depth", 0, 1, 0, PUnit::None, B);
        P("opl_vib", "OPL Deep Vibrato", "Vib Depth", 0, 1, 0, PUnit::None, B);
        static const char* const oplSym[kOplFields] = { "mul", "wave", "tl", "ksl", "ar", "dr", "sl", "rr", "sus", "ksr", "am", "vib" };
        static const char* const oplName[kOplFields] = { "Multiple", "Wave", "Level", "Key Scale Level", "Attack", "Decay", "Sustain Level", "Release", "Sustained", "Key Scale Rate", "Tremolo", "Vibrato" };
        static const int oplHi[kOplFields] = { 15, 7, 63, 3, 15, 15, 15, 15, 1, 1, 1, 1 };
        for (int k = 0; k < 4; ++k)
            for (int f = 0; f < kOplFields; ++f)
            {
                const std::string sy = "l" + std::to_string(k + 1) + "_" + oplSym[f], nm = "OPL Op" + std::to_string(k + 1) + " " + oplName[f];
                P(s(sy), s(nm), oplName[f], 0, (float)oplHi[f], (float)kOplDef[k][f], PUnit::None, oplHi[f] == 1 ? B : I, f == kOWave ? kOplWaves : nullptr);
            }
        P("opn_alg", "OPN Algorithm", "ALG", 0, 7, 4, PUnit::None, I);
        P("opn_fb", "OPN Feedback", "FB", 0, 7, 0, PUnit::None, I);
        P("opn_lfo", "OPN LFO", "LFO", 0, 8, 0, PUnit::None, I, kLfoNames);
        P("opn_ams", "OPN AMS", "AMS", 0, 3, 0, PUnit::None, I);
        P("opn_fms", "OPN FMS", "FMS", 0, 7, 0, PUnit::None, I);
        static const char* const opnSym[kOpnFields] = { "mul", "dt", "tl", "ks", "ar", "d1r", "d2r", "d1l", "rr", "am", "ssg" };
        static const char* const opnName[kOpnFields] = { "Multiple", "Detune", "Level", "Rate Scaling", "Attack", "Decay 1", "Decay 2", "Sustain Level", "Release", "Tremolo", "SSG-EG" };
        static const int opnLo[kOpnFields] = { 0, -3, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, opnHi[kOpnFields] = { 15, 3, 127, 3, 31, 31, 31, 15, 15, 1, 8 };
        for (int k = 0; k < 4; ++k)
            for (int f = 0; f < kOpnFields; ++f)
            {
                const std::string sy = "n" + std::to_string(k + 1) + "_" + opnSym[f], nm = "OPN Op" + std::to_string(k + 1) + " " + opnName[f];
                P(s(sy), s(nm), opnName[f], (float)opnLo[f], (float)opnHi[f], (float)kOpnDef[k][f], PUnit::None, opnHi[f] == 1 ? B : I, f == kNSsg ? kSsgNames : nullptr);
            }
        P("opm_alg", "OPM Algorithm", "ALG", 0, 7, 4, PUnit::None, I);
        P("opm_fb", "OPM Feedback", "FB", 0, 7, 0, PUnit::None, I);
        P("opm_lfr", "OPM LFO Rate", "LFO Rate", 0, 255, 200, PUnit::None, I);
        P("opm_lfw", "OPM LFO Wave", "LFO Wave", 0, 3, 2, PUnit::None, I, kLfwNames);
        P("opm_pmd", "OPM Vibrato Depth", "PMD", 0, 127, 0, PUnit::None, I);
        P("opm_amd", "OPM Tremolo Depth", "AMD", 0, 127, 0, PUnit::None, I);
        P("opm_pms", "OPM PMS", "PMS", 0, 7, 0, PUnit::None, I);
        P("opm_ams", "OPM AMS", "AMS", 0, 3, 0, PUnit::None, I);
        P("opm_noi", "OPM Noise", "Noise", 0, 1, 0, PUnit::None, B);
        P("opm_nfq", "OPM Noise Frequency", "Noise Freq", 0, 31, 16, PUnit::None, I);
        static const char* const opmSym[kOpmFields] = { "mul", "dt1", "dt2", "tl", "ks", "ar", "d1r", "d2r", "d1l", "rr", "am", "wave" };
        static const char* const opmName[kOpmFields] = { "Multiple", "Detune 1", "Detune 2", "Level", "Rate Scaling", "Attack", "Decay 1", "Decay 2", "Sustain Level", "Release", "Tremolo", "Wave (OPZ)" };
        static const int opmLo[kOpmFields] = { 0, -3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, opmHi[kOpmFields] = { 15, 3, 3, 127, 3, 31, 31, 31, 15, 15, 1, 7 };
        for (int k = 0; k < 4; ++k)
            for (int f = 0; f < kOpmFields; ++f)
            {
                const std::string sy = "m" + std::to_string(k + 1) + "_" + opmSym[f], nm = "OPM Op" + std::to_string(k + 1) + " " + opmName[f];
                P(s(sy), s(nm), opmName[f], (float)opmLo[f], (float)opmHi[f], (float)kOpmDef[k][f], PUnit::None, opmHi[f] == 1 ? B : I, f == kMDt2 ? kDt2Names : (f == kMWave ? kOplWaves : nullptr));
            }
        return v;
    }();
    return v;
}

// ---- factory presets (our own patches; register values as the datasheets list them) ----------------------------------
struct PB {   // a preset's values, by parameter index
    std::vector<PresetValue> v;
    PB& set(int p, float x) { v.push_back({ params()[(size_t)p].symbol, x }); return *this; }
};
// [mult, wave, tl, ksl, ar, dr, sl, rr, sustain, ksr, am, vib]
inline PB oplPatch(int chip, int mode, int fb, const int (&ops)[4][12], int nops, int am = 0, int vib = 0)
{
    PB b; b.set(kChip, (float)chip).set(kOplMode, (float)mode).set(kOplFb, (float)fb).set(kOplAmDepth, (float)am).set(kOplVibDepth, (float)vib);
    for (int k = 0; k < nops; ++k) for (int f = 0; f < kOplFields; ++f) b.set(oplP(k, f), (float)ops[k][f]);
    return b;
}
// [mul, dt, tl, ks, ar, d1r, d2r, d1l, rr, am, ssg]
inline PB opnPatch(int chip, int alg, int fb, const int (&ops)[4][11], int lfo = 0, int ams = 0, int fms = 0)
{
    PB b; b.set(kChip, (float)chip).set(kOpnAlg, (float)alg).set(kOpnFb, (float)fb).set(kOpnLfo, (float)lfo).set(kOpnAms, (float)ams).set(kOpnFms, (float)fms);
    for (int k = 0; k < 4; ++k) for (int f = 0; f < kOpnFields; ++f) b.set(opnP(k, f), (float)ops[k][f]);
    return b;
}
// [mul, dt1, dt2, tl, ks, ar, d1r, d2r, d1l, rr, am]; waves are the OPZ's
inline PB opmPatch(int chip, int alg, int fb, const int (&ops)[4][11], int lfr = 200, int lfw = 2, int pmd = 0, int pms = 0, int amd = 0, int ams = 0, int noi = 0, int nfq = 16,
                   const int* waves = nullptr)
{
    PB b; b.set(kChip, (float)chip).set(kOpmAlg, (float)alg).set(kOpmFb, (float)fb).set(kOpmLfr, (float)lfr).set(kOpmLfw, (float)lfw).set(kOpmPmd, (float)pmd).set(kOpmPms, (float)pms)
        .set(kOpmAmd, (float)amd).set(kOpmAms, (float)ams).set(kOpmNoi, (float)noi).set(kOpmNfq, (float)nfq);
    for (int k = 0; k < 4; ++k) { for (int f = 0; f < kOpmFields - 1; ++f) b.set(opmP(k, f), (float)ops[k][f]); if (waves) b.set(opmP(k, kMWave), (float)waves[k]); }
    return b;
}

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> v = []() {
        std::vector<Preset> v;
        auto F = [&](const char* sec, const char* n, PB b, int octave = 0, float tune = 0.0f, float volume = 0.0f) {
            if (octave) b.set(kOctave, (float)octave);
            if (tune != 0.0f) b.set(kTune, tune);
            if (volume != 0.0f) b.set(kVolume, volume);
            v.push_back({ n, std::move(b.v), sec }); };
        v.push_back({ "Default", {} });
        // ---- OPL family: OPL2 (2-op) and OPL3 (4-op) ------------------------------------------------------------------
        {
            const int bass[4][12] = { { 1, 0, 18, 0, 15, 7, 4, 5, 0, 0, 0, 0 }, { 1, 0, 0, 0, 15, 6, 3, 6, 0, 0, 0, 0 } };
            const int organ[4][12] = { { 2, 0, 8, 0, 15, 0, 0, 9, 1, 0, 0, 0 }, { 1, 0, 0, 0, 15, 0, 0, 9, 1, 0, 0, 0 } };
            const int epiano[4][12] = { { 4, 0, 26, 1, 15, 8, 7, 6, 0, 0, 0, 0 }, { 1, 0, 0, 0, 15, 5, 5, 6, 0, 0, 0, 0 } };
            const int brass[4][12] = { { 1, 0, 16, 0, 7, 3, 2, 7, 1, 0, 0, 0 }, { 1, 0, 0, 0, 8, 3, 2, 7, 1, 0, 0, 1 } };
            const int bell[4][12] = { { 7, 0, 20, 0, 15, 4, 6, 5, 0, 0, 0, 0 }, { 1, 0, 0, 0, 15, 3, 5, 5, 0, 0, 0, 0 } };
            const int lead[4][12] = { { 1, 0, 24, 0, 12, 4, 3, 6, 1, 0, 0, 0 }, { 2, 0, 18, 0, 12, 4, 3, 6, 1, 0, 0, 0 }, { 1, 1, 16, 0, 11, 4, 3, 6, 1, 0, 0, 0 }, { 1, 0, 0, 0, 11, 3, 2, 6, 1, 0, 0, 1 } };
            const int kick[4][12] = { { 1, 0, 10, 0, 15, 9, 15, 8, 0, 0, 0, 0 }, { 1, 0, 0, 0, 15, 7, 15, 8, 0, 0, 0, 0 } };
            const int snare[4][12] = { { 12, 2, 4, 0, 15, 9, 15, 9, 0, 0, 0, 0 }, { 1, 2, 0, 0, 15, 8, 15, 9, 0, 0, 0, 0 } };
            F("OPL", "OPL2 bass", oplPatch(kYmOpl2, 0, 5, bass, 2), -1);
            F("OPL", "OPL2 organ", oplPatch(kYmOpl2, 1, 3, organ, 2));
            F("OPL", "OPL2 e-piano", oplPatch(kYmOpl2, 0, 2, epiano, 2));
            F("OPL", "OPL2 brass", oplPatch(kYmOpl2, 0, 6, brass, 2, 0, 1));
            F("OPL", "OPL2 bell", oplPatch(kYmOpl2, 0, 0, bell, 2), 1);
            F("OPL", "OPL3 4-op lead", oplPatch(kYmOpl3, 2, 5, lead, 4, 0, 1));
            F("OPL", "OPL2 kick", oplPatch(kYmOpl2, 0, 6, kick, 2), -2);
            F("OPL", "OPL2 snare", oplPatch(kYmOpl2, 0, 7, snare, 2));
        }
        // ---- OPLL: the custom instrument and the ROM voices ---------------------------------------------------------------
        {
            const int bellL[4][12] = { { 7, 0, 22, 0, 15, 4, 6, 5, 0, 0, 0, 0 }, { 1, 0, 0, 0, 15, 3, 5, 5, 0, 0, 0, 0 } };
            F("OPLL", "OPLL piano", PB().set(kChip, kYmOpll).set(kOpllInst, 3));
            F("OPLL", "OPLL violin", PB().set(kChip, kYmOpll).set(kOpllInst, 1));
            F("OPLL", "OPLL trumpet", PB().set(kChip, kYmOpll).set(kOpllInst, 7));
            F("OPLL", "OPLL organ", PB().set(kChip, kYmOpll).set(kOpllInst, 8));
            F("OPLL", "OPLL vibraphone", PB().set(kChip, kYmOpll).set(kOpllInst, 12));
            F("OPLL", "OPLL synth bass", PB().set(kChip, kYmOpll).set(kOpllInst, 13), -1);
            F("OPLL", "OPLL electric guitar", PB().set(kChip, kYmOpll).set(kOpllInst, 15));
            F("OPLL", "OPLL custom bell", oplPatch(kYmOpll, 0, 0, bellL, 2).set(kOpllInst, 0), 1);
        }
        // ---- OPN family (OPNA; the YM2612 / OPN2 voices are one chip switch away) ----------------------------------------------
        {
            const int bass[4][11] = { { 1, 0, 24, 0, 31, 12, 4, 4, 6, 0, 0 }, { 1, 0, 0, 0, 31, 8, 2, 3, 7, 0, 0 }, { 1, 0, 36, 0, 31, 14, 6, 8, 6, 0, 0 }, { 1, 0, 2, 0, 31, 9, 3, 3, 7, 0, 0 } };
            const int brass[4][11] = { { 1, 0, 22, 0, 22, 6, 0, 2, 7, 0, 0 }, { 1, 0, 0, 0, 24, 4, 0, 1, 7, 0, 0 }, { 1, 1, 24, 0, 20, 6, 0, 2, 7, 0, 0 }, { 1, -1, 2, 0, 24, 4, 0, 1, 7, 0, 0 } };
            const int epiano[4][11] = { { 12, 0, 38, 1, 31, 18, 8, 8, 8, 0, 0 }, { 1, 0, 10, 0, 31, 10, 4, 5, 7, 0, 0 }, { 1, 0, 28, 0, 31, 10, 4, 6, 7, 0, 0 }, { 1, 0, 0, 0, 31, 8, 3, 5, 6, 0, 0 } };
            const int bell[4][11] = { { 7, 0, 30, 0, 31, 8, 3, 10, 5, 0, 0 }, { 2, 0, 0, 0, 31, 6, 3, 10, 5, 0, 0 }, { 3, 0, 34, 0, 31, 8, 3, 8, 4, 0, 0 }, { 1, 0, 6, 0, 31, 5, 2, 8, 4, 0, 0 } };
            const int lead[4][11] = { { 1, 0, 24, 0, 31, 0, 0, 0, 7, 0, 0 }, { 1, 0, 0, 0, 28, 3, 0, 1, 7, 0, 0 }, { 2, 0, 30, 0, 31, 0, 0, 0, 7, 0, 0 }, { 1, 1, 2, 0, 28, 3, 0, 1, 7, 0, 0 } };
            const int organ[4][11] = { { 1, 0, 0, 0, 31, 0, 0, 0, 8, 0, 0 }, { 2, 0, 8, 0, 31, 0, 0, 0, 8, 0, 0 }, { 4, 0, 14, 0, 31, 0, 0, 0, 8, 0, 0 }, { 8, 0, 22, 0, 31, 0, 0, 0, 8, 0, 0 } };
            const int kick[4][11] = { { 1, 0, 20, 0, 31, 20, 14, 15, 8, 0, 0 }, { 1, 0, 0, 0, 31, 16, 10, 15, 8, 0, 0 }, { 8, 0, 40, 0, 31, 31, 31, 15, 15, 0, 0 }, { 1, 0, 20, 0, 31, 31, 31, 15, 15, 0, 0 } };
            const int snare[4][11] = { { 15, 0, 6, 0, 31, 24, 18, 15, 9, 0, 0 }, { 1, 0, 0, 0, 31, 22, 16, 15, 9, 0, 0 }, { 13, 0, 8, 0, 31, 26, 20, 15, 9, 0, 0 }, { 3, 0, 0, 0, 31, 22, 16, 15, 9, 0, 0 } };
            F("OPN", "OPNA bass", opnPatch(kYmOpna, 4, 6, bass), -1);
            F("OPN", "OPNA brass", opnPatch(kYmOpna, 4, 5, brass));
            F("OPN", "OPNA e-piano", opnPatch(kYmOpna, 4, 3, epiano));
            F("OPN", "OPNA bell", opnPatch(kYmOpna, 4, 1, bell), 1);
            F("OPN", "OPNA lead", opnPatch(kYmOpna, 4, 6, lead, 5, 0, 3));
            F("OPN", "OPNA organ", opnPatch(kYmOpna, 7, 2, organ));
            F("OPN", "OPNA kick", opnPatch(kYmOpna, 4, 7, kick), -2);
            F("OPN", "OPNA snare", opnPatch(kYmOpna, 4, 7, snare));
        }
        // ---- OPM family (OPM / OPZ) ------------------------------------------------------------------------------------------
        {
            const int bass[4][11] = { { 1, 0, 0, 26, 0, 31, 12, 4, 4, 6, 0 }, { 1, 0, 0, 0, 0, 31, 8, 2, 3, 7, 0 }, { 2, 0, 0, 38, 0, 31, 14, 6, 8, 6, 0 }, { 1, 0, 0, 4, 0, 31, 9, 3, 3, 7, 0 } };
            const int brass[4][11] = { { 1, 0, 0, 22, 0, 22, 6, 0, 2, 7, 0 }, { 1, 0, 0, 0, 0, 24, 4, 0, 1, 7, 0 }, { 1, 1, 0, 24, 0, 20, 6, 0, 2, 7, 0 }, { 1, -1, 0, 2, 0, 24, 4, 0, 1, 7, 0 } };
            const int lead[4][11] = { { 1, 0, 0, 24, 0, 31, 0, 0, 0, 7, 0 }, { 1, 0, 0, 0, 0, 28, 3, 0, 1, 7, 0 }, { 2, 0, 0, 30, 0, 31, 0, 0, 0, 7, 0 }, { 1, 1, 0, 2, 0, 28, 3, 0, 1, 7, 0 } };
            const int bell[4][11] = { { 7, 0, 0, 30, 0, 31, 8, 3, 10, 5, 0 }, { 2, 0, 0, 0, 0, 31, 6, 3, 10, 5, 0 }, { 3, 0, 0, 34, 0, 31, 8, 3, 8, 4, 0 }, { 1, 0, 1, 6, 0, 31, 5, 2, 8, 4, 0 } };
            const int organ[4][11] = { { 1, 0, 0, 0, 0, 31, 0, 0, 0, 8, 0 }, { 2, 0, 0, 8, 0, 31, 0, 0, 0, 8, 0 }, { 4, 0, 0, 14, 0, 31, 0, 0, 0, 8, 0 }, { 8, 0, 0, 22, 0, 31, 0, 0, 0, 8, 0 } };
            const int kick[4][11] = { { 1, 0, 0, 20, 0, 31, 20, 14, 15, 8, 0 }, { 1, 0, 0, 0, 0, 31, 16, 10, 15, 8, 0 }, { 8, 0, 0, 40, 0, 31, 31, 31, 15, 15, 0 }, { 1, 0, 0, 20, 0, 31, 31, 31, 15, 15, 0 } };
            const int snare[4][11] = { { 3, 0, 0, 8, 0, 31, 24, 18, 15, 9, 0 }, { 1, 0, 0, 127, 0, 31, 0, 0, 0, 15, 0 }, { 1, 0, 0, 127, 0, 31, 0, 0, 0, 15, 0 }, { 1, 0, 0, 0, 0, 31, 22, 14, 15, 9, 0 } };
            const int hat[4][11] = { { 1, 0, 0, 127, 0, 31, 0, 0, 0, 15, 0 }, { 1, 0, 0, 127, 0, 31, 0, 0, 0, 15, 0 }, { 1, 0, 0, 127, 0, 31, 0, 0, 0, 15, 0 }, { 1, 0, 0, 0, 0, 31, 26, 22, 15, 12, 0 } };
            const int wz[4] = { 1, 0, 3, 0 };
            F("OPM", "OPM bass", opmPatch(kYmOpm, 4, 6, bass), -1);
            F("OPM", "OPM brass", opmPatch(kYmOpm, 4, 5, brass));
            F("OPM", "OPM lead", opmPatch(kYmOpm, 4, 6, lead, 200, 2, 18, 3));
            F("OPM", "OPM bell", opmPatch(kYmOpm, 4, 1, bell), 1);
            F("OPM", "OPM organ", opmPatch(kYmOpm, 7, 2, organ));
            F("OPM", "OPM kick", opmPatch(kYmOpm, 4, 7, kick), -2);
            F("OPM", "OPM snare", opmPatch(kYmOpm, 7, 7, snare, 200, 2, 0, 0, 0, 0, 1, 20));
            F("OPM", "OPM hat", opmPatch(kYmOpm, 7, 0, hat, 200, 2, 0, 0, 0, 0, 1, 6));
            F("OPM", "OPZ saw-ish lead", opmPatch(kYmOpz, 4, 6, lead, 200, 2, 18, 3, 0, 0, 0, 16, wz));
        }
        // ---- the Nuked chips (separate libraries): the same patch language, a chip each -----------------------------------------
        {
            const int epiano[4][12] = { { 4, 0, 26, 1, 15, 8, 7, 6, 0, 0, 0, 0 }, { 1, 0, 0, 0, 15, 5, 5, 6, 0, 0, 0, 0 } };
            const int bass[4][11] = { { 1, 0, 26, 0, 31, 12, 4, 4, 6, 0, 0 }, { 1, 0, 0, 0, 31, 8, 2, 3, 7, 0, 0 }, { 1, 0, 38, 0, 31, 14, 6, 8, 6, 0, 0 }, { 1, 0, 4, 0, 31, 9, 3, 3, 7, 0, 0 } };
            const int lead[4][11] = { { 1, 0, 0, 24, 0, 31, 0, 0, 0, 7, 0 }, { 1, 0, 0, 0, 0, 28, 3, 0, 1, 7, 0 }, { 2, 0, 0, 30, 0, 31, 0, 0, 0, 7, 0 }, { 1, 1, 0, 2, 0, 28, 3, 0, 1, 7, 0 } };
            F("NUKED", "Nuked OPL3 e-piano", oplPatch(kNkOpl3, 0, 2, epiano, 2));
            F("NUKED", "Nuked OPN2 bass", opnPatch(kNkOpn2, 4, 6, bass), -1);
            F("NUKED", "Nuked OPM lead", opmPatch(kNkOpm, 4, 6, lead, 200, 2, 18, 3));
        }
        return v;
    }();
    return v;
}

}} // namespace pump::chip
