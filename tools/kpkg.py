"""KOPATCH 1 package builder for the console installer (docs/package-format.md).

The package holds only diffs between the user's own original files and the patched files that
tools/build_release.py made — never a whole Nintendo file.

  python -I tools/kpkg.py build --result dist/v2.4-JPN/storage_mlc --result dist/v2.4-USA/storage_mlc ...
        --orig <mlc01 or storage_mlc backup> --orig <cdn cache> --out <package folder> --version 2.4.0
        [--prev-version 2.3.0] [--prev-result dist/v2.3-JPN/storage_mlc ...] [--bfttf-key-file f]
        [--ref-rule "<result path glob>=<ref path>"] [--no-default-refs] [--strict] [--force]
  python -I tools/kpkg.py verify --pkg <package folder> --orig <root> [...] [--result <dist storage_mlc> ...] [--rewrap]
  python -I tools/kpkg.py info --pkg <package folder> [--files]

--orig roots are recognised by their layout: an mlc01-like tree (<root>/sys/title/<hi>/<lo>/..., also
<root>/storage_mlc/...) or the CDN cache of a CDN download tool (not included) (<root>/<TID16>/files/<path inside the title>).
Every result file needs an original of the same path in some root; each distinct original (sha1) becomes
one variant. If the results of one path differ between --result folders, give --result and --orig in
pairs (same count, same order): the i-th result goes with the original found in the i-th root.
Refs: a variant whose path matches a ref rule gets that file (raw, from the same root if possible) as an
extra COPY source. Built in: CafeStd.ttf of 0005001b/10042400 takes CafeKr.ttf of the same title.
Warnings go to the screen and <out>/build-report.txt; --strict makes them fatal (no package is written).
ADD bytes are checked against every original the build sees (changed and unchanged files, refs, and the
other files of the titles the release touches), raw and unpacked; padding-like repeats are not reported.
Compressed parts nested inside a file (zlib/Yaz0/LH members, tools/kpkg_nest.py) are diffed as their plain
content (KDF2 GROUP, rebuilt on the console) with the original's parts unpacked as sources, so an unchanged
Nintendo member inside a changed part is copied from the user's console, not carried.
The build FAILS (no package) when ADD data - also inside groups, and after unpacking any zlib/Yaz0/LH stream
found in it - holds a whole member (>= 64 bytes, not a padding pattern) of a Nintendo original.
"""
from __future__ import annotations

import argparse
import datetime
import fnmatch
import hashlib
import re
import shutil
import sys
import zlib
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import kpkg_diff as kd  # noqa: E402
import kpkg_manifest as km  # noqa: E402
import kpkg_nest as kn  # noqa: E402
import kpkg_wrap as kw  # noqa: E402
import lh  # noqa: E402

DEFAULT_REF_RULES = [("sys/title/0005001b/10042400/content/CafeStd.ttf",
                      "sys/title/0005001b/10042400/content/CafeKr.ttf")]
SCAN_BLOCK = 32          # original-bytes-in-ADD check: block size of the originals' index
SCAN_MIN_RUN = 64        # ... ADD ops at least this long are scanned
SCAN_MIN_STRETCH = 64    # ... a common stretch at least this long counts
SCAN_MAX_FILE = 64 << 20  # ... other files of the touched titles are indexed up to this size
ADD_WARN_RATIO = 0.5     # WARN when ADD >= this share of the original's unpacked size
_TID = re.compile(r"[0-9A-Fa-f]{16}\Z")


class BuildError(Exception):
    pass


def sha1(b: bytes) -> str:
    return hashlib.sha1(b).hexdigest()


# ---------------------------------------------------------------- roots
def norm_rel(rel: str) -> str:
    """mlc-relative path with lowercase title folders; raises BuildError when it is not sys|usr/title/..."""
    parts = rel.replace("\\", "/").split("/")
    if len(parts) >= 4:
        parts[2], parts[3] = parts[2].lower(), parts[3].lower()
    out = "/".join(parts)
    bad = km.check_mlc_path(out)
    if bad:
        raise BuildError(f"{rel}: {bad}")
    return out


