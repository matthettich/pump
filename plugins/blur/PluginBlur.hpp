// pump BLUR: plugin (DSP side). Declared in a header so the UI can read its feeds directly.
#pragma once
#include "PumpPlugin.hpp"
#include "BlurParams.hpp"
#include "BlurEngine.hpp"
#include "dsp/Bypass.hpp"
#include <ctime>

START_NAMESPACE_DISTRHO

using namespace pump::blur;

class PluginBlur : public PumpPlugin {
public:
    PluginBlur() : PumpPlugin(params().data(), kNumParams, &presets(), 1)
    {
        prepareAll();
    }

    Engine engine;   // the UI reads its feeds (the delay curve, the loop gain, the wet spectrum)
    pump::MeterValue outPeak[2];

    // The RESEED key (never a host parameter: the seed is saved as the "seed" state instead)
    void reseed()
    {
        uint32_t s = engine.seed() * 1664525u + 1013904223u;
        s ^= (uint32_t)std::time(nullptr) * 2654435761u;
        engine.setSeed(s ? s : 1u);
    }

protected:
    const char* getLabel() const override { return "pump_blur"; }
    const char* getDescription() const override { return PUMP_PLUGIN_ABOUT; }

    void initState(uint32_t index, State& state) override
    {
        if (index < kPumpNumStates) { PumpPlugin::initState(index, state); return; }
        state.key = "seed";
        state.defaultValue = "";
        state.label = "Scatter seed";
        state.hints = 0;
    }
    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "seed") == 0)
        {
            const unsigned long long v = value ? std::strtoull(value, nullptr, 10) : 0ull;
            if (v > 0ull && v <= 0xFFFFFFFFull) engine.setSeed((uint32_t)v);
            return;
        }
        PumpPlugin::setState(key, value);
    }
    String getState(const char* key) const override
    {
        if (std::strcmp(key, "seed") == 0) return String(std::to_string(engine.seed()).c_str());
        return PumpPlugin::getState(key);
    }

    void activate() override { prepareAll(); }

    void prepareAll()
    {
        const double sr = getSampleRate() > 0 ? getSampleRate() : 48000.0;
        engine.setSettings(settings());
        engine.prepare(sr, (int)getBufferSize());
        bypass.prepare(sr, Engine::latencyFor(sr, kNumSizes - 1) + 8, (int)std::max<uint32_t>(getBufferSize(), 8192));
        lastLatency = engine.latency();
        bypass.setLatency(lastLatency);
        setLatency((uint32_t)lastLatency);   // hosts (CLAP especially) read the latency right after activation
    }

    Settings settings() const
    {
        Settings s;
        s.timeMs = pv(kTime); s.sync = pv(kSync) >= 0.5f; s.note = (int)pv(kDivision);
        s.shape = (int)pv(kShape); s.tilt = pv(kTilt); s.scatter = pv(kScatter); s.steps = (int)pv(kSteps); s.zigzag = (int)pv(kZigzag);
        s.feedback = pv(kFeedback); s.fbTilt = pv(kFbTilt); s.damp = pv(kDamp);
        s.freeze = pv(kFreeze) >= 0.5f; s.shift = pv(kShift); s.blur = pv(kBlur); s.phase = (int)pv(kPhase);
        s.low = pv(kLow); s.high = pv(kHigh); s.outside = (int)pv(kOutside); s.width = pv(kWidth);
        s.fft = (int)pv(kFftSize); s.mix = pv(kMix); s.outDb = pv(kOutGain);
        return s;
    }

    void run(const float** inputs, float** outputs, uint32_t frames) override
    {
        const pump::DenormalGuard dg;
        if (takeAnyChanged())
        {
            for (uint32_t i = 0; i < (uint32_t)kNumParams; ++i) takeChanged(i);
            engine.setSettings(settings());
        }
        engine.setTransport(transport());
        float* L = outputs[0];
        float* R = outputs[1];
        if (L != inputs[0]) std::memcpy(L, inputs[0], sizeof(float) * frames);
        if (R != inputs[1]) std::memcpy(R, inputs[1], sizeof(float) * frames);
        const bool bypassed = pv(kBypass) >= 0.5f;

        uint32_t done = 0;
        while (done < frames)
        {
            const uint32_t end = std::min<uint32_t>(frames, done + 4096);
            const int n = (int)(end - done);
            float* l = L + done;
            float* r = R + done;
            bypass.capture(l, r, n);
            // a NaN / Inf from upstream would otherwise sit in the delay lines for good (the bypass path, captured above,
            // stays a plain pass-through)
            pump::sanitizeBlock(l, n);
            pump::sanitizeBlock(r, n);
            engine.process(l, r, n);
            const int lat = engine.latency();
            if (lat != lastLatency) { lastLatency = lat; bypass.setLatency(lat); setLatency((uint32_t)lat); }
            bypass.apply(l, r, n, bypassed);
            float pl = 0.0f, pr = 0.0f;
            for (int i = 0; i < n; ++i) { pl = std::max(pl, std::fabs(l[i])); pr = std::max(pr, std::fabs(r[i])); }
            outPeak[0].setMax(pl); outPeak[1].setMax(pr);
            done = end;
        }
    }

private:
    pump::BypassMixer bypass;
    int lastLatency = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginBlur)
};

END_NAMESPACE_DISTRHO
