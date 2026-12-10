// pump MIST: plugin (DSP side). Declared in a header so the UI can read its feeds directly.
#pragma once
#include "PumpPlugin.hpp"
#include "MistParams.hpp"
#include "MistEngine.hpp"
#include "dsp/Bypass.hpp"

START_NAMESPACE_DISTRHO

using namespace pump::mist;

class PluginMist : public PumpPlugin {
public:
    PluginMist() : PumpPlugin(params().data(), kNumParams, &presets())
    {
        sync();
        engine.prepare(getSampleRate(), (int)getBufferSize());
        bypass.prepare(getSampleRate(), 64, (int)std::max<uint32_t>(getBufferSize(), 8192));
        setLatency(0); bypass.setLatency(0);
    }

    // feeds for the UI: the output's left and right (the wave line and the stereo scope), and the output peaks
    pump::ScopeRing outL { 1 << 13 }, outR { 1 << 13 };
    pump::MeterValue outPeak[2];
    Engine engine;

protected:
    const char* getLabel() const override { return "pump_mist"; }
    const char* getDescription() const override { return PUMP_PLUGIN_ABOUT; }

    void activate() override
    {
        sync();
        engine.prepare(getSampleRate(), (int)getBufferSize());
        bypass.prepare(getSampleRate(), 64, (int)std::max<uint32_t>(getBufferSize(), 8192));
        setLatency(0); bypass.setLatency(0);
    }

    void sync()
    {
        Settings s;
        s.decay = pv(kDecay);
        s.density = pv(kDensity);
        s.spread = pv(kSpread);
        s.scale = pv(kScale);
        s.motion = pv(kMotion);
        s.sync = pv(kSync) >= 0.5f;
        s.division = (int)pv(kDivision);
        s.disperse = pv(kDisperse);
        s.resonance = pv(kResonance);
        s.tone = pv(kTone);
        s.lowCut = pv(kLowCut);
        s.mix = pv(kMix);
        s.outDb = pv(kOutGain);
        s.freeze = pv(kFreeze) >= 0.5f;
        engine.setSettings(s);
    }

    void run(const float** inputs, float** outputs, uint32_t frames) override
    {
        const pump::DenormalGuard dg;
        if (takeAnyChanged())
        {
            for (uint32_t i = 0; i < (uint32_t)kNumParams; ++i) takeChanged(i);
            sync();
        }
        engine.setTransport(transport());
        float* L = outputs[0];
        float* R = outputs[1];
        if (L != inputs[0]) std::memcpy(L, inputs[0], sizeof(float) * frames);
        if (R != inputs[1]) std::memcpy(R, inputs[1], sizeof(float) * frames);

        const bool byp = pv(kBypass) >= 0.5f;
        uint32_t done = 0;
        while (done < frames)
        {
            const uint32_t end = std::min<uint32_t>(frames, done + 4096);
            const int n = (int)(end - done);
            float* l = L + done;
            float* r = R + done;
            bypass.capture(l, r, n);
            pump::sanitizeBlock(l, n);
            pump::sanitizeBlock(r, n);
            engine.process(l, r, n);
            bypass.apply(l, r, n, byp);
            float pl = 0.0f, pr = 0.0f;
            for (int i = 0; i < n; ++i) { outL.push(l[i]); outR.push(r[i]); pl = std::max(pl, std::fabs(l[i])); pr = std::max(pr, std::fabs(r[i])); }
            outPeak[0].setMax(pl); outPeak[1].setMax(pr);
            done = end;
        }
    }

private:
    pump::BypassMixer bypass;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginMist)
};

END_NAMESPACE_DISTRHO
