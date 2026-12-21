// pump VINTAGE: interface. The screen is a short scope of the output drawn as held steps (a few milliseconds, held on a
// rising zero crossing), with the converter's rate and word length. Beside it the model list and the output level.
// Below: DRIVE, FILTER, RATE, NOISE, MIX, OUTPUT.
#include "ui/PumpUI.hpp"
#include "PluginVintage.hpp"

START_NAMESPACE_DISTRHO

using namespace pump::vintage;

class UIVintage : public PumpUI {
public:
    UIVintage() : PumpUI(params().data(), kNumParams, &presets(), pump::accents::vintage(), "VINTAGE", 900, 400, kBypass)
    {
        modelSeg = addSegmented(kModel);
        modelSeg->vertical = true;
        modelSeg->tip = "Model: the sampler's rate, bit depth, input filter, converter and noise   (keys 1-8)";

        driveDial = addDial(kDrive, "DRIVE", Dial::Medium, true);
        driveDial->tip = "Drive: level into the converter, which clips; what is added above 0 dB is taken off again after it";
        filterDial = addDial(kFilter, "FILTER");
        filterDial->tip = "Output filter: RAW = the bare steps and their images; higher is darker (24 dB/oct)";
        rateDial = addDial(kRate, "RATE");
        rateDial->tip = "Rate: runs the sampler below its own sample rate, the pitched-down sound";
        noiseDial = addDial(kNoise, "NOISE");
        noiseDial->tip = "Noise: hiss, and mains hum on the models that have it";
        mixDial = addDial(kMix, "MIX");
        mixDial->tip = "Mix: sampled against clean";
        outDial = addDial(kOutGain, "OUTPUT", Dial::Medium, true);
        outDial->tip = "Output gain";
        for (Dial* d : { driveDial, filterDial, rateDial, noiseDial, mixDial, outDial }) d->tabGroup = 1;

        if (auto* p = static_cast<PluginVintage*>(pluginPtr())) plug = p;
    }

protected:
    std::string formatParam(int i, float v) const override
    {
        char b[32];
        switch (i)
        {
        case kDrive: std::snprintf(b, sizeof b, "%+.1f dB", (coreDrive(v) - 128) * 12.0 / 128.0); return b;
        case kFilter: if (coreFilter(v) == 0) return "RAW"; std::snprintf(b, sizeof b, "%.0f%%", std::max(1.0f, v)); return b;
        default: break;
        }
        return PumpUI::formatParam(i, v);
    }

    int model() const { return pump::clampv((int)std::lround(value(kModel)), 0, kNumModels - 1); }
    double hostRate() const { const double sr = sampleRate(); return sr > 0.0 ? sr : 48000.0; }
    // "26.0 kHz · 12 bit": what the converter runs at now
    std::string converterText() const
    {
        const double r = Core::effectiveRate(model(), coreRate(value(kRate)), hostRate());
        const Model& m = kModels[model()];
        char b[64];
        std::snprintf(b, sizeof b, r >= 10000.0 ? "%.1f kHz · %d bit%s" : "%.2f kHz · %d bit%s", r / 1000.0, m.bits, m.companded ? " companded" : "");
        return b;
    }

    void layout() override
    {
        scopeR = Rect(14, 56, 672, 204);
        modelSeg->r = Rect(704, 56, 154, 204);
        meterL = Rect(870, 56, 8, 192);
        meterR = Rect(880, 56, 8, 192);
        dialP = Rect(14, 272, 872, 96);
        Dial* d[6] = { driveDial, filterDial, rateDial, noiseDial, mixDial, outDial };
        const float cell = dialP.w / 6.0f;
        for (int i = 0; i < 6; ++i) d[i]->r = Rect(dialP.x + cell * (float)i + (cell - 80.0f) * 0.5f, dialP.y + 8, 80, Dial::heightFor(Dial::Medium));
    }

