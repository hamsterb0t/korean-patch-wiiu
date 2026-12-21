#!/usr/bin/env python3
"""Mutation test for the GamePad write core: break one key check at a time and make sure the tests notice.

Each mutant is one exact text replacement in a copy of core/ (the real core/ is never touched). For every
mutant the unit test and the fuzzer of the changed module are built with ASan + UBSan against the copy and
run; a mutant is "caught" when at least one of them fails. Exit status 0 only if every mutant is caught and
the unmutated core passes.

  make -C homebrew/gamepad-write/tests mutants        (or: python3 mutants.py [-j N] [--markdown])
"""
import argparse
import concurrent.futures
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CORE = os.path.join(HERE, "..", "core")
BUILD = os.path.join(HERE, "build", "mutants")
CC = os.environ.get("CC", "gcc")
CFLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-Wpedantic", "-Wshadow", "-Wformat=2", "-O1", "-g",
          "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
ENV = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:abort_on_error=1", UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1")
TIMEOUT = 300

# (id, file, what is broken, old text, new text). old must occur exactly once.
MUTANTS = [
    ("K1", "kodiff.c", "piece order not checked (pos < prev never true)",
     "if (!len || pos < prev ||", "if (!len || prev > (uint64_t)size ||"),
    ("K2", "kodiff.c", "empty pieces accepted (!len dropped)",
     "if (!len || pos < prev", "if (pos < prev"),
    ("K3", "kodiff.c", "piece may end one byte past the file",
     "(uint64_t)pos + len > size", "(uint64_t)pos + len > (uint64_t)size + 1u"),
    ("K4", "kodiff.c", "bytes after the last piece ignored",
     "if (at != patch_size) return KD_ERR_TRAILING;", ""),
    ("K5", "kodiff.c", "original hash named in the patch not compared",
     "if (!expect_orig || memcmp(patch + 12, expect_orig, 32)) return KD_ERR_ORIGINAL;", "if (!expect_orig) return KD_ERR_ORIGINAL;"),
    ("K6", "kodiff.c", "result hash not checked",
     "if (memcmp(sha, expect_new, 32)) return KD_ERR_RESULT;", ""),
    ("K7", "kodiff.c", "out not cleared on early (head) failures (the old behaviour)",
     "if (e != KD_OK && out_cap) memset(out, 0, out_cap);", "if (e >= KD_ERR_PIECE && e != KD_ERR_OVERLAP && out_cap) memset(out, 0, out_cap);"),
    ("K8", "kodiff.c", "out overlapping orig not refused",
     "if (overlaps(out, out_cap, patch, patch_size) || overlaps(out, out_cap, orig, orig_size)) return KD_ERR_OVERLAP;",
     "if (overlaps(out, out_cap, patch, patch_size)) return KD_ERR_OVERLAP;"),
    ("K9", "kodiff.c", "version low byte of the original not compared",
     "orig[1] != patch[6] || orig[2] != patch[7]", "orig[1] != patch[6]"),
    ("L1", "langcore.c", "picture size may be larger than palette + b*c",
     "if ((uint64_t)e.size != (uint64_t)LC_PALETTE_SIZE + (uint64_t)e.b * e.c) {",
     "if ((uint64_t)e.size < (uint64_t)LC_PALETTE_SIZE + (uint64_t)e.b * e.c) {"),
    ("L2", "langcore.c", "entries may share one byte (overlap off by one)",
     "si < endj && sj < endi", "si + 1u < endj && sj + 1u < endi"),
    ("L3", "langcore.c", "CRC of the last block not checked",
     "for (uint32_t n = 1; n < nblocks; n++) {", "for (uint32_t n = 1; n + 1u < nblocks; n++) {"),
    ("L4", "langcore.c", "entry may end one byte past the image",
     "if (end > img_size) {", "if (end > (uint64_t)img_size + 1u) {"),
    ("L5", "langcore.c", "duplicate ids accepted",
     "if (ei.id == ej.id) {", "if (ei.id == ej.id && 0) {"),
    ("L6", "langcore.c", "257 TOC entries accepted",
     "count > LC_TOC_MAX_ENTRIES)", "count > LC_TOC_MAX_ENTRIES + 1u)"),
    ("L7", "langcore.c", "compare: bytes after the block 1-4 CRC slots may differ",
     "uint32_t low_blocks = nblocks - 1u < 4u ? nblocks - 1u : 4u;", "uint32_t low_blocks = nblocks - 1u < 4u ? nblocks - 1u : 5u;"),
    ("L8", "langcore.c", "compare: first byte of each gap not compared",
     "uint32_t p = first_diff(io, in, pos, s);", "uint32_t p = first_diff(io, in, pos + 1u, s);"),
    ("L9", "langcore.c", "compare: LC_CMP_PALETTE also lets non-picture entries change",
     "            if (p != end) {\n                d->first_bad_offset = p;\n                d->bad_entry_id = en.id;\n                return LC_ERR_DIFF_ENTRY;",
     "            if (p != end && !(flags & LC_CMP_PALETTE)) {\n                d->first_bad_offset = p;\n                d->bad_entry_id = en.id;\n                return LC_ERR_DIFF_ENTRY;"),
    ("L10", "langcore.c", "compare: bytes after the last entry not compared",
     "uint32_t p = first_diff(io, in, pos, img_size);", "uint32_t p = img_size; (void)pos;"),
    ("L11", "langcore.c", "compare: version bytes of the header not compared",
     "if (memcmp(orig, new_data, LC_HEADER_SIZE) != 0)", "if (memcmp(orig, new_data, 1) != 0)"),
    ("L12", "langcore.c", "lc_run: bank change before activate not noticed",
     "now.lang != rep->before.lang || now.bank != rep->before.bank", "now.lang != rep->before.lang"),
]

