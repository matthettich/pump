// pump CHIP: the Nuked chips as replaceable shared libraries (plugins/chip/nuked/, interface in pump_nuked.h).
//
// The three libraries (libpump_nuked_opl3 / _opn2 / _opm: .so, .dylib, .dll) are loaded at run time, once per process
// and never unloaded, from the first of:
//   1. the folder named by the environment variable PUMP_CHIP_NUKED_DIR (testing, or a user's own build)
//   2. next to the plugin's own binary (Linux .vst3 / Windows .vst3: Contents/<arch>/, a .clap file: the folder it is in),
//      or, in a macOS bundle (.vst3 / .clap / .component), Contents/Frameworks
//   3. the system's own search path (the bare file name)
// A library that cannot be loaded (missing, wrong interface version) leaves its chip silent and the window says so;
// nothing else in the plugin depends on it, so replacing a library with one built from changed Nuked sources just works.
#pragma once
#include "ChipBackend.hpp"
#include "nuked/pump_nuked.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <string>

#if defined(_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif

namespace pump { namespace chip {

struct NukedLib {
    using FAbi = int (*)(); using FName = const char* (*)(); using FRate = double (*)(); using FCreate = pumpnk_chip* (*)(); using FDestroy = void (*)(pumpnk_chip*);
    using FReset = void (*)(pumpnk_chip*, uint32_t); using FWrite = void (*)(pumpnk_chip*, uint32_t, uint32_t); using FFlush = void (*)(pumpnk_chip*);
    using FDac = void (*)(pumpnk_chip*, uint32_t); using FFrames = void (*)(pumpnk_chip*, float*, uint32_t);
    bool loaded = false;
    std::string path, name, error;
    double rate = 0.0;
    FCreate create = nullptr; FDestroy destroy = nullptr; FReset reset = nullptr; FWrite write = nullptr; FFlush flush = nullptr; FDac dac = nullptr; FFrames frames = nullptr;
};

inline std::string moduleDir()   // the folder of the binary this code is in
{
   #if defined(_WIN32)
    HMODULE m = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&moduleDir, &m)) return "";
    char p[MAX_PATH * 2]; const DWORD n = GetModuleFileNameA(m, p, (DWORD)sizeof p);
    if (n == 0 || n >= sizeof p) return "";
    std::string s(p, n); const size_t k = s.find_last_of("\\/");
    return k == std::string::npos ? "" : s.substr(0, k);
   #else
    Dl_info i;
    if (!dladdr((void*)&moduleDir, &i) || !i.dli_fname) return "";
    std::string s = i.dli_fname; const size_t k = s.find_last_of('/');
    return k == std::string::npos ? "" : s.substr(0, k);
   #endif
}

inline std::string nukedFileName(const char* chip)
{
   #if defined(_WIN32)
    return std::string("pump_nuked_") + chip + ".dll";
   #elif defined(__APPLE__)
    return std::string("libpump_nuked_") + chip + ".dylib";
   #else
    return std::string("libpump_nuked_") + chip + ".so";
   #endif
}

inline void* openLib(const std::string& path)
{
   #if defined(_WIN32)
    return (void*)LoadLibraryA(path.c_str());
   #else
    return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
   #endif
}
inline void* symLib(void* h, const char* n)
{
   #if defined(_WIN32)
    return (void*)GetProcAddress((HMODULE)h, n);
   #else
    return dlsym(h, n);
   #endif
}

// chip: "opl3" | "opn2" | "opm". Loaded on the first call (not real-time: call from the plugin's constructor).
inline NukedLib& nukedLib(const char* chip)
{
    struct Slot { const char* chip; NukedLib lib; bool tried = false; };
    static Slot slots[3] = { { "opl3", {}, false }, { "opn2", {}, false }, { "opm", {}, false } };
    Slot* s = nullptr;
    for (Slot& q : slots) if (std::string(q.chip) == chip) s = &q;
    static NukedLib none;
    if (!s) return none;
    if (s->tried) return s->lib;
    s->tried = true;
    NukedLib& L = s->lib;
    const std::string file = nukedFileName(chip);
    std::vector<std::string> tries;
    if (const char* d = std::getenv("PUMP_CHIP_NUKED_DIR")) tries.push_back(std::string(d) + "/" + file);
    const std::string md = moduleDir();
    if (!md.empty())
    {
        tries.push_back(md + "/" + file);
        tries.push_back(md + "/../Frameworks/" + file);   // macOS bundle: Contents/MacOS/<binary> -> Contents/Frameworks
        tries.push_back(md + "/Frameworks/" + file);
    }
    tries.push_back(file);
    void* h = nullptr;
    for (const std::string& t : tries) if ((h = openLib(t))) { L.path = t; break; }
    if (!h) { L.error = "library " + file + " not found"; return L; }
    auto fn = [&](const char* n) { return symLib(h, n); };
    auto abi = (NukedLib::FAbi)fn("pumpnk_abi");
    auto nm = (NukedLib::FName)fn("pumpnk_name");
    auto rt = (NukedLib::FRate)fn("pumpnk_rate");
    L.create = (NukedLib::FCreate)fn("pumpnk_create"); L.destroy = (NukedLib::FDestroy)fn("pumpnk_destroy"); L.reset = (NukedLib::FReset)fn("pumpnk_reset");
    L.write = (NukedLib::FWrite)fn("pumpnk_write"); L.flush = (NukedLib::FFlush)fn("pumpnk_flush"); L.dac = (NukedLib::FDac)fn("pumpnk_dac");
    L.frames = (NukedLib::FFrames)fn("pumpnk_frames");
    if (!abi || !nm || !rt || !L.create || !L.destroy || !L.reset || !L.write || !L.flush || !L.dac || !L.frames) { L.error = file + " lacks the pumpnk interface"; return L; }
    if (abi() != 1) { L.error = file + " has interface version " + std::to_string(abi()) + " (1 expected)"; return L; }
    L.name = nm(); L.rate = rt(); L.loaded = true;
    return L;
}

// A Nuked chip instance (one per plugin instance, made at construction). Silent when its library is missing.
class NukedBackend : public Backend {
public:
    NukedBackend(const char* chip, uint32_t resetArg) : lib(nukedLib(chip)), arg(resetArg)
    {
        if (lib.loaded) c = lib.create();
        if (c) lib.reset(c, arg);
    }
    ~NukedBackend() override { if (c) lib.destroy(c); }
    NukedBackend(const NukedBackend&) = delete; NukedBackend& operator=(const NukedBackend&) = delete;
    bool ok() const override { return c != nullptr; }
    void reset() override { if (c) { lib.reset(c, arg); lib.dac(c, (uint32_t)mode); } }
    void write(uint32_t reg, uint32_t v) override { if (c) lib.write(c, reg, v); }
    void flush() override { if (c) lib.flush(c); }
    void dac(int m) override { mode = m; if (c) lib.dac(c, (uint32_t)m); }
    void frame(float* l, float* r) override
    {
        if (!c) { *l = *r = 0.0f; return; }
        float o[2]; lib.frames(c, o, 1); *l = o[0]; *r = o[1];
    }
    const NukedLib& library() const { return lib; }
private:
    NukedLib& lib; uint32_t arg; pumpnk_chip* c = nullptr; int mode = 0;
};

}} // namespace pump::chip
