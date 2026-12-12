#!/usr/bin/env python3
"""bibian vs Rust vs C++ comparison bench (114% rule).

For each workload in bench/compare/<name>/ it builds main.bbn (bbnc build, -O2),
main.rs (rustc -C opt-level=3, = cargo --release) and main.cpp (g++ -O2), checks
that all three print the same output, then runs the three in turn REPS times (after one warm-up run each).

Gate: bibian / min(Rust, C++) must be <= LIMIT for both
  - time: median wall time
  - RSS:  median peak resident set size (ru_maxrss)

usage: python3 bench/compare/run.py [--bbnc PATH] [--reps N] [--limit 1.14] [--gate] [name ...]
Informational for now (the owner has not made it a gate yet): exit status is 0
unless --gate is given, then 1 if any workload is over the limit.
"""
import argparse, os, shutil, statistics, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def make_wordscan_input(path):
    # deterministic ~64 MB text: words of 1..12 letters, lines of 1..20 words
    s = 88172645463325252
    mask = (1 << 64) - 1
    out = bytearray()
    words_in_line = 0
    while len(out) < 64 * 1024 * 1024:
        s ^= (s << 13) & mask; s ^= s >> 7; s ^= (s << 17) & mask
        n = s % 12 + 1
        out += bytes(97 + (s >> (8 + i * 4)) % 26 for i in range(n))
        words_in_line += 1
        if words_in_line >= (s >> 40) % 20 + 1:
            out += b"\n"; words_in_line = 0
        else:
            out += b" "
    with open(path, "wb") as f:
        f.write(out)


def build(lang, src, exe, bbnc):
    if lang == "bibian":
        cmd = [bbnc, "build", src, "-o", exe]
    elif lang == "rust":
        cmd = ["rustc", "-C", "opt-level=3", "--edition=2021", "-o", exe, src]
    else:
        cmd = [os.environ.get("CXX", "g++"), "-O2", "-std=c++17", "-o", exe, src]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"build failed: {' '.join(cmd)}\n{r.stdout}{r.stderr}")


def run_once(measure, exe, cwd):
    """returns (seconds, peak RSS in KiB, stdout)"""
    r = subprocess.run([measure, exe], cwd=cwd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"{exe} exited with {r.returncode}\n{r.stderr}")
    t, rss = r.stderr.split()[-2:]
    return float(t), int(rss), r.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bbnc", default=os.path.join(ROOT, "build/release/bbnc"))
    ap.add_argument("--reps", type=int, default=11)
    ap.add_argument("--limit", type=float, default=1.14)
    ap.add_argument("--gate", action="store_true", help="exit 1 when a workload is over the limit")
    ap.add_argument("names", nargs="*")
    a = ap.parse_args()
    names = a.names or sorted(d for d in os.listdir(HERE) if os.path.isfile(os.path.join(HERE, d, "main.bbn")))
    work = tempfile.mkdtemp(prefix="bbn-compare-")
    measure = os.path.join(work, "measure")
    subprocess.run([os.environ.get("CC", "cc"), "-O2", "-o", measure, os.path.join(HERE, "measure.c")], check=True)
    langs = [("bibian", "main.bbn"), ("rust", "main.rs"), ("cpp", "main.cpp")]
    print(f"{'workload':<10} {'bibian':>9} {'rust':>9} {'c++':>9} {'time':>7}   {'bibian':>8} {'rust':>8} {'c++':>8} {'rss':>7}")
    print(f"{'':<10} {'(ms)':>9} {'(ms)':>9} {'(ms)':>9} {'ratio':>7}   {'(MiB)':>8} {'(MiB)':>8} {'(MiB)':>8} {'ratio':>7}")
    over = []
    for name in names:
        d = os.path.join(work, name)
        os.makedirs(d)
        if name == "wordscan":
            make_wordscan_input(os.path.join(d, "input.txt"))
        exes = {}
        for lang, f in langs:
            exes[lang] = os.path.join(d, lang)
            build(lang, os.path.join(HERE, name, f), exes[lang], a.bbnc)
        samples = {lang: ([], []) for lang, _ in langs}
        outs = {}
        for lang, _ in langs:  # warm-up (page cache, CPU frequency)
            run_once(measure, exes[lang], d)
        for _ in range(a.reps):  # interleaved so that machine load drifts hit all three alike
            for lang, _ in langs:
                t, rss, out = run_once(measure, exes[lang], d)
                samples[lang][0].append(t); samples[lang][1].append(rss); outs[lang] = out
        res = {lang: (statistics.median(ts), statistics.median(rs)) for lang, (ts, rs) in samples.items()}
        if len(set(outs.values())) != 1:
            sys.exit(f"{name}: outputs differ: {outs}")
        bt, br = res["bibian"]
        tbase = min(res["rust"][0], res["cpp"][0])
        rbase = min(res["rust"][1], res["cpp"][1])
        tr, rr = bt / tbase, br / rbase
        flag = ""
        if tr > a.limit: flag += " TIME"
        if rr > a.limit: flag += " RSS"
        if flag: over.append(name)
        mb = lambda k: k / 1024
        print(f"{name:<10} {bt*1000:9.1f} {res['rust'][0]*1000:9.1f} {res['cpp'][0]*1000:9.1f} {tr*100:6.0f}%   "
              f"{mb(br):8.1f} {mb(res['rust'][1]):8.1f} {mb(res['cpp'][1]):8.1f} {rr*100:6.0f}%{flag}")
    shutil.rmtree(work)
    print(f"\nlimit {a.limit*100:.0f}% of min(Rust, C++), median of {a.reps} runs; over: {', '.join(over) or 'none'}")
    return 1 if over and a.gate else 0


if __name__ == "__main__":
    sys.exit(main())
