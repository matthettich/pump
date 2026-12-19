// pump SUB: plugin (DSP side). Declared in a header so the UI can read its feeds directly.
#pragma once
#include "PumpPlugin.hpp"
#include "SubParams.hpp"
#include "SubEngine.hpp"
#include "dsp/Bypass.hpp"

START_NAMESPACE_DISTRHO

using namespace pump::sub;

class PluginSub : public PumpPlugin {
public:
    PluginSub() : PumpPlugin(params().data(), kNumParams, &presets())
    {
        sync();
        engine.prepare(getSampleRate(), (int)getBufferSize());
        bypass.prepare(getSampleRate(), 1 << 12, (int)std::max<uint32_t>(getBufferSize(), 8192));
        reportLatency();
    }

    // feeds for the UI: the detector band and the sub live in engine.detRing / subRing; the output peaks
    Engine engine;
    pump::MeterValue outPeak[2];

protected:
    const char* getLabel() const override { return "pump_sub"; }
    const char* getDescription() const override { return PUMP_PLUGIN_ABOUT; }

    void activate() override
    {
        sync();
        engine.prepare(getSampleRate(), (int)getBufferSize());
        bypass.prepare(getSampleRate(), 1 << 12, (int)std::max<uint32_t>(getBufferSize(), 8192));
        reportLatency();
    }
    // hosts (CLAP especially) read the latency right after activation, before the first block
    void reportLatency()
    {
        setLatency((uint32_t)engine.latency());
        bypass.setLatency(engine.latency());
    }

    void sync()
    {
        Settings s;
        s.mode = (int)pv(kMode);
        s.octave = (int)pv(kOctave);
        s.rangeLo = pv(kRangeLo);
        s.rangeHi = pv(kRangeHi);
        s.attackMs = pv(kAttack);
        s.releaseMs = pv(kRelease);
        s.gateDb = pv(kGate);
        s.shape = pv(kShape) * 0.01;
        s.glideMs = pv(kGlide);
        s.note = kFirstNote + (int)pv(kNote);
        s.punch = pv(kPunch) * 0.01;
        s.punchMs = pv(kPunchTime);
        s.decayMs = pv(kDecay);
        s.drive = pv(kDrive) * 0.01;
        s.toneHz = pv(kTone);
        s.subDb = pv(kSubLevel);
        s.dryDb = pv(kDryLevel);
        s.dryLowCut = pv(kDryLowCut);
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
        float* L = outputs[0];
        float* R = outputs[1];
        if (L != inputs[0]) std::memcpy(L, inputs[0], sizeof(float) * frames);
        if (R != inputs[1]) std::memcpy(R, inputs[1], sizeof(float) * frames);

        uint32_t done = 0;
        while (done < frames)
        {
            const int n = (int)std::min<uint32_t>(frames - done, 4096);
            float* l = L + done;
            float* r = R + done;
            bypass.capture(l, r, n);
            // a NaN / Inf from upstream would otherwise stay in the filters and envelopes for good (the bypass path,
            // captured above, stays a plain pass-through)
            pump::sanitizeBlock(l, n);
            pump::sanitizeBlock(r, n);
            engine.process(l, r, n);
            bypass.apply(l, r, n, pv(kBypass) >= 0.5f);
            float pl = 0.0f, pr = 0.0f;
            for (int i = 0; i < n; ++i) { pl = std::max(pl, std::fabs(l[i])); pr = std::max(pr, std::fabs(r[i])); }
            outPeak[0].setMax(pl); outPeak[1].setMax(pr);
            done += (uint32_t)n;
        }
    }

private:
    pump::BypassMixer bypass;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginSub)
};

END_NAMESPACE_DISTRHO