class Root:
    """an original files root: mlc01-like tree or CDN cache"""

    def __init__(self, path: Path):
        path = Path(path)
        if not path.is_dir():
            raise BuildError(f"--orig {path}: not a folder")
        if (path / "sys" / "title").is_dir() or (path / "usr" / "title").is_dir():
            self.kind, self.base = "mlc", path
        elif (path / "storage_mlc" / "sys" / "title").is_dir() or (path / "storage_mlc" / "usr" / "title").is_dir():
            self.kind, self.base = "mlc", path / "storage_mlc"
        elif any(_TID.match(c.name) and (c / "files").is_dir() for c in path.iterdir() if c.is_dir()):
            self.kind, self.base = "cdn", path
        else:
            raise BuildError(f"--orig {path}: neither an mlc01 tree (sys/title/...) nor a CDN cache (<TID>/files/...)")
        self.path = path

    def __repr__(self):
        return f"{self.kind}:{self.path}"

    def find(self, rel: str) -> Path | None:
        parts = rel.split("/")
        hi, lo, rest = parts[2], parts[3], parts[4:]
        if self.kind == "mlc":
            cands = [self.base.joinpath(*parts),
                     self.base.joinpath(parts[0], parts[1], hi.upper(), lo.upper(), *rest)]
        else:
            cands = [self.base.joinpath((hi + lo).upper(), "files", *rest),
                     self.base.joinpath(hi + lo, "files", *rest)]
        for c in cands:
            if c.is_file():
                return c
        return None

    def title_files(self, rel: str):
        """(mlc-relative path, file) of every file of rel's title folder in this root"""
        parts = rel.split("/")
        hi, lo = parts[2], parts[3]
        prefix = "/".join(parts[:4])
        if self.kind == "mlc":
            dirs = [self.base.joinpath(parts[0], parts[1], hi, lo), self.base.joinpath(parts[0], parts[1], hi.upper(), lo.upper())]
        else:
            dirs = [self.base.joinpath((hi + lo).upper(), "files"), self.base.joinpath(hi + lo, "files")]
        seen = set()
        for d in dirs:
            if not d.is_dir() or d.resolve() in seen:
                continue
            seen.add(d.resolve())
            for p in sorted(d.rglob("*")):
                if p.is_file():
                    yield f"{prefix}/{p.relative_to(d).as_posix()}", p


def result_files(d: Path) -> dict[str, Path]:
    """rel path -> file of a build_release.py output (<dist>/storage_mlc or the storage_mlc folder itself)"""
    d = Path(d)
    if (d / "storage_mlc").is_dir():
        d = d / "storage_mlc"
    if not d.is_dir():
        raise BuildError(f"{d}: not a folder")
    out: dict[str, Path] = {}
    for p in sorted(d.rglob("*")):
        if p.is_file():
            rel = norm_rel(p.relative_to(d).as_posix())
            if rel in out:
                raise BuildError(f"{d}: {rel} twice (title folder case)")
            out[rel] = p
    if not out:
        raise BuildError(f"{d}: no files")
    return out


# The installer works in manifest order. The system font goes first: when an install stops half way, Korean
# messages without the Korean glyphs would be unreadable, the other way round nothing looks different.
FONT_PATH = "sys/title/0005001b/10042400/content/CafeStd.ttf"


def parse_ref_rule(s: str) -> tuple[str, str]:
    if "=" not in s:
        raise BuildError(f"--ref-rule {s!r}: expected '<result path glob>=<ref path>'")
    g, r = s.split("=", 1)
    r = norm_rel(r.strip())
    return g.strip(), r


# ---------------------------------------------------------------- original bytes in ADD
class _Bloom:
    def __init__(self, n_items: int):
        bits = 1 << 20
        while bits < n_items * 32 and bits < 1 << 31:
            bits <<= 1
        self.mask = bits - 1
        self.bm = bytearray(bits >> 3)

    def _pos(self, h: int):
        m = self.mask
        return h & m, (h >> 21) & m, (h >> 42) & m

    def add(self, h: int) -> None:
        bm = self.bm
        for p in self._pos(h):
            bm[p >> 3] |= 1 << (p & 7)

    def __contains__(self, h: int) -> bool:
        bm = self.bm
        return all(bm[p >> 3] >> (p & 7) & 1 for p in self._pos(h))


SCAN_MAX_PERIOD = 16     # ... a stretch that repeats a unit of at most this many bytes is padding, not reported


def _periodic(b: bytes, max_period: int = SCAN_MAX_PERIOD) -> bool:
    """True when b is one short unit repeated (00 20 00 20 ..., FF FF ..., 'ABCDABCD...')"""
    return any(b[p:] == b[:-p] for p in range(1, min(max_period, len(b) - 1) + 1))


