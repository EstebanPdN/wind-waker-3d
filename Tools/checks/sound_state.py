#!/usr/bin/env python3
"""Does the rearranged JAudio come to the same state as an earlier one? See sound_state.cpp.

python3 Tools/checks/sound_state.py [COMMIT] [SEEDS]      COMMIT defaults to 1c36fdb, the last one with the original loops
"""
import concurrent.futures, pathlib, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
COMMIT = sys.argv[1] if len(sys.argv) > 1 else "1c36fdb"
SEEDS = int(sys.argv[2]) if len(sys.argv) > 2 else 24
FILES = """Track Channel ChannelMgr ChGlobal ChAllocQueue DSPChannel DSPInterface DriverIF DriverTables Oscillator Calc SeqCtrl
SeqParser TrackInterrupt OuterParam RegisterParam TrackPort Player_impl NoteMgr Callback Rate""".split()
FLAGS = """-std=gnu++20 -O2 -w -Wno-c++11-narrowing -fno-strict-aliasing -ffp-contract=off -fno-rtti -DTARGET_PC=1 -DVERSION=3 -DDUSK_TARGET_3DS=1
-DNDEBUG=1 -DMTX_USE_PS=1""".split()


def compile(tree, out):
    earlier = [f"-I{tree}/include"] if tree != ROOT / "Source/game" else []
    include = earlier + [f"-I{ROOT}/Source/{p}/include" for p in ("render", "port", "sdk", "extern/aurora", "game")]
    first = ["-include", f"{ROOT}/Source/port/include/pc/cos_pc_config.h", "-include", f"{ROOT}/Source/sdk/include/cos_sdk_extras.h"]
    sources = [f"{tree}/src/JSystem/JAudio/JAS{n}.cpp" for n in FILES] + [f"{ROOT}/Source/game/src/JSystem/JSupport/JSUList.cpp", f"{ROOT}/Tools/checks/sound_state.cpp"]
    jobs = []
    out.mkdir()
    for s in sources:
        o = out / (pathlib.Path(s).stem + ".o")
        jobs.append((o, subprocess.Popen(["clang++", *FLAGS, *first, *include, "-c", s, "-o", str(o)])))
    if any(p.wait() for _, p in jobs):
        sys.exit("does not compile")
    subprocess.run(["clang++", *[str(o) for o, _ in jobs], "-o", str(out / "play")], check=True)
    return out / "play"


with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    (d / "first").mkdir()
    tar = subprocess.run(["git", "archive", COMMIT, "Source/game/include/JSystem/JAudio", "Source/game/src/JSystem/JAudio"], cwd=ROOT,
                         check=True, capture_output=True).stdout
    subprocess.run(["tar", "-x", "-C", str(d / "first")], input=tar, check=True)
    programs = [compile(d / "first/Source/game", d / "a"), compile(ROOT / "Source/game", d / "b")]

    def run(seed):
        a, b = (subprocess.run([str(p), str(seed)], capture_output=True, text=True) for p in programs)
        if a.returncode or b.returncode:
            return seed, f"ends with {a.returncode} and {b.returncode}: {a.stderr[-200:]} {b.stderr[-200:]}"
        if a.stdout == b.stdout:
            return seed, None, b.stderr.strip()
        part = next(i for i, (x, y) in enumerate(zip(a.stdout.splitlines(), b.stdout.splitlines())) if x != y)
        a, b = (subprocess.run([str(p), str(seed), str(part)], capture_output=True, text=True).stdout.splitlines() for p in programs)
        return seed, f"differs at part {part}: " + "; ".join(f"{x} / {y}" for x, y in zip(a, b) if x != y)[:900]

    bad = 0
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for result in pool.map(run, range(1, SEEDS + 1)):
            if result[1]:
                bad += 1
                print(f"seed {result[0]} {result[1]}")
            else:
                print(result[2])
    print(f"{SEEDS - bad} of {SEEDS} pieces of 6000 parts come to the same state")
    sys.exit(bool(bad))
