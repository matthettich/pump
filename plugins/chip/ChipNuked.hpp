// pump CHIP: the Nuked chips as replaceable shared libraries (plugins/chip/nuked/, interface in pump_nuked.h).
//
// The three libraries (libpump_nuked_opl3 / _opn2 / _opm: .so, .dylib, .dll) are loaded at run time, once per process
// and never unloaded, by absolute path, from the first of:
//   1. the folder named by the environment variable PUMP_CHIP_NUKED_DIR (testing, or a user's own build), only if it is an absolute path
//   2. the folder holding the plugin's own binary (Linux .vst3 / Windows .vst3: Contents/<arch>/, a .clap file: the folder it is in)
//   3. macOS only: the bundle's Contents/Frameworks (.vst3 / .clap / .component)
// No other folder is tried (no parent folders, no system search path, no bare file name). A library that cannot be loaded (missing, wrong
// interface version) leaves its chip silent and the window says so; nothing else in the plugin depends on it, so replacing a library
// with one built from changed Nuked sources just works.
#pragma once
#include "ChipBackend.hpp"
#include "nuked/pump_nuked.h"
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>
#include <string>

#if defined(_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
 #include <wchar.h>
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

#if defined(_WIN32)
inline std::string wideToUtf8(const wchar_t* w, int n)   // paths are kept as UTF-8 and made wide again to load
{
    if (n <= 0) return "";
    const int u = WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr);
    if (u <= 0) return "";
    std::string s((size_t)u, '\0'); WideCharToMultiByte(CP_UTF8, 0, w, n, &s[0], u, nullptr, nullptr);
    return s;
}
#endif