SUITES = {
    "kodiff.c": [("unit", ["test_kodiff.c", "kodiff.c", "langcore.c"], []),
                 ("fuzz", ["fuzz_kodiff.c", "kodiff.c", "langcore.c"], [])],
    "langcore.c": [("unit", ["test_langcore.c", "langcore.c"], []),
                   ("fuzz", ["fuzz_langcore.c", "langcore.c"], [])],
}


def build_and_run(core_dir, work, name, sources):
    srcs = [os.path.join(core_dir, s) if not s.startswith(("test_", "fuzz_")) else os.path.join(HERE, s) for s in sources]
    exe = os.path.join(work, name)
    r = subprocess.run([CC, *CFLAGS, "-I" + core_dir, "-o", exe, *srcs], capture_output=True, text=True)
    if r.returncode != 0:
        return "build failed", r.stderr[-2000:]
    try:
        r = subprocess.run([exe], capture_output=True, text=True, env=ENV, timeout=TIMEOUT)
    except subprocess.TimeoutExpired:
        return "timeout", ""
    return ("pass" if r.returncode == 0 else "FAIL"), (r.stdout + r.stderr)[-600:]


def run_one(m):
    mid, fname, what, old, new = m
    work = os.path.join(BUILD, mid)
    core_dir = os.path.join(work, "core")
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(CORE, core_dir)
    if mid != "base":
        path = os.path.join(core_dir, fname)
        text = open(path, encoding="utf-8").read()
        n = text.count(old)
        if n != 1:
            return mid, what, {"apply": f"old text found {n} times"}
        open(path, "w", encoding="utf-8").write(text.replace(old, new))
    files = [fname] if mid != "base" else ["kodiff.c", "langcore.c"]
    res = {}
    for f in files:
        for kind, sources, _ in SUITES[f]:
            res[f"{kind}:{f}"] = build_and_run(core_dir, work, f"{kind}_{f[:-2]}", sources)
    return mid, what, res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-j", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--markdown", action="store_true", help="print the result table in Markdown")
    ap.add_argument("only", nargs="*", help="mutant ids to run (default: all)")
    a = ap.parse_args()
    os.makedirs(BUILD, exist_ok=True)

    base = run_one(("base", "", "unmutated core", "", ""))
    bad_base = [k for k, v in base[2].items() if v[0] != "pass"]
    if bad_base:
        print("the unmutated core does not pass:", bad_base)
        for k in bad_base:
            print(k, base[2][k][1])
        return 2

    todo = [m for m in MUTANTS if not a.only or m[0] in a.only]
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.j) as ex:
        results = list(ex.map(run_one, todo))

    survived = 0
    if a.markdown:
        print("| 변형 | 일부러 고친 검사 | 단위 시험 | 퍼저 |")
        print("|---|---|---|---|")
    for mid, what, res in results:
        if "apply" in res:
            print(f"{mid}: could not apply: {res['apply']}")
            survived += 1
            continue
        unit = next(v for k, v in res.items() if k.startswith("unit"))
        fuzz = next(v for k, v in res.items() if k.startswith("fuzz"))
        caught = [s for s in (unit[0], fuzz[0]) if s not in ("pass",)]
        if any(s == "build failed" for s in (unit[0], fuzz[0])):
            print(f"{mid}: build failed\n{unit[1] if unit[0] == 'build failed' else fuzz[1]}")
            survived += 1
            continue
        ok = bool(caught)
        survived += not ok
        mark = lambda s: "잡음" if s in ("FAIL", "timeout") else "통과(못 잡음)"
        if a.markdown:
            print(f"| {mid} | {what} | {mark(unit[0])} | {mark(fuzz[0])} |")
        else:
            print(f"{mid:4} {'caught  ' if ok else 'SURVIVED'} unit={unit[0]:7} fuzz={fuzz[0]:7} {what}")
    print(f"\n{len(results) - survived} of {len(results)} mutants caught")
    return 1 if survived else 0


if __name__ == "__main__":
    sys.exit(main())
