// pump CHIP: the DSP side, shared by the plugin (PluginChip.hpp, on PumpPlugin) and the web build (wasm/pump_synth.cpp, on its
// SynthBase): the settings from the parameters, preparing, and rendering a chunk with its MIDI (the engine, then the output
// safety limiter). Base supplies pv(), getSampleRate(), getBufferSize().
#pragma once
#include "ChipEngine.hpp"
#include "dsp/Util.hpp"
#include <utility>

namespace pump { namespace chip {

template <class Base>
class ChipDsp : public Base {
public:
    template <class... A>
    explicit ChipDsp(A&&... a) : Base(std::forward<A>(a)...) {}

    Engine engine;
    pump::SafetyLimiter outLimit;

    // the parameters into the engine's settings
    void settingsFrom(Settings& s) const
    {
        s.chip = (int)this->pv(kChip); s.dac = (int)this->pv(kDac); s.volumeDb = this->pv(kVolume); s.soft = this->pv(kSoft) >= 0.5f; s.bend = this->pv(kBend);
        s.velocity = this->pv(kVelocity) * 0.01f; s.tune = this->pv(kTune); s.octave = (int)this->pv(kOctave); s.voices = (int)this->pv(kVoices);
        s.opllInst = (int)this->pv(kOpllInst);
        s.oplMode = (int)this->pv(kOplMode); s.oplFb = (int)this->pv(kOplFb); s.oplAm = this->pv(kOplAmDepth) >= 0.5f; s.oplVib = this->pv(kOplVibDepth) >= 0.5f;
        for (int k = 0; k < 4; ++k)
        {
            for (int f = 0; f < kOplFields; ++f) s.opl[k][f] = (int)std::lround(this->pv((uint32_t)oplP(k, f)));
            for (int f = 0; f < kOpnFields; ++f) s.opn[k][f] = (int)std::lround(this->pv((uint32_t)opnP(k, f)));
            for (int f = 0; f < kOpmFields; ++f) s.opm[k][f] = (int)std::lround(this->pv((uint32_t)opmP(k, f)));
        }
        s.opnAlg = (int)this->pv(kOpnAlg); s.opnFb = (int)this->pv(kOpnFb); s.opnLfo = (int)this->pv(kOpnLfo); s.opnAms = (int)this->pv(kOpnAms); s.opnFms = (int)this->pv(kOpnFms);
        s.opmAlg = (int)this->pv(kOpmAlg); s.opmFb = (int)this->pv(kOpmFb); s.opmLfr = (int)this->pv(kOpmLfr); s.opmLfw = (int)this->pv(kOpmLfw); s.opmPmd = (int)this->pv(kOpmPmd);
        s.opmAmd = (int)this->pv(kOpmAmd); s.opmPms = (int)this->pv(kOpmPms); s.opmAms = (int)this->pv(kOpmAms); s.opmNoi = this->pv(kOpmNoi) >= 0.5f ? 1 : 0; s.opmNfq = (int)this->pv(kOpmNfq);
    }
    void syncSettings() { Settings s; settingsFrom(s); engine.setSettings(s); }
    // the engine at the current rate, then the settings (the chip starts afresh); the limiter
    void prepareDsp()
    {
        engine.prepare(this->getSampleRate(), std::max<int>((int)this->getBufferSize(), 256));
        syncSettings();
        outLimit.prepare(this->getSampleRate());
    }
    // one chunk (the caller splits blocks and their MIDI into chunks of at most 256 frames)
    void renderChunk(float* l, float* r, int n, const pump::synth::Midi* ev, int nev)
    {
        engine.process(l, r, n, ev, nev);
        outLimit.process(l, r, n);
    }
};

}} // namespace pump::chip
