#!/usr/bin/env python3
"""slot_test.py OLD.fwsc NEW.fwsc: an update to a bigger app slot and back, with nothing saved lost. (fm1.toml, app_end; NOTES.md)

OLD runs in fm1-emu: presets of one's own, a pattern with locks, drums, a bass and a song are made and saved. NEW is then
installed on that flash by the real update loader (fm1-base's bsp/loader/ldr_core.c, built for the PC as its own tests do) talking to
the real installer (tools/fm1_install.py). The saves must be the same bytes; NEW starts from them in fm1-emu; then the same back to
OLD. Each way also with the power gone half way, and with the host's older, slow protocol. Needs FM1_BASE, and fm1-live."""
import os, shutil, subprocess, sys, tempfile, types
from pathlib import Path
OLD, NEW = (Path(a).resolve() for a in sys.argv[1:3])
BASE = Path(os.environ.get("FM1_BASE", "/home/claude/ref/fm1-base")); LIVE = os.environ.get("FM1_LIVE", "/home/claude/ref/fm1-emu/target/release/fm1-live")
HERE = Path(__file__).resolve().parents[2]; T = Path(tempfile.mkdtemp(prefix="slot-")); bad = 0
sys.path[:0] = [str(BASE / "bsp/tests"), str(BASE / "tools")]; os.environ["FM1_INSTALL_TOOLS"] = str(BASE / "tools")
src = (BASE / "bsp/tests/install_fast_test.py").read_text(); F = types.ModuleType("fast"); F.__file__ = str(BASE / "bsp/tests/install_fast_test.py")
exec(compile(src[:src.index("\ndef main():")], F.__file__, "exec"), F.__dict__)      # its Loader (the pipe as a MIDI port) and its write(), without its own tests
I = F.I
SMALL, BIG = 0x93000, 0xD0000
SAVES = [(0xD0000, 0xE0000), (0xFC000, 0x100000)]     # app.h APP_STORE_MAP, and all above

def ok(c, what):
    global bad
    print(f"  {'ok  ' if c else 'FAIL'} {what}", flush=True); bad += not c

def loader(end):                                     # the loader of a package whose app area ends there
    src = (BASE / "bsp/tests/ldr_pipe.c").read_text()
    a = src.index("static int in_range("); b = src.index("\n}\n", a) + 3
    src = src[:a] + '#define FL_IN(off, n, lo, hi) ((hi) >= (lo) && (off) >= (lo) && (off) <= (hi) && (n) <= (hi) - (off))\n#define FL_DATA_LO (FL_APP_END > 0x97000u ? FL_APP_END : 0x97000u)\n#include "../loader/ldr_range.h"\nstatic int in_range(uint32_t off, uint32_t n) { return LDR_RANGE_OK(off, n, res_lo, res_hi); }\n' + src[b:]
    c = BASE / "bsp/tests/ldr_pipe_slot.c"; c.write_text(src); exe = T / f"ldr{end:x}"
    try:
        subprocess.run(["cc", "-std=c11", "-D_DEFAULT_SOURCE", "-O1", "-w", "-Ichip", "-DLDR_FAST_CHUNK=4096u", "-DOTA_FRAME_MAX=4200u", "-DLDR_SLOT_SWITCH=1", f"-DFL_APP_END={end:#x}u",
                        "tests/ldr_pipe_slot.c", "-o", str(exe)], cwd=BASE / "bsp", check=True)
    finally: c.unlink()
    return str(exe)

def emu(fw, flash, keys, ms, name):
    env = dict(os.environ, FM1_BENCH_KEYS=keys, FM1_BENCH_PANEL=str(T / f"{name}.ppm"), FM1_BENCH_JSON=str(T / f"{name}.json"))
    r = subprocess.run([LIVE, "--fwsc", str(fw), "--flash", str(flash), "--mhz", "245", "--bench", str(ms)], cwd=T, env=env, capture_output=True, text=True)
    ok(r.returncode == 0, f"{name}: runs in fm1-emu"); return r.stdout + r.stderr

def install(fw, end, flash, cut=None, classic=False):
    exe = loader(end); image = I.logical_image(fw.read_bytes()); subprocess.run([exe, "rearm", str(flash)], check=True)
    if cut:
        dev = F.Loader(exe, str(flash), cut_after=cut); err, _ = F.write(dev, image); ok(err is not None, f"the power goes after {cut} sectors ({err})")
    dev = F.Loader(exe, str(flash)); err, _ = F.write(dev, image, classic); rc = dev.wait()
    nor = flash.read_bytes(); ok(err is None and rc == 0, f"installed ({len(dev.reqs)} reads, {err}, {rc})")
    ok(nor[0x4000:end] == image[0x400 + 0x4000:0x400 + end], f"the app area up to {end:#x} is the package's")
    return nor