    void tick(float dt) override
    {
        if (!plug) return;
        outMeter.tick(plug->outPeak, dt);
        const uint32_t end = plug->outRing.smoothPosition();
        for (int i = 0; i < kN; ++i) buf[i] = plug->outRing.at(end - (uint32_t)kN + (uint32_t)i);
        // 4 ms across the screen, held on a rising zero crossing
        win = pump::clampv((int)(hostRate() * 0.004), 64, kN / 2);
        start = kN - win;
        for (int i = kN - win - 1; i > kN - 2 * win && i > 0; --i) if (buf[i - 1] < 0.0f && buf[i] >= 0.0f) { start = i; break; }
        float pk = 0.0f;
        for (int i = 0; i < win; ++i) pk = std::max(pk, std::fabs(buf[start + i]));
        // (below -50 dBFS the picture isn't magnified further: the hiss stays a flat line)
        const float want = 1.0f / std::max(pk, 3e-3f);
        scale = want < scale ? want : scale + (want - scale) * std::min(1.0f, dt * 3.0f);
    }

    void drawBody() override
    {
        drawScope();
        drawOutMeter(outMeter, meterL, meterR);
        textAt(meterL.r() + 1, meterL.b() + 8, "OUT", kLabel, 9.0f, theme.ink2, ALIGN_CENTER | ALIGN_MIDDLE, 0.8f);
        strokeRect(dialP, theme.dim, 1.0f);
    }

    void drawScope()
    {
        const Rect& r = scopeR;
        screenBox(r);
        caption(r.x + 10, r.y + 14, "OUTPUT, 4 MS");
        textAt(r.r() - 10, r.y + 16, converterText(), kMono, 16.0f, theme.ink, ALIGN_RIGHT | ALIGN_MIDDLE);
        const Rect p(r.x + 10, r.y + 34, r.w - 20, r.h - 44);
        for (int k = 1; k < 8; ++k) line(p.x + p.w * (float)k / 8.0f, p.y, p.x + p.w * (float)k / 8.0f, p.b(), theme.grid, 1.0f);
        line(p.x, p.cy(), p.r(), p.cy(), withAlpha2(theme.ink, 0.30f), 1.0f);
        save();
        scissor(p.x, p.y - 2, p.w, p.h + 4);
        beginPath();
        for (int i = 0; i < win; ++i)
        {
            const float x0 = p.x + p.w * (float)i / (float)win, x1 = p.x + p.w * (float)(i + 1) / (float)win;
            const float y = p.cy() - pump::clampv(buf[start + i] * scale, -1.1f, 1.1f) * p.h * 0.45f;
            if (i == 0) moveTo(x0, y); else lineTo(x0, y);
            lineTo(x1, y);
        }
        lineJoin(MITER); lineCap(BUTT);
        strokeColor(theme.second); strokeWidth(1.5f); stroke();
        restore();
    }

    void bodyHover(float x, float y) override
    {
        if (scopeR.contains(x, y)) setStatus("The output, a few milliseconds of it drawn as held steps, and the rate and word length the converter runs at");
    }
    bool keyPress(uint key, uint mod) override
    {
        if (cmdKey(mod)) return false;
        if (key >= '1' && key <= '8') { setParamGesture(kModel, (float)(key - '1')); return true; }
        return false;
    }
    std::vector<std::pair<std::string, std::string>> helpLines() override
    {
        return {
            { "1 - 8", "model" },
            { "FILTER at RAW", "the bare converter output, images and all" },
        };
    }
    std::string footerInfo() override
    {
        std::string s = converterText() + "   LATENCY 0 MS";
        for (char& ch : s) ch = (char)std::toupper((unsigned char)ch);
        return s;
    }

private:
    static constexpr int kN = 2048;
    PluginVintage* plug = nullptr;
    Rect scopeR, meterL, meterR, dialP;
    OutMeter outMeter;
    float buf[kN] = {};
    int start = 0, win = 192;
    float scale = 1.0f;

    Segmented* modelSeg;
    Dial *driveDial, *filterDial, *rateDial, *noiseDial, *mixDial, *outDial;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIVintage)
};

UI* createUI() { return new UIVintage(); }

END_NAMESPACE_DISTRHO
