// pump VAULT: plugin (DSP side). Declared in a header so the UI can read its feeds and the response's details directly.
// The impulse response file is a state holding a path ("ir"): saved with the session, loaded when set (on the response
// thread, never on the audio thread) and again when the sample rate changes. A path that no longer opens leaves the
// built-in space chosen in LIBRARY in use, with the reason shown in the window.
#pragma once
#include "PumpPlugin.hpp"
#include "VaultParams.hpp"
#include "VaultEngine.hpp"
#include "dsp/Bypass.hpp"

START_NAMESPACE_DISTRHO

using namespace pump::vault;

static constexpr const char* kVaultStateKey = "ir";

class PluginVault : public PumpPlugin {
public:
    PluginVault()
        : PumpPlugin(params().data(), kNumParams, &presets(), 1),
          mgr(engine.conv, [this] { return shape(); })
    {
        sync();
        engine.prepare(getSampleRate());
        bypass.prepare(getSampleRate(), 64, (int)std::max<uint32_t>(getBufferSize(), 8192));
        setLatency(0); bypass.setLatency(0);
        mgr.setFormat(engine.sampleRate(), engine.maxTaps());
        mgr.start();
    }
    ~PluginVault() override { mgr.stop(); }

    Engine engine;   // the UI reads its feeds
    pump::MeterValue outPeak[2];

    // what the window shows about the response (any non-real-time thread)
    IrManager::Info irInfo() const { return mgr.info(); }
    unsigned irSerial() const { return mgr.serial(); }
    std::shared_ptr<const Display> irDisplay() const { return mgr.display(); }
    std::string irPath() const { std::lock_guard<std::mutex> g(pathLock); return path; }

protected:
    const char* getLabel() const override { return "pump_vault"; }
    const char* getDescription() const override { return PUMP_PLUGIN_ABOUT; }

    void initState(uint32_t index, State& state) override
    {
        if (index < kPumpNumStates) { PumpPlugin::initState(index, state); return; }
        state.key = kVaultStateKey;
        state.label = "Impulse Response";
        state.defaultValue = "";
        state.hints = kStateIsFilenamePath;
    }
    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, kVaultStateKey) == 0)
        {
            const std::string v = value ? value : "";
            { std::lock_guard<std::mutex> g(pathLock); path = v; }
            mgr.setFile(v);
            return;
        }
        PumpPlugin::setState(key, value);
    }
    String getState(const char* key) const override
    {
        if (std::strcmp(key, kVaultStateKey) == 0) return String(irPath().c_str());
        return PumpPlugin::getState(key);
    }

    void activate() override
    {
        sync();
        {
            std::lock_guard<std::mutex> g(mgr.engineMutex());
            engine.prepare(getSampleRate());
        }
        bypass.prepare(getSampleRate(), 64, (int)std::max<uint32_t>(getBufferSize(), 8192));
        setLatency(0); bypass.setLatency(0);
        mgr.setFormat(engine.sampleRate(), engine.maxTaps());
        mgr.waitSettled(2500);   // the first response is ready before the first block (also for an offline render)
    }

    Shape shape() const
    {
        Shape s;
        s.source = (int)pv(kSource);
        s.lib = (int)pv(kLibrary);
        s.start = pv(kStart);
        s.length = pv(kLength);
        s.stretch = pv(kStretch);
        s.reverse = pv(kReverse) >= 0.5f;
        s.attack = pv(kAttack);
        s.decay = pv(kDecay);
        s.lowCut = pv(kLowCut);
        s.highCut = pv(kHighCut);
        s.tilt = pv(kTilt);
        return s;
    }

    void sync()
    {
        Settings s;
        s.predelayMs = pv(kPredelay);
        s.sync = pv(kSync) >= 0.5f;
        s.note = (int)pv(kDivision);
        s.width = pv(kWidth);
        s.mod = pv(kMod);
        s.freeze = pv(kFreeze) >= 0.5f;
        s.duck = pv(kDuck);
        s.duckRelease = pv(kDuckRelease);
        s.thresh = pv(kThresh);
        s.gate = pv(kGate);
        s.mix = pv(kMix);
        s.outDb = pv(kOutGain);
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
            for (int i = 0; i < n; ++i) { pl = std::max(pl, std::fabs(l[i])); pr = std::max(pr, std::fabs(r[i])); }
            outPeak[0].setMax(pl); outPeak[1].setMax(pr);
            done = end;
        }
    }

private:
    pump::BypassMixer bypass;
    mutable std::mutex pathLock;
    std::string path;
    IrManager mgr;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginVault)
};

END_NAMESPACE_DISTRHO