inline std::string moduleDir()   // the folder of the binary this code is in
{
   #if defined(_WIN32)
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&moduleDir, &m)) return "";
    wchar_t p[MAX_PATH * 4]; const DWORD n = GetModuleFileNameW(m, p, (DWORD)(sizeof p / sizeof p[0]));   // wide: a user name outside the ANSI code page must work
    if (n == 0 || n >= sizeof p / sizeof p[0]) return "";
    std::string s = wideToUtf8(p, (int)n);
    if (s.empty()) return "";
    const size_t k = s.find_last_of("\\/");
    return k == std::string::npos ? "" : s.substr(0, k);
   #else
    Dl_info i;
    if (!dladdr((void*)&moduleDir, &i) || !i.dli_fname) return "";
    // dladdr gives the name the module was loaded by, which can be relative (a host started as ./bin/host): resolve it to the real
    // absolute path, so the adjacent libraries are found by absolute path (relative candidates are never tried)
    char* abs = realpath(i.dli_fname, nullptr);
    if (!abs) return "";
    std::string s = abs; free(abs);
    const size_t k = s.find_last_of('/');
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
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    if (n <= 0) return nullptr;
    std::wstring w((size_t)n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    // dependencies of the library resolve only from its own folder and System32, not from the host's search path
    return (void*)LoadLibraryExW(w.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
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

// The interface version each library must report. OPN2 is 2: its DAC mode is per instance (version 1 kept it process-wide, which two
// plugin instances with different DAC settings would share), so an older replacement is not loaded.
inline int nukedExpectedAbi(const std::string& chip) { return chip == "opn2" ? 2 : 1; }

// An absolute path: "/x" (POSIX), "C:\x" or "C:/x", or "\\server\share" (Windows). A relative or drive-relative ("C:x") one is not.
inline bool isAbsolutePath(const std::string& p)
{
   #if defined(_WIN32)
    if (p.size() >= 3 && ((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) && p[1] == ':' && (p[2] == '\\' || p[2] == '/')) return true;
    return p.size() >= 3 && p[0] == '\\' && p[1] == '\\';
   #else
    return !p.empty() && p[0] == '/';
   #endif
}

// The override folder from the value of PUMP_CHIP_NUKED_DIR (UTF-8; null = not set): "" when not set or not usable. A relative value is
// ignored (skipped = true) because what it names would depend on the host's working folder.
inline std::string nukedOverrideDir(const char* value, bool* skipped = nullptr)
{
    if (skipped) *skipped = false;
    if (!value || !*value) return "";
    const std::string d = value;
    if (!isAbsolutePath(d)) { if (skipped) *skipped = true; return ""; }
    return d;
}

// Every library path the loader may try, in order: the override folder (already checked by nukedOverrideDir), the folder holding the
// plugin's binary and, on macOS, the bundle's Contents/Frameworks. All absolute; never a parent folder of the plugin, never a bare name.
inline std::vector<std::string> nukedCandidates(const std::string& overrideDir, const std::string& moduleFolder, const std::string& file)
{
    std::vector<std::string> t;
    if (!overrideDir.empty() && isAbsolutePath(overrideDir)) t.push_back(overrideDir + "/" + file);
    if (!moduleFolder.empty() && isAbsolutePath(moduleFolder))
    {
        t.push_back(moduleFolder + "/" + file);
       #ifdef __APPLE__
        const std::string mac = "/Contents/MacOS";   // bundle: Contents/MacOS/<binary> -> Contents/Frameworks (this bundle's own folder)
        if (moduleFolder.size() > mac.size() && moduleFolder.compare(moduleFolder.size() - mac.size(), mac.size(), mac) == 0)
            t.push_back(moduleFolder.substr(0, moduleFolder.size() - 5) + "Frameworks/" + file);
       #endif
    }
    return t;
}

namespace detail {
// Opens the first loadable candidate and checks its interface (version = nukedExpectedAbi(chip)); on failure L.loaded stays false.
inline void loadNukedFrom(NukedLib& L, const char* chip, const std::vector<std::string>& tries)
{
    const std::string file = nukedFileName(chip);
    void* h = nullptr;
    for (const std::string& t : tries) if ((h = openLib(t))) { L.path = t; break; }
    if (!h) { L.error = "library " + file + " not found"; return; }
    auto fn = [&](const char* n) { return symLib(h, n); };
    auto abi = (NukedLib::FAbi)fn("pumpnk_abi");
    auto nm = (NukedLib::FName)fn("pumpnk_name");
    auto rt = (NukedLib::FRate)fn("pumpnk_rate");
    NukedLib f;   // filled on the side: a library that is rejected leaves L without half its functions
    f.create = (NukedLib::FCreate)fn("pumpnk_create"); f.destroy = (NukedLib::FDestroy)fn("pumpnk_destroy"); f.reset = (NukedLib::FReset)fn("pumpnk_reset");
    f.write = (NukedLib::FWrite)fn("pumpnk_write"); f.flush = (NukedLib::FFlush)fn("pumpnk_flush"); f.dac = (NukedLib::FDac)fn("pumpnk_dac");
    f.frames = (NukedLib::FFrames)fn("pumpnk_frames");
    if (!abi || !nm || !rt || !f.create || !f.destroy || !f.reset || !f.write || !f.flush || !f.dac || !f.frames) { L.error = file + " lacks the pumpnk interface"; return; }
    const int want = nukedExpectedAbi(chip);
    if (abi() != want) { L.error = file + " has interface version " + std::to_string(abi()) + " (" + std::to_string(want) + " expected)"; return; }
    L.create = f.create; L.destroy = f.destroy; L.reset = f.reset; L.write = f.write; L.flush = f.flush; L.dac = f.dac; L.frames = f.frames;
    L.name = nm(); L.rate = rt(); L.loaded = true;
}

inline std::string envOverride(bool* skipped)   // PUMP_CHIP_NUKED_DIR as UTF-8 (Windows: read wide, so a folder outside the ANSI code page works)
{
    *skipped = false;
   #if defined(_WIN32)
    const wchar_t* w = _wgetenv(L"PUMP_CHIP_NUKED_DIR");
    if (!w || !*w) return "";
    const std::string u = wideToUtf8(w, (int)wcslen(w));
    if (u.empty()) { *skipped = true; return ""; }   // set, but not convertible
    return nukedOverrideDir(u.c_str(), skipped);
   #else
    return nukedOverrideDir(std::getenv("PUMP_CHIP_NUKED_DIR"), skipped);
   #endif
}

inline void loadNuked(NukedLib& L, const char* chip)
{
    bool skipped = false;
    const std::string ov = envOverride(&skipped);
    static std::once_flag logged;
    if (skipped) std::call_once(logged, [] { std::fprintf(stderr, "pump CHIP: PUMP_CHIP_NUKED_DIR skipped (not an absolute path, or not readable); using the plugin's own folder\n"); });
    loadNukedFrom(L, chip, nukedCandidates(ov, moduleDir(), nukedFileName(chip)));
}
} // namespace detail

// chip: "opl3" | "opn2" | "opm". Loaded on the first call (not real-time: call from the plugin's constructor). Thread-safe: each slot is
// loaded once under std::call_once, and every caller (several instances, the UI thread) sees it complete.
inline NukedLib& nukedLib(const char* chip)
{
    struct Slot { const char* chip; NukedLib lib; std::once_flag once; };
    static Slot slots[3] = { { "opl3", {}, {} }, { "opn2", {}, {} }, { "opm", {}, {} } };
    static NukedLib none;
    for (Slot& q : slots)
        if (std::string(q.chip) == chip)
        {
            std::call_once(q.once, [&q, chip] { detail::loadNuked(q.lib, chip); });
            return q.lib;
        }
    return none;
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