def scan_original_bytes(runs: list[tuple[int, list[tuple[int, bytes]]]], originals: list[tuple[str, bytes]],
                        block: int = SCAN_BLOCK, min_stretch: int = SCAN_MIN_STRETCH) -> dict:
    """runs: [(variant id, [(target pos, ADD bytes), ...])], originals: [(label, bytes)].
    -> {variant id: {"bytes": n, "stretches": k, "longest": m, "by": {label: n}}} for stretches of at least
    min_stretch bytes that also occur in some original (every such stretch is found: originals are
    indexed every `block` bytes and ADD bytes at every offset, so min_stretch >= 2 * block - 1 suffices)."""
    bloom = _Bloom(sum(len(d) // block for _, d in originals))
    for _, d in originals:
        for off in range(0, len(d) - block + 1, block):
            bloom.add(hash(d[off:off + block]))
    hits: list[tuple[int, int, int, int]] = []          # (variant id, run index, offset, hash)
    bm, mask = bloom.bm, bloom.mask
    for vid, vr in runs:
        for ri, (_t, data) in enumerate(vr):
            for k in range(0, len(data) - block + 1):
                h = hash(data[k:k + block])
                p = h & mask                                # inlined _Bloom.__contains__ (hot loop)
                if not bm[p >> 3] >> (p & 7) & 1:
                    continue
                p = (h >> 21) & mask
                if not bm[p >> 3] >> (p & 7) & 1:
                    continue
                p = (h >> 42) & mask
                if bm[p >> 3] >> (p & 7) & 1:
                    hits.append((vid, ri, k, h))
    if not hits:
        return {}
    want = {h for *_, h in hits}
    where: dict[int, list[tuple[int, int]]] = {}
    for oi, (_, d) in enumerate(originals):
        for off in range(0, len(d) - block + 1, block):
            h = hash(d[off:off + block])
            if h in want:
                lst = where.setdefault(h, [])
                if len(lst) < 8:
                    lst.append((oi, off))
    runs_by = {vid: vr for vid, vr in runs}
    res: dict = {}
    covered: dict = {}
    hits.sort()
    for vid, ri, k, h in hits:
        if k < covered.get((vid, ri), 0) or h not in where:
            continue
        data = runs_by[vid][ri][1]
        best = (0, 0, 0)
        for oi, off in where[h]:
            od = originals[oi][1]
            if od[off:off + block] != data[k:k + block]:
                continue
            f = kd._fwd(data, k, od, off, min(len(data) - k, len(od) - off))
            bk = kd._bwd(data, k, od, off, k)
            if f + bk > best[0]:
                best = (f + bk, bk, oi)
        if best[0] < min_stretch:
            continue
        ln, bk, oi = best
        start = max(k - bk, covered.get((vid, ri), 0))
        end = k - bk + ln
        covered[(vid, ri)] = end
        if _periodic(data[k - bk:end]):
            continue                                    # padding / fill patterns carry nothing of the original
        r = res.setdefault(vid, {"bytes": 0, "stretches": 0, "longest": 0, "by": {}})
        r["bytes"] += end - start
        r["stretches"] += 1
        r["longest"] = max(r["longest"], ln)
        lab = originals[oi][0]
        r["by"][lab] = r["by"].get(lab, 0) + end - start
    return res


def _index_original(originals: dict, rel: str, raw: bytes, key, members=None) -> None:
    """add an original to the ADD-scan index: its raw bytes, its unpacked form when it is wrapped, and the
    plain content of every compressed part nested in it; and its members to the member index"""
    label = f"{rel}@{sha1(raw)[:8]}"
    originals.setdefault(sha1(raw), (label, raw))
    u = raw
    try:
        w = kw.detect(raw, rel.rsplit("/", 1)[-1], key)
        if w.kind != "none":
            u = _unwrap_fast(raw, w, key)
            originals.setdefault(sha1(u), (label, u))
    except (kw.WrapError, ValueError, IndexError, OverflowError):
        pass
    for s in kn.walk(kn.find(u, rel)):
        originals.setdefault(sha1(s.plain), (label, s.plain))
    if members is not None:
        members.add(label, u)


def _unwrap_fast(raw: bytes, w: kw.Wrap, key) -> bytes:
    """kw.unwrap, with oead's Yaz0 decoder when it is there (same bytes, much faster)"""
    if w.kind == "yaz0":
        return kn.yaz0_plain(raw)
    return kw.unwrap(raw, w, key)


# ---------------------------------------------------------------- whole Nintendo members in ADD (fatal)
MEMBER_MIN = 64          # members shorter than this are not looked for
MEMBER_HEAD = 32


def leaves(data: bytes, depth: int = 0):
    """the innermost members of data: SARC/SA01 members and compressed parts are opened recursively"""
    if depth > 8:
        yield data
        return
    mem = kn._sarc_members(data) if data[:4] == b"SARC" else kn._sa01_members(data) if data[:4] == b"SA01" else None
    if data[:4] == b"FRES":                             # a model: each texture's image data is a member
        try:
            import texture                              # PIL; only needed here
            mem = [(nm, dpos, size) for nm, (_h, dpos, size) in texture.fres_textures(data).items()]
        except ImportError:                             # pragma: no cover
            mem = None
    if mem:
        for _n, o, s in mem:
            yield from leaves(data[o:o + s], depth + 1)
        return
    s = kn._whole(data, False, "")
    if s is not None:
        yield from leaves(s.plain, depth + 1)
        return
    yield data


class MemberIndex:
    """every innermost member (>= MEMBER_MIN bytes, not one short unit repeated) of the originals"""

    def __init__(self):
        self.by_head: dict[bytes, dict[int, tuple[str, str]]] = {}
        self.count = 0

    def add(self, label: str, data: bytes) -> None:
        for m in leaves(data):
            if len(m) < MEMBER_MIN or _periodic(m[:4096]) and _periodic(m):
                continue
            d = self.by_head.setdefault(m[:MEMBER_HEAD], {})
            if len(m) not in d:
                d[len(m)] = (sha1(m), label)
                self.count += 1

    def find_in(self, data: bytes):
        """yield (offset, length, label) of every indexed member that occurs in data"""
        get, n = self.by_head.get, len(data)
        for k in range(0, n - MEMBER_MIN + 1):
            d = get(data[k:k + MEMBER_HEAD])
            if d:
                for ln, (h, lab) in d.items():
                    if k + ln <= n and sha1(data[k:k + ln]) == h:
                        yield k, ln, lab


def embedded_streams(data: bytes):
    """plain content of zlib / Yaz0 / LH streams that start somewhere inside data (ADD bytes)"""
    for m in re.finditer(rb"\x78[\x01\x5e\x9c\xda]", data):
        d = zlib.decompressobj()
        try:
            plain = d.decompress(data[m.start():]) + d.flush()
        except zlib.error:
            continue
        if d.eof and len(plain) >= MEMBER_MIN:
            yield "zlib", m.start(), plain
    for m in re.finditer(rb"Yaz0", data):
        try:
            plain = kw.yaz0_decompress(data[m.start():])
        except (kw.WrapError, IndexError):
            continue
        if len(plain) >= MEMBER_MIN:
            yield "yaz0", m.start(), plain
    for m in re.finditer(rb"\x40", data):
        k = m.start()
        if not lh.looks_like(data[k:k + 2048]):
            continue
        try:
            plain = lh.decompress(data[k:])
        except (lh.LHError, IndexError, KeyError, ValueError):
            continue
        if len(plain) >= MEMBER_MIN:
            yield "lh", k, plain


def check_members(runs: list[tuple[int, list[tuple[int, bytes]]]], members: MemberIndex) -> dict:
    """-> {variant id: [(where, member length, original label)]} for whole original members in ADD data"""
    out: dict = {}
    for vid, vr in runs:
        for ri, (_t, data) in enumerate(vr):
            for k, ln, lab in members.find_in(data):
                out.setdefault(vid, []).append((f"ADD #{ri} +{k}", ln, lab))
            for kind, at, plain in embedded_streams(data):
                for k, ln, lab in members.find_in(plain):
                    out.setdefault(vid, []).append((f"ADD #{ri} +{at} {kind} stream +{k}", ln, lab))
    return out


# ---------------------------------------------------------------- build
@dataclass
class _Var:
    path: str
    root: int
    orig: bytes
    result: bytes
    wrap: kw.Wrap = None
    v: km.Variant = None
    diff: bytes = b""
    uo_len: int = 0
    st: dict = field(default_factory=dict)


def _pair(path: str, res_items: list, orig_items: list, n_res: int, n_orig: int, warn, allow_shared=False) -> list[tuple[int, bytes, bytes]]:
    """-> [(root index, original, result)] one per distinct original"""
    distinct = {sha1(b): b for _, b in res_items}
    out: dict[str, tuple[int, bytes, bytes]] = {}
    if len(distinct) == 1:
        r = next(iter(distinct.values()))
        for j, ob in orig_items:
            out.setdefault(sha1(ob), (j, ob, r))
        # fine when every original has its own (equal) result; otherwise the result was built from one of the
        # originals and would put that version's contents on a console with another one
        paired = n_res == n_orig and {i for i, _ in res_items} >= {j for j, _ in orig_items}
        if len(out) > 1 and not paired:
            msg = f"{path}: one result for {len(out)} different originals (it was built from one of them)"
            if not allow_shared:
                raise BuildError(msg + "; give a --result for each --orig, or --allow-shared-result if the "
                                       "originals are known to be interchangeable")
            warn(msg)
        return list(out.values())
    if n_res != n_orig:
        raise BuildError(f"{path}: the results differ between --result folders; give --result and --orig "
                         f"in pairs (same count, same order)")
    res_by = dict(res_items)
    origs_by = dict(orig_items)
    for i in res_by:
        if i not in origs_by:
            raise BuildError(f"{path}: result #{i + 1} has no original in --orig #{i + 1}")
    for j, ob in orig_items:
        if j not in res_by:
            raise BuildError(f"{path}: original in --orig #{j + 1} has no result in --result #{j + 1}")
        s = sha1(ob)
        if s in out and sha1(out[s][2]) != sha1(res_by[j]):
            raise BuildError(f"{path}: the same original gets different results (--result #{out[s][0] + 1} and #{j + 1})")
        out.setdefault(s, (j, ob, res_by[j]))
    return list(out.values())


def build(args) -> int:
    warnings: list[str] = []
    report: list[str] = []

    def warn(msg: str) -> None:
        warnings.append(msg)
        print("WARN", msg)

    out = Path(args.out)
    if out.exists() and any(out.iterdir()):
        if not args.force:
            raise BuildError(f"{out}: not empty (use --force to replace manifest.txt, build-report.txt and diffs/)")
        for name in ("manifest.txt", "build-report.txt"):
            (out / name).unlink(missing_ok=True)
        shutil.rmtree(out / "diffs", ignore_errors=True)

    key = kw.read_key_file(Path(args.bfttf_key_file)) if args.bfttf_key_file else None
    results = [result_files(Path(r)) for r in args.result]
    roots = [Root(Path(o)) for o in args.orig]
    prevs = [result_files(Path(p)) for p in args.prev_result]
    rules = ([] if args.no_default_refs else list(DEFAULT_REF_RULES)) + [parse_ref_rule(s) for s in args.ref_rule]
    paths = sorted(set().union(*results))
    print(f"{len(paths)} result files, originals in {', '.join(map(repr, roots))}")

    errors: list[str] = []
    variants: list[_Var] = []
    originals: dict[str, tuple[str, bytes]] = {}       # sha1 -> (label, bytes) for the ADD scan
    members = MemberIndex()                            # innermost members of every original (fatal check)
    carried_parts: list = []                           # (path, stream) changed nested parts we cannot rebuild
    unchanged = 0
    for path in paths:
        res_items = [(i, r[path].read_bytes()) for i, r in enumerate(results) if path in r]
        orig_items = []
        for j, root in enumerate(roots):
            p = root.find(path)
            if p is not None:
                orig_items.append((j, p.read_bytes()))
        if not orig_items:
            errors.append(f"{path}: no original in any --orig root (the package never carries whole files)")
            continue
        try:
            pairs = _pair(path, res_items, orig_items, len(results), len(roots), warn, args.allow_shared_result)
        except BuildError as e:
            errors.append(str(e))
            continue
        for j, ob, rb in pairs:
            if ob == rb:
                unchanged += 1
                _index_original(originals, path, ob, key, members)
                report.append(f"same    {path} ({sha1(ob)[:8]}): result equals the original, skipped")
                continue
            variants.append(_Var(path, j, ob, rb))

    for va in variants:
        name = va.path.rsplit("/", 1)[-1]
        try:
            w = kw.detect(va.orig, name, key)
            uo = _unwrap_fast(va.orig, w, key)
            try:
                ur = _unwrap_fast(va.result, w, key)
            except kw.WrapError as e:
                raise BuildError(f"{va.path}: the result is not {w.kind} like the original ({e})") from None
        except (kw.WrapError, BuildError) as e:
            errors.append(f"{va.path}: {e}" if isinstance(e, kw.WrapError) else str(e))
            continue
        if len(ur) > kd.MAX_U32:
            errors.append(f"{va.path}: result larger than 4 GiB - 1")
            continue
        va.wrap, va.uo_len = w, len(uo)
        olabel = f"{va.path}@{sha1(va.orig)[:8]}"
        originals.setdefault(sha1(uo), (olabel, uo))
        members.add(olabel, uo)
        if ur == uo:
            unchanged += 1
            report.append(f"same    {va.path} ({sha1(va.orig)[:8]}): same content, only the packing differs, skipped")
            va.v = None
            continue
        refs: list[tuple[str, bytes]] = []
        for g, rp in rules:
            if rp == va.path or any(rp == x for x, _ in refs) or not fnmatch.fnmatchcase(va.path, g):
                continue
            order = [va.root] + [j for j in range(len(roots)) if j != va.root]
            found = None
            for j in order:
                p = roots[j].find(rp)
                if p is not None:
                    found = p
                    if j != va.root:
                        warn(f"{va.path}: ref {rp} taken from --orig #{j + 1}, not the original's root")
                    break
            if found is None:
                warn(f"{va.path}: ref {rp} not found in any --orig root; building without it")
                continue
            rb = found.read_bytes()
            refs.append((rp, rb))
            originals.setdefault(sha1(rb), (f"{rp}@{sha1(rb)[:8]}", rb))
        sources = [uo] + [b for _, b in refs]
        # compressed parts nested in the file: a changed part that our encoder rebuilds exactly becomes a GROUP
        so, sr = kn.find(uo, va.path), kn.find(ur, va.path)
        for s in kn.walk(so):
            originals.setdefault(sha1(s.plain), (olabel, s.plain))
        opacked = {s.packed for s in kn.walk(so)}
        changed = [s for s in sr if s.packed not in opacked]

        def use_group(s, opacked=opacked):
            return s.packed not in opacked and s.exact

        inexact = [s for s in kn.walk(sr) if s.packed not in opacked and not s.exact]
        if w.warning and (not sr or inexact):
            warn(f"{va.path}: {w.warning}")      # an LH / .oma that KDF2 rebuilds needs no warning
        for s in inexact:
            carried_parts.append((va.path, s))
            warn(f"{va.path}: nested {s.kind} part {s.label or '?'} [{s.start}, {s.end}) changed but our encoder "
                 f"does not give the same bytes: carried as compressed bytes")
        if any(use_group(s) for s in changed):
            va.diff = kd.make_diff_nested(ur, sources, so, sr, use_group)
        else:
            va.diff = kd.make_diff(ur, sources)
        if kd.apply_diff(va.diff, sources) != ur:        # never ship a diff that does not round-trip
            errors.append(f"{va.path}: internal error, diff does not reproduce the result")
            continue
        va.st = kd.stats(va.diff)
        rs = sha1(ur)
        prev: set = set()
        for k, pr in enumerate(prevs):
            if va.path not in pr:
                continue
            try:
                pu = kw.unwrap(pr[va.path].read_bytes(), w, key)
            except kw.WrapError as e:
                warn(f"{va.path}: --prev-result #{k + 1} is not {w.kind} like the original ({e}); not listed")
                continue
            ps = sha1(pu)
            if ps not in (rs, sha1(uo)):
                prev.add(ps)
        va.v = km.Variant(orig_sha1=sha1(va.orig), orig_size=len(va.orig), wrap=w, unpacked_orig_sha1=sha1(uo),
                          result_sha1=rs, result_size=len(ur), diff="", diff_sha1="", packed_sha1=sha1(va.result),
                          refs=[(p, sha1(b)) for p, b in refs], prev_result_sha1=sorted(prev))
        va.orig = va.result = b""                     # keep memory down: only the diff is needed from here
    if errors:
        for e in errors:
            print("ERROR", e, file=sys.stderr)
        raise BuildError(f"{len(errors)} error(s); no package written")

    done = [va for va in variants if va.v is not None]
    done.sort(key=lambda va: (va.path, va.v.orig_sha1))
    gone = sorted({p for pr in prevs for p in pr} - set(paths))
    for p in gone:
        warn(f"{p}: in --prev-result but not in this version: the installer will leave the old patch there")

    # per-variant numbers and warnings
    for n, va in enumerate(done, 1):
        st = va.st
        tgt = st["target_size"] or 1
        nest = f" KDF2 groups {st['groups']} derived {st['derived']}" if st.get("groups") or st.get("derived") else ""
        report.append(f"variant {va.path} ({va.v.orig_sha1[:8]}, {va.wrap.text()}): target {st['target_size']} "
                      f"COPY {st['copy_bytes']} FILL {st['fill_bytes']} ADD {st['add_bytes']} "
                      f"({100 * st['add_bytes'] / tgt:.1f}%) diff {st['diff_size']}{nest}")
        if st["add_bytes"] >= ADD_WARN_RATIO * max(va.uo_len, 1):
            warn(f"{va.path} ({va.v.orig_sha1[:8]}): ADD {st['add_bytes']} bytes >= "
                 f"{int(ADD_WARN_RATIO * 100)}% of the original's unpacked size {va.uo_len}")
    runs = [(n, list(kd.add_runs(va.diff, SCAN_MIN_RUN))) for n, va in enumerate(done)]
    if any(r[1] for r in runs):
        # every other original of the titles this release touches (a result may embed bytes of a file the
        # release does not change); results are never indexed
        extra, big = 0, 0
        for prefix in sorted({"/".join(p.split("/")[:4]) for p in paths}):
            for root in roots:
                for rel, fp in root.title_files(prefix + "/x"):
                    if rel in paths:
                        continue
                    if fp.stat().st_size > SCAN_MAX_FILE:
                        big += 1
                        continue
                    n0 = len(originals)
                    _index_original(originals, rel, fp.read_bytes(), key, members)
                    extra += len(originals) > n0
        report.append(f"scan    ADD checked against {len(originals)} original(s) ({extra} other file(s) of the same "
                      f"titles{f', {big} larger than {SCAN_MAX_FILE >> 20} MiB not read' if big else ''})")
    found = scan_original_bytes([r for r in runs if r[1]], list(originals.values()))
    for n, va in enumerate(done):
        f = found.get(n)
        if f:
            by = ", ".join(f"{lab} {cnt}" for lab, cnt in sorted(f["by"].items(), key=lambda x: (-x[1], x[0]))[:3])
            warn(f"{va.path} ({va.v.orig_sha1[:8]}): ADD carries {f['bytes']} bytes in {f['stretches']} stretch(es) "
                 f"(longest {f['longest']}) that exist in Nintendo originals: {by}")

    # fatal: a whole Nintendo member in ADD data (inside groups too, and inside streams found in ADD bytes)
    fatal = []
    seen_diff: dict = {}                               # one diff shared by several variants is checked once
    uniq = []
    for vid, vr in runs:
        if vr and sha1(done[vid].diff) not in seen_diff:
            seen_diff[sha1(done[vid].diff)] = vid
            uniq.append((vid, vr))
    hits0 = check_members(uniq, members)
    hits = {vid: hits0.get(seen_diff.get(sha1(done[vid].diff)), []) for vid, _ in runs}
    report.append(f"members ADD checked against {members.count} innermost member(s) of the originals")
    for n, va in enumerate(done):
        for where, ln, lab in hits.get(n, []):
            fatal.append(f"{va.path} ({va.v.orig_sha1[:8]}): ADD carries a whole Nintendo member ({ln} bytes, "
                         f"{lab}) at {where}")
    for path, s in carried_parts:                     # carried compressed: its plain content must hold nothing of theirs
        for k, ln, lab in members.find_in(s.plain):
            fatal.append(f"{path}: nested {s.kind} part {s.label} (carried compressed) holds a whole Nintendo member "
                         f"({ln} bytes, {lab}) at +{k}")
    for f in fatal:
        report.append("FATAL " + f)
        print("FATAL", f, file=sys.stderr)

    summary = (f"{len({va.path for va in done})} files, {len(done)} variants, {unchanged} unchanged skipped, "
               f"diffs {sum(len(d) for d in {va.diff for va in done})} bytes, ADD {sum(va.st['add_bytes'] for va in done)} bytes, "
               f"{len(warnings)} warning(s)")
    out.mkdir(parents=True, exist_ok=True)
    text = ["# kpkg build report", summary, ""] + report + [""] + [f"WARN {w}" for w in warnings]
    (out / "build-report.txt").write_text("\n".join(text) + "\n", encoding="utf-8", newline="\n")
    if fatal:
        raise BuildError(f"{len(fatal)} whole Nintendo member(s) in ADD data; no package written "
                         f"(see {out / 'build-report.txt'})")
    if warnings and args.strict:
        raise BuildError(f"--strict: {len(warnings)} warning(s); no package written (see {out / 'build-report.txt'})")

    files: dict[str, km.FileEntry] = {}
    (out / "diffs").mkdir(exist_ok=True)
    width = max(4, len(str(len(done))))
    shared: dict[str, str] = {}                        # the same file sits in several titles: keep one diff
    for n, va in enumerate(done, 1):
        h = sha1(va.diff)
        if h not in shared:
            shared[h] = f"diffs/{n:0{width}d}.kdf"
            (out / shared[h]).write_bytes(va.diff)
        va.v.diff, va.v.diff_sha1 = shared[h], h
        files.setdefault(va.path, km.FileEntry(va.path)).variants.append(va.v)
    m = km.Manifest(args.package, args.version, args.created or datetime.date.today().isoformat(),
                    list(args.prev_version), [files[p] for p in sorted(files, key=lambda p: (p != FONT_PATH, p))],
                    2 if any(va.diff[:4] == kd.MAGIC2 for va in done) else 1)
    text = km.write(m)
    km.parse(text)                                     # what we write must read back
    (out / "manifest.txt").write_text(text, encoding="utf-8", newline="\n")
    print(summary)
    print(f"-> {out / 'manifest.txt'}")
    return 0


# ---------------------------------------------------------------- verify / info
def load_package(pkg: Path) -> km.Manifest:
    p = Path(pkg) / "manifest.txt"
    if not p.is_file():
        raise BuildError(f"{p}: missing")
    try:
        return km.parse(p.read_bytes())
    except km.ManifestError as e:
        raise BuildError(f"{p}: {e}") from None


def verify(args) -> int:
    pkg = Path(args.pkg)
    m = load_package(pkg)
    roots = [Root(Path(o)) for o in args.orig]
    key = kw.read_key_file(Path(args.bfttf_key_file)) if args.bfttf_key_file else None
    results = [result_files(Path(r)) for r in args.result]
    fails: list[str] = []
    ok = missing = 0
    used: set = set()

    def fail(msg):
        fails.append(msg)
        print("FAIL", msg)

    def find_sha(path: str, want: str) -> bytes | None:
        for root in roots:
            p = root.find(path)
            if p is not None:
                b = p.read_bytes()
                if sha1(b) == want:
                    return b
        return None

    for f in m.files:
        for v in f.variants:
            tag = f"{f.path} ({v.orig_sha1[:8]})"
            dp = pkg / v.diff
            used.add(v.diff)
            if not dp.is_file():
                fail(f"{tag}: {v.diff} missing")
                continue
            diff = dp.read_bytes()
            if sha1(diff) != v.diff_sha1:
                fail(f"{tag}: {v.diff} sha1 differs from diff-sha1")
                continue
            try:
                t_size, n_src, _ = kd.parse_header(diff)
            except kd.KdfError as e:
                fail(f"{tag}: {e}")
                continue
            if t_size != v.result_size or n_src != 1 + len(v.refs) or diff[-20:].hex() != v.result_sha1:
                fail(f"{tag}: diff header/sha1 disagrees with the manifest (size, source count or result sha1)")
                continue
            orig = find_sha(f.path, v.orig_sha1)
            if orig is None:
                missing += 1
                print(f"skip    {tag}: original not in the --orig roots")
                continue
            if len(orig) != v.orig_size:
                fail(f"{tag}: orig-size {v.orig_size} != {len(orig)}")
                continue
            try:
                uo = _unwrap_fast(orig, v.wrap, key)
            except kw.WrapError as e:
                fail(f"{tag}: unwrap {v.wrap.text()}: {e}")
                continue
            if sha1(uo) != v.unpacked_orig_sha1:
                fail(f"{tag}: unpacked original sha1 differs")
                continue
            srcs = [uo]
            for rp, rs in v.refs:
                rb = find_sha(rp, rs)
                if rb is None:
                    break
                srcs.append(rb)
            if len(srcs) != 1 + len(v.refs):
                fail(f"{tag}: ref {rp} with sha1 {rs[:8]} not in the --orig roots")
                continue
            try:
                res = kd.apply_diff(diff, srcs)
            except kd.KdfError as e:
                fail(f"{tag}: apply: {e}")
                continue
            if sha1(res) != v.result_sha1 or len(res) != v.result_size:
                fail(f"{tag}: result sha1/size differs from the manifest")
                continue
            if args.rewrap:
                try:
                    again = kw.unwrap(kw.rewrap(res, v.wrap, key), v.wrap, key)
                except kw.WrapError as e:
                    fail(f"{tag}: rewrap: {e}")
                    continue
                if again != res:
                    fail(f"{tag}: rewrap + unwrap does not give the result back")
                    continue
            ok += 1
            print(f"ok      {tag}")
        for i, r in enumerate(results):
            if f.path not in r:
                continue
            raw = r[f.path].read_bytes()
            good = False
            for v in f.variants:
                try:
                    if sha1(_unwrap_fast(raw, v.wrap, key)) == v.result_sha1:
                        good = True
                        break
                except kw.WrapError:
                    pass
            if not good:
                fail(f"{f.path}: --result #{i + 1} is not the result of any variant")
    extra = sorted(p.relative_to(pkg).as_posix() for p in (pkg / "diffs").glob("*") if p.is_file()) \
        if (pkg / "diffs").is_dir() else []
    for e in extra:
        if e not in used:
            print(f"note    {e} is not listed in the manifest")
    print(f"{ok} ok, {missing} without original, {len(fails)} failed")
    if args.require_all and missing:
        return 1
    return 1 if fails else 0


def info(args) -> int:
    pkg = Path(args.pkg)
    m = load_package(pkg)
    nv = sum(len(f.variants) for f in m.files)
    kinds: dict = {}
    dsize = rsize = 0
    seen: set = set()
    for f in m.files:
        for v in f.variants:
            kinds[v.wrap.kind] = kinds.get(v.wrap.kind, 0) + 1
            p = pkg / v.diff
            dsize += p.stat().st_size if p.is_file() and v.diff not in seen else 0
            seen.add(v.diff)
            rsize += v.result_size
    print(f"package {m.package} {m.version}" + (f" (created {m.created})" if m.created else ""))
    if m.prev_versions:
        print("updates from", ", ".join(m.prev_versions))
    print(f"{len(m.files)} files, {nv} variants; wrap " + ", ".join(f"{k} {n}" for k, n in sorted(kinds.items())))
    print(f"diffs {dsize} bytes for {rsize} bytes of unpacked results")
    if args.files:
        for f in m.files:
            for v in f.variants:
                refs = f" refs {len(v.refs)}" if v.refs else ""
                prev = f" prev {len(v.prev_result_sha1)}" if v.prev_result_sha1 else ""
                print(f"  {f.path}  {v.orig_sha1[:8]} {v.wrap.text()} -> {v.result_size}{refs}{prev}  {v.diff}")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("--result", action="append", required=True, help="build_release.py output storage_mlc (repeatable)")
    b.add_argument("--orig", action="append", required=True, help="original files root (repeatable)")
    b.add_argument("--out", required=True)
    b.add_argument("--version", required=True)
    b.add_argument("--prev-version", action="append", default=[])
    b.add_argument("--prev-result", action="append", default=[], help="older version's output storage_mlc (repeatable)")
    b.add_argument("--package", default="korean-patch-wiiu")
    b.add_argument("--created", help="date for the manifest (default: today)")
    b.add_argument("--bfttf-key-file", help="8 hex digits; read only, never written to the package")
    b.add_argument("--ref-rule", action="append", default=[], help='"<result path glob>=<ref path>" (repeatable)')
    b.add_argument("--no-default-refs", action="store_true", help="drop the built-in CafeStd.ttf <- CafeKr.ttf rule")
    b.add_argument("--allow-shared-result", action="store_true",
                   help="accept one result for different originals (normally an error: it was built from one of them)")
    b.add_argument("--strict", action="store_true", help="warnings are fatal")
    b.add_argument("--force", action="store_true", help="replace an existing package in --out")
    v = sub.add_parser("verify")
    v.add_argument("--pkg", required=True)
    v.add_argument("--orig", action="append", required=True)
    v.add_argument("--result", action="append", default=[])
    v.add_argument("--bfttf-key-file")
    v.add_argument("--rewrap", action="store_true", help="also rewrap each result and unwrap it again (slow for big Yaz0)")
    v.add_argument("--require-all", action="store_true", help="fail when some variant has no original in the roots")
    i = sub.add_parser("info")
    i.add_argument("--pkg", required=True)
    i.add_argument("--files", action="store_true")
    a = ap.parse_args(argv)
    try:
        return {"build": build, "verify": verify, "info": info}[a.cmd](a)
    except (BuildError, kw.WrapError, km.ManifestError) as e:
        print("error:", e, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")      # redirected or in Git Bash, a Korean Windows writes cp949 (no ｢ ｣ or long dash)
    sys.exit(main())
