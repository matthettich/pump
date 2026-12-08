// The web build's instruments against the plugins: for one instrument (PTYPE, its namespace PNS, its plugin source on
// the include path), plays the same MIDI phrase through the real plugin (DPF's own exporter) and through
// wasm/pump_synth.cpp, with the defaults and every factory preset (and, halfway, the next preset arriving as parameter
// changes), and checks that both give the same output. Built once per instrument (Makefile: build/tests/parity_<name>).
// The instruments with File sources (FREEZE, ZIP, PRISM A and B, BREAK) also play a sound loaded both ways: a WAV file
// through the plugin's state, the same samples through psyn_buf / psyn_file_slot.
#include "DistrhoPluginInternal.hpp"
#include "src/DistrhoPlugin.cpp"
#define DISTRHO_IS_STANDALONE 0
#include "src/DistrhoUtils.cpp"
#include "../wasm/pump_synth.cpp"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <tuple>
#include <vector>

USE_NAMESPACE_DISTRHO

static bool writeMidi(void*, const MidiEvent&) { return true; }
static bool reqParam(void*, uint32_t, float) { return true; }
static bool updState(void*, const char*, const char*) { return true; }

int main()
{
    const double sr = 48000.0;
    const uint32_t bs = 128, total = (uint32_t)(2.5 * sr) / bs * bs;
    // the phrase: (sample, note, velocity; 0 = off)
    std::vector<std::tuple<uint32_t, int, int>> ev;
    auto at = [&](double t, int n, int v) { ev.push_back({ (uint32_t)(t * sr), n, v }); };
    for (int n : { 48, 55, 60, 64 }) { at(0.01, n, 100); at(0.9, n, 0); }
    { const int mel[6] = { 60, 62, 64, 67, 69, 72 }; for (int k = 0; k < 6; ++k) { at(1.0 + k * 0.2, mel[k], 110); at(1.0 + k * 0.2 + 0.15, mel[k], 0); } }
    std::stable_sort(ev.begin(), ev.end(), [](const auto& a, const auto& b) { return std::get<0>(a) < std::get<0>(b); });

    const auto& specs = pump::PNS::params();
    const auto& presets = pump::PNS::presets();
    int fails = 0;
    double worst = 0.0;
    // a file to load (fileKey empty: none), into File source fileSlot of the wasm side
    std::string filePath, fileKey; int fileSlot = 0; std::vector<float> fileData; double fileSr = 48000.0;
    auto runOne = [&](int p, std::vector<float> vals, const char* label)
    {
        d_nextBufferSize = bs; d_nextSampleRate = sr; d_nextCanRequestParameterValueChanges = false;
        PluginExporter ex(nullptr, writeMidi, reqParam, updState);
        ex.setSampleRate(sr); ex.setBufferSize(bs);
        for (size_t i = 0; i < specs.size() && i < ex.getParameterCount(); ++i)
            if (!(specs[i].flags & pump::kPOutput)) ex.setParameterValue((uint32_t)i, vals[i]);
        if (!fileKey.empty()) ex.setState(fileKey.c_str(), filePath.c_str());
        ex.activate();
        for (size_t i = 0; i < specs.size() && i < 512; ++i) psyn_stage()[i] = vals[i];
        const int h = psyn_new(PTYPE, sr);
        if (h < 0) { std::printf("FAIL: psyn_new\n"); ++fails; return; }
        if (!fileKey.empty())
        {
            float* b = psyn_buf((int)fileData.size());
            std::copy(fileData.begin(), fileData.end(), b);
            psyn_file_slot(h, fileSlot, (int)fileData.size(), fileSr);
        }

        std::vector<float> L(bs), R(bs);
        float* outs[2] = { L.data(), R.data() };
        double diff = 0.0, peak = 0.0;
        size_t e = 0;
        for (uint32_t off = 0; off < total; off += bs)
        {
            if (p >= 0 && off == total / 2 / bs * bs && !presets.empty())
            {
                const auto& next = presets[(size_t)((p + 1) % (int)presets.size())];
                for (const auto& v : next.values)
                    for (size_t i = 0; i < specs.size(); ++i)
                        if (std::strcmp(specs[i].symbol, v.symbol) == 0 && !(specs[i].flags & pump::kPOutput))
                        {
                            ex.setParameterValue((uint32_t)i, v.value);
                            psyn_values(h)[i] = v.value;
                        }
                psyn_commit(h);
            }
            std::vector<MidiEvent> me;
            while (e < ev.size() && std::get<0>(ev[e]) < off + bs)
            {
                MidiEvent m {}; m.frame = std::get<0>(ev[e]) - off; m.size = 3;
                const int vel = std::get<2>(ev[e]);
                m.data[0] = vel ? 0x90 : 0x80; m.data[1] = (uint8_t)std::get<1>(ev[e]); m.data[2] = (uint8_t)vel;
                me.push_back(m);
                psyn_midi(h, (int)m.frame, m.data[0], m.data[1], m.data[2]);
                ++e;
            }
            const float* ins[2] = { nullptr, nullptr };
            ex.run(ins, outs, bs, me.data(), (uint32_t)me.size());
            psyn_process(h, (int)bs);
            const float* wl = psyn_out(0); const float* wr = psyn_out(1);
            for (uint32_t i = 0; i < bs; ++i) { diff = std::max(diff, (double)std::max(std::fabs(L[i] - wl[i]), std::fabs(R[i] - wr[i]))); peak = std::max(peak, (double)std::max(std::fabs(wl[i]), std::fabs(wr[i]))); }
        }
        psyn_free(h);
        ex.deactivate();
        worst = std::max(worst, diff);
        if (diff > 1e-6)
        {
            ++fails;
            std::printf("  FAIL: %-28s max difference %.2e\n", label, diff);
        }
        if (!fileKey.empty())
        {
            std::printf("  file %-23s max difference %.2e, peak %.3f\n", label, diff, peak);
            if (!(peak > 1e-3)) { ++fails; std::printf("  FAIL: %s is silent (the file did not load)\n", label); }
        }
    };
    auto defaults = [&] { std::vector<float> vals(specs.size()); for (size_t i = 0; i < specs.size(); ++i) vals[i] = specs[i].def; return vals; };
    for (int p = -1; p < (int)presets.size(); ++p)
    {
        std::vector<float> vals = defaults();
        if (p >= 0)
            for (const auto& v : presets[(size_t)p].values)
                for (size_t i = 0; i < specs.size(); ++i)
                    if (std::strcmp(specs[i].symbol, v.symbol) == 0) vals[i] = v.value;
        runOne(p, vals, p < 0 ? "(defaults)" : presets[(size_t)p].name);
    }
    std::printf("  %zu settings (defaults + factory presets): worst difference %.2e\n", presets.size() + 1, worst);

    // File sources: 3 s of tests/data/mix.f32 (mono) as a 16-bit WAV, at 44.1 kHz (not the host's rate), read back the
    // way the plugin reads it so both sides get the same samples
    struct FileCase { int type; const char* key; int slot; std::vector<std::pair<const char*, float>> set; const char* label; };
    const std::vector<FileCase> cases = {
        { kTFreeze, "file", 0, { { "source", 0 } }, "FREEZE File" },
        { kTZip, "file", 0, { { "source", 0 } }, "ZIP File" },
        { kTZip, "file", 0, { { "source", 0 }, { "root", 48 } }, "ZIP File root 48" },
        { kTPrism, "file_a", 0, { { "source_a", 0 } }, "PRISM File A" },
        { kTPrism, "file_b", 1, { { "source_a", 1 }, { "source_b", 1 }, { "morph", 60 } }, "PRISM File B" },
        { kTBreak, "file", 0, { { "source", (float)pump::brk::kSourceFile }, { "file_bars", 0 } }, "BREAK File 1 bar" },
        { kTBreak, "file", 0, { { "source", (float)pump::brk::kSourceFile }, { "file_bars", 2 } }, "BREAK File 4 bars" },
    };
    int nFile = 0;
    for (const auto& c : cases)
    {
        if (c.type != PTYPE) continue;
        if (fileData.empty())
        {
            std::ifstream in("tests/data/mix.f32", std::ios::binary);
            std::vector<float> st((size_t)(48000 * 3 * 2));
            in.read((char*)st.data(), (std::streamsize)(st.size() * sizeof(float)));
            if (!in) { std::printf("FAIL: tests/data/mix.f32\n"); return 1; }
            const size_t n = (size_t)(44100 * 3);
            std::vector<int16_t> pcm(n);
            for (size_t i = 0; i < n; ++i) { const size_t k = i * 48000 / 44100; const float v = 0.5f * (st[k * 2] + st[k * 2 + 1]); pcm[i] = (int16_t)std::lrint(std::max(-1.0f, std::min(1.0f, v)) * 32767.0f); }
            filePath = "build/tests/parity_file.wav";
            std::ofstream o(filePath, std::ios::binary);
            auto u32 = [&](uint32_t v) { o.write((const char*)&v, 4); }; auto u16 = [&](uint16_t v) { o.write((const char*)&v, 2); };
            o.write("RIFF", 4); u32((uint32_t)(36 + n * 2)); o.write("WAVEfmt ", 8); u32(16); u16(1); u16(1); u32(44100); u32(88200); u16(2); u16(16);
            o.write("data", 4); u32((uint32_t)(n * 2)); o.write((const char*)pcm.data(), (std::streamsize)(n * 2)); o.close();
            const pump::WavData w = pump::readWav(filePath);
            if (!w.ok()) { std::printf("FAIL: reading the test WAV back\n"); return 1; }
            fileData = w.channels[0]; fileSr = w.sampleRate;
        }
        std::vector<float> vals = defaults();
        for (const auto& kv : c.set) for (size_t i = 0; i < specs.size(); ++i) if (std::strcmp(specs[i].symbol, kv.first) == 0) vals[i] = kv.second;
        fileKey = c.key; fileSlot = c.slot;
        runOne(-1, vals, c.label);
        ++nFile;
    }
    fileKey.clear();
    if (nFile) std::printf("  %d File source settings\n", nFile);
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
