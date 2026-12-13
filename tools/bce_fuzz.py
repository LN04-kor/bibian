#!/usr/bin/env python3
"""범위 검사 생략(BCE) 차분 퍼저.

배열·인덱스·가드·루프·mut 호출이 섞인 무작위 bibian 프로그램을 만들고 세 가지로 빌드해 비교한다.
  off          모든 검사를 남긴다 (기준)
  verify       full 단계로 생략한 검사를 되살려 확인한다
  verify-local local 단계로 같은 확인
생략한 검사가 실패하면 런타임이 "bbnc bug"를 출력하므로 바로 잡히고, 출력이나 종료 코드가 기준과
다르면 그것도 잘못이다. 찾은 프로그램은 --out 폴더에 남긴다.

  python3 tools/bce_fuzz.py --bbnc build/release/bbnc --count 500
"""
import argparse
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ARRS = ["a", "b"]
INTS = ["i", "j", "k"]


class Gen:
    def __init__(self, rng):
        self.r = rng
        self.loopvar = 0

    def arr(self):
        return self.r.choice(ARRS)

    def small(self):
        return str(self.r.randint(0, 4))

    def ival(self, vars_):
        r = self.r.random()
        if r < 0.25:
            return self.small()
        if r < 0.45:
            return f"{self.arr()}.Len()"
        if r < 0.65:
            return f"{self.arr()}.Len() - {self.r.randint(1, 2)}"
        v = self.r.choice(vars_)
        if r < 0.85:
            return f"{v} + {self.r.randint(1, 2)}"
        if r < 0.92:
            return f"{v} - 1"
        return v

    def cond(self, vars_):
        v, a = self.r.choice(vars_), self.arr()
        k = self.r.randint(0, 6)
        return [
            f"{v} < {a}.Len()",
            f"{v} >= 0 && {v} < {a}.Len()",
            f"{v} < 0 || {v} >= {a}.Len()",
            f"{v} <= {a}.Len()",
            f"{a}.Len() > {v}",
            f"{a}.Len() > 0",
            f"{v} + 1 < {a}.Len() && {v} >= 0",
        ][k]

    def stmt(self, vars_, depth, out, ind):
        p = " " * ind
        r = self.r.random()
        a = self.arr()
        v = self.r.choice(vars_)
        assignable = [x for x in vars_ if x in INTS]
        if r < 0.14 and assignable:
            out.append(f"{p}{self.r.choice(assignable)} = {self.ival(vars_)}")
        elif r < 0.36:
            acc = f"io::PrintLn({a}[{v}])" if r < 0.30 else f"{a}[{v}] = {self.ival(vars_)}"
            if self.r.random() < 0.8:  # 대부분은 가드 안에서 (맞는 가드도, 틀린 가드도 나온다)
                out.append(f"{p}if ({self.cond([v])}) {{")
                if self.r.random() < 0.3:  # 가드와 접근 사이에서 길이를 바꿀 수도 있는 호출
                    call = self.r.choice([f"Shrink(mut {a})", f"Grow(mut {a})", f"Touch(mut {a}, i)"])
                    out.append(f"{p}    {call}")
                out.append(f"{p}    {acc}")
                out.append(f"{p}}}")
            else:
                out.append(f"{p}{acc}")
        elif r < 0.42:
            out.append(f"{p}{a}.Push({self.small()})")
        elif r < 0.47:
            out.append(f"{p}if ({a}.Len() > 0) {{")
            out.append(f"{p}    {a}.Pop()")
            out.append(f"{p}}}")
        elif r < 0.51:
            out.append(f"{p}{self.r.choice(['Shrink', 'Grow'])}(mut {a})")
        elif r < 0.54:
            out.append(f"{p}Touch(mut {a}, {v})")
        elif r < 0.56:
            out.append(f"{p}{a} = {'b' if a == 'a' else 'a'}")
        elif r < 0.58:
            out.append(f"{p}{a}.Clear()")
        elif r < 0.60:
            out.append(f"{p}io::PrintLn(Peek({a}, {v}))")
        elif r < 0.80 and depth < 3:
            out.append(f"{p}if ({self.cond(vars_)}) {{")
            self.block(vars_, depth + 1, out, ind + 4)
            if self.r.random() < 0.4:
                out.append(f"{p}}} else {{")
                self.block(vars_, depth + 1, out, ind + 4)
            out.append(f"{p}}}")
        elif r < 0.92 and depth < 3:
            self.loopvar += 1
            lv = f"q{self.loopvar}"
            lo = self.r.choice(["0", "1", v])
            hi = self.r.choice([f"{a}.Len()", f"{a}.Len() - 1", f"{a}.Len() + 1", v, "3"])
            out.append(f"{p}loop range(int {lv} = {lo} until {hi}) {{")
            self.block(vars_ + [lv], depth + 1, out, ind + 4)
            out.append(f"{p}}}")
        elif depth < 3 and assignable:
            w = self.r.choice(assignable)
            self.loopvar += 1
            c = f"c{self.loopvar}"  # 루프마다 따로 센다: 안쪽 루프가 바깥 횟수를 되돌리지 않게
            out.append(f"{p}int {c} = 0")
            out.append(f"{p}loop ({w} < {a}.Len() && {c} < 20) {{")
            self.block(vars_, depth + 1, out, ind + 4)
            out.append(f"{p}    {w} = {w} + {self.r.randint(1, 2)}")
            out.append(f"{p}    {c} = {c} + 1")
            out.append(f"{p}}}")
        else:
            out.append(f"{p}io::PrintLn({v})")

    def block(self, vars_, depth, out, ind):
        for _ in range(self.r.randint(1, 4)):
            self.stmt(vars_, depth, out, ind)

    def program(self):
        lits = lambda: "[" + ", ".join(str(self.r.randint(0, 9)) for _ in range(self.r.randint(2, 6))) + "]"
        out = [
            "use std::io",
            "",
            "void Shrink(mut int[] xs) {",
            "    if (xs.Len() > 0) {",
            "        xs.Pop()",
            "    }",
            "}",
            "",
            "void Grow(mut int[] xs) {",
            "    xs.Push(1)",
            "}",
            "",
            "void Touch(mut int[] xs, int t) {",
            "    if (t >= 0 && t < xs.Len()) {",
            "        xs[t] = xs[t] + 1",
            "    }",
            "}",
            "",
            "int Peek(int[] xs, int t) {",
            "    if (t < xs.Len() && t >= 0) {",
            "        return xs[t]",
            "    }",
            "    return 0 - 1",
            "}",
            "",
            "void Main() {",
            f"    int[] a = {lits()}",
            f"    int[] b = {lits()}",
            f"    int i = {self.r.randint(0, 1)}",
            f"    int j = {self.r.randint(0, 1)}",
            f"    int k = {self.r.randint(0, 1)}",
        ]
        body = []
        for _ in range(self.r.randint(4, 12)):
            self.stmt(INTS, 0, body, 4)
        out += body
        out += ["    io::PrintLn(a.Len() + b.Len())", "}", ""]
        return "\n".join(out)