def saves(nor): return [nor[a:b] for a, b in SAVES]

def state(flash, name, app):                         # what is saved, as a version of the app reads it: the simulator's (same code as the FM-1's)
    s = T / "state.txt"; what = ["users", "eng", "preset", "filled", "locks", "drums", "bass", "dlocks", "song", "kit", "mute", "bpitch", "pat"]
    s.write_text(f"wait 300\nflash_load {flash}\nreboot\nwait 900\n" + "".join(f"expect {w} -77\n" for w in what))
    out = subprocess.run([str(app), str(s), str(T)], capture_output=True, text=True).stdout
    return " ".join(l.split()[2] + "=" + l.split()[-1] for l in out.splitlines() if l.startswith("FAIL"))

t = 1000; K = ["900:pot:900"]
def tap(b, hold=60, gap=140):
    global t
    K.append(f"{t}:{b}"); K.append(f"{t + hold}:{b}^"); t += hold + gap
def turn(e, n):
    global t
    K.append(f"{t}:e{e}:{n:+d}"); t += 400
turn(6, 3); turn(2, 5); tap("SAVE", 1300); turn(6, 30); tap("SAVE", 1300)                      # two presets of one's own
tap("REC"); tap("C4"); tap("E4"); tap("G4"); tap("B4"); tap("REC")                              # a pattern
tap("SEQ"); tap("SEQ")                                                                        # (past the drums, to the sound)
K.append(f"{t}:SEQ"); t += 500; tap("F3"); turn(2, 9); turn(3, -7); tap("A3"); turn(2, -12); K.append(f"{t}:SEQ^"); t += 200         # locks
tap("SEQ"); [tap("SEL") for _ in range(5)]; turn(3, 1); turn(4, 2); turn(2, 1); turn(3, 2)         # a song of two
tap("SEQ"); [tap("SEL") for _ in range(3)]; turn(2, 1); tap("D#4"); turn(2, 1); tap("F#3"); turn(2, 7); tap("SEL"); K.append(f"{t}:A3"); t += 200; turn(3, 9); K.append(f"{t}:A3^"); t += 200; tap("SAVE", 100, 900)          # drums, a bass, a knob, a drum's lock
subprocess.run(["sh", str(HERE / "run.sh"), str(HERE / "app/tests/speed.txt"), str(T)], env=dict(os.environ, FM1_BASE=str(BASE)), check=True, capture_output=True)
SIM = next(p for p in (BASE / "pumpapp/build/host").glob("*_host"))
AGAIN = "900:pot:900,2500:REC,2600:REC^,2800:%s,2900:%s^,3100:REC,3200:REC^,3500:SAVE,3600:SAVE^"       # the first note another, so that the patterns are written again
print("made and saved in", OLD.name); f0 = T / "old.bin"; emu(OLD, f0, ",".join(K), t + 800, "old")
s0 = saves(f0.read_bytes()); st0 = state(f0, "old", SIM); print("   ", st0)
ok("users=2" in st0 and "filled=0" not in st0 and " locks=0" not in st0 and "dlocks=0" not in st0 and "drums=0" not in st0 and "bass=0" not in st0 and "song=0" not in st0, "there is something of everything to lose")
for how, kw in (("", {}), (", the power cut half way", dict(cut=70)), (", the slow protocol", dict(classic=True))):
    print(f"{OLD.name} -> {NEW.name}{how}"); f1 = T / "new.bin"; shutil.copy(f0, f1)
    n = install(NEW, BIG, f1, **kw); ok(saves(n) == s0, "every byte of the saves is the same")
    emu(NEW, f1, AGAIN % ("C5", "C5"), 5000, "new" + str(len(how))); st1 = state(f1, "new", SIM); ok(st1 == st0 and saves(f1.read_bytes()) != s0, "it starts from them, and saves them all again: " + st1)
    print(f"{NEW.name} -> {OLD.name}{how}"); f2 = T / "back.bin"; shutil.copy(f1, f2); s1 = saves(f1.read_bytes())
    n = install(OLD, SMALL, f2, **kw); ok(saves(n) == s1, "every byte of the saves is the same")
    ok(n[SMALL:BIG] == b"\xff" * (BIG - SMALL), "nothing of the bigger one is left above the smaller")
    emu(OLD, f2, AGAIN % ("D5", "D5"), 5000, "back" + str(len(how))); st2 = state(f2, "back", SIM); ok(st2 == st0 and saves(f2.read_bytes()) != s1, "it starts from them, and saves them all again: " + st2)
print("panels in", T); print("all well" if not bad else f"{bad} FAILED"); sys.exit(bad != 0)