def build_run(bbnc, src, mode, work):
    exe = os.path.join(work, "p_" + mode.replace("-", "_"))
    env = dict(os.environ, BBN_BCE=mode, BBN_CFLAGS="-O0")
    b = subprocess.run([bbnc, "build", src, "-o", exe], env=env, capture_output=True, text=True)
    if b.returncode != 0:
        return ("build", b.returncode, b.stderr)
    try:
        p = subprocess.run(["sh", "-c", 'ulimit -v 1000000; exec "$0"', exe], capture_output=True, text=True,
                           timeout=20)
    except subprocess.TimeoutExpired:
        return ("timeout", 0, "")
    return ("run", p.returncode, p.stdout + p.stderr)


def one(args, seed):
    src_text = Gen(random.Random(seed)).program()
    with tempfile.TemporaryDirectory() as work:
        src = os.path.join(work, "main.bbn")
        with open(src, "w") as f:
            f.write(src_text)
        base = build_run(args.bbnc, src, "off", work)
        if base[0] == "build":
            return seed, "skip", src_text, base[2]
        for mode in ("verify", "verify-local"):
            got = build_run(args.bbnc, src, mode, work)
            if got != base or "bbnc bug" in got[2]:
                return seed, f"mismatch ({mode})", src_text, f"off: {base}\n{mode}: {got}"
    return seed, "ok", None, None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bbnc", required=True)
    ap.add_argument("--count", type=int, default=200)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", default="bce-fuzz-failures")
    args = ap.parse_args()
    args.bbnc = os.path.abspath(args.bbnc)
    stats = {"ok": 0, "skip": 0, "bad": 0}
    with ThreadPoolExecutor(args.jobs) as ex:
        for seed, status, text, detail in ex.map(lambda s: one(args, s), range(args.seed, args.seed + args.count)):
            if status == "ok":
                stats["ok"] += 1
            elif status == "skip":
                stats["skip"] += 1
                if stats["skip"] <= 3:
                    print(f"seed {seed}: did not compile\n{detail}", file=sys.stderr)
            else:
                stats["bad"] += 1
                os.makedirs(args.out, exist_ok=True)
                path = os.path.join(args.out, f"seed{seed}.bbn")
                with open(path, "w") as f:
                    f.write(text)
                print(f"seed {seed}: {status} -> {path}\n{detail}")
    print(f"ok {stats['ok']}, did not compile {stats['skip']}, wrong {stats['bad']}")
    sys.exit(1 if stats["bad"] else 0)


if __name__ == "__main__":
    main()
