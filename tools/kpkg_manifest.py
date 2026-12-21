"""KOPATCH 1 manifest.txt: strict reader and writer (docs/package-format.md, "manifest.txt").

Reference parser for the PC side (used by `kpkg.py verify` and the tests); the C engine has its own.
Rules: UTF-8, LF (CR ignored), `key value...` separated by blanks, blank lines and lines starting with
`#` ignored, first line `KOPATCH 1`, unknown keys ignored, a known key with a bad value is an error.
"""
from __future__ import annotations

import re
from dataclasses import dataclass, field

import kpkg_wrap as kw

_HEX40 = re.compile(r"[0-9a-fA-F]{40}\Z")
_HEX8 = re.compile(r"[0-9a-f]{8}\Z")
_DEC = re.compile(r"[0-9]+\Z")
_TOKEN_OK = re.compile(r"[\x21-\x7e]+\Z")       # printable ASCII, no blank
_SPLIT = re.compile(r"[ \t]+")                   # only space and tab separate tokens


class ManifestError(ValueError):
    pass


@dataclass
class Variant:
    orig_sha1: str
    orig_size: int
    wrap: kw.Wrap
    unpacked_orig_sha1: str
    result_sha1: str
    result_size: int
    diff: str
    diff_sha1: str
    packed_sha1: str | None = None
    refs: list[tuple[str, str]] = field(default_factory=list)      # (path, sha1)
    prev_result_sha1: list[str] = field(default_factory=list)


@dataclass
class FileEntry:
    path: str
    variants: list[Variant] = field(default_factory=list)


@dataclass
class Manifest:
    package: str
    version: str
    created: str | None = None
    prev_versions: list[str] = field(default_factory=list)
    files: list[FileEntry] = field(default_factory=list)
    format: int = 1            # 2 when some diff is KDF2 (the manifest itself is the same)


# ---------------------------------------------------------------- checks
def check_rel_path(p: str) -> str | None:
    """None if p is a safe relative path (no absolute, '..', '.', empty part, backslash, colon, blank)"""
    if not p or not _TOKEN_OK.match(p) or "\\" in p or ":" in p:
        return "empty, not printable ASCII, blank, backslash or colon"
    if p.startswith(("/", "#")) or p.endswith("/"):
        return "absolute or ends with /"
    if any(part in ("", ".", "..") for part in p.split("/")):
        return "empty, '.' or '..' component"
    if p.endswith((".kptmp", ".kpold")):
        return "reserved suffix .kptmp/.kpold (installer temp files)"
    return None


def check_mlc_path(p: str) -> str | None:
    """None if p is a valid `file`/`ref` path: sys|usr/title/<8 lowercase hex>/<8 lowercase hex>/<rest>"""
    bad = check_rel_path(p)
    if bad:
        return bad
    parts = p.split("/")
    if len(parts) < 5 or parts[0] not in ("sys", "usr") or parts[1] != "title":
        return "not sys/title/<hi>/<lo>/..."
    if not (_HEX8.match(parts[2]) and _HEX8.match(parts[3])):
        return "title folders must be 8 lowercase hex digits"
    return None


def _sha(v: str, ln: int) -> str:
    if not _HEX40.match(v):
        raise ManifestError(f"line {ln}: {v!r} is not a 40-digit hex sha1")
    return v.lower()


def _int(v: str, ln: int, top: int) -> int:
    if not _DEC.match(v) or int(v) > top:
        raise ManifestError(f"line {ln}: {v!r} is not a decimal number <= {top}")
    return int(v)


# ---------------------------------------------------------------- parse
_VARIANT_ONE = {"orig-sha1", "orig-size", "wrap", "unpacked-orig-sha1", "result-sha1", "result-size",
                "packed-sha1", "diff", "diff-sha1"}
_VARIANT_REQ = _VARIANT_ONE - {"packed-sha1"}
_VARIANT_KEYS = _VARIANT_ONE | {"ref", "prev-result-sha1", "end"}
_TOP_ONE = {"package", "version", "created"}
_COUNT = re.compile(r"[0-9]{1,10}\Z")


def parse(data: bytes | str) -> Manifest:
    if isinstance(data, bytes):
        try:
            data = data.decode("utf-8")
        except UnicodeDecodeError as e:
            raise ManifestError(f"not UTF-8: {e}") from None
    lines = data.replace("\r", "").split("\n")
    top: dict = {}
    prev_versions: list[str] = []
    files: list[FileEntry] = []
    seen_paths: set = set()
    cur: FileEntry | None = None
    var: dict | None = None
    started = False
    fmt = 1
    total: tuple | None = None
    eof = False
    for ln, line in enumerate(lines, 1):
        tok = [t for t in _SPLIT.split(line) if t]
        for k, t in enumerate(tok):          # a token starting with '#' begins a comment (see 빌더 메모)
            if t.startswith("#"):
                del tok[k:]
                break
        if not tok:
            continue
        if eof:
            raise ManifestError(f"line {ln}: text after 'eof'")
        if not started:
            if tok not in (["KOPATCH", "1"], ["KOPATCH", "2"]):
                raise ManifestError(f"line {ln}: first line must be 'KOPATCH 1' or 'KOPATCH 2'")
            fmt = int(tok[1])
            started = True
            continue
        key, vals = tok[0], tok[1:]
        if var is not None:
            if key not in _VARIANT_KEYS:
                if key in ("file", "variant") or key in _TOP_ONE or key == "prev-version":
                    raise ManifestError(f"line {ln}: '{key}' inside a variant (missing 'end')")
                continue                                  # unknown key: ignored
            if key == "end":
                if vals:
                    raise ManifestError(f"line {ln}: 'end' takes no value")
                missing = _VARIANT_REQ - var.keys()
                if missing:
                    raise ManifestError(f"line {ln}: variant without {', '.join(sorted(missing))}")
                v = Variant(var["orig-sha1"], var["orig-size"], var["wrap"], var["unpacked-orig-sha1"],
                            var["result-sha1"], var["result-size"], var["diff"], var["diff-sha1"],
                            var.get("packed-sha1"), var["refs"], var["prev"])
                if any(o.orig_sha1 == v.orig_sha1 for o in cur.variants):
                    raise ManifestError(f"line {ln}: two variants of {cur.path} with orig-sha1 {v.orig_sha1}")
                cur.variants.append(v)
                var = None
                continue
            if key == "wrap":
                if "wrap" in var:
                    raise ManifestError(f"line {ln}: duplicate 'wrap'")
                try:
                    var["wrap"] = kw.parse_wrap(vals)
                except kw.WrapError as e:
                    raise ManifestError(f"line {ln}: {e}") from None
                continue
            if key == "ref":
                if len(vals) != 2:
                    raise ManifestError(f"line {ln}: 'ref <path> <sha1>'")
                bad = check_mlc_path(vals[0])
                if bad:
                    raise ManifestError(f"line {ln}: bad ref path {vals[0]!r}: {bad}")
                var["refs"].append((vals[0], _sha(vals[1], ln)))
                continue
            if len(vals) != 1:
                raise ManifestError(f"line {ln}: '{key}' takes exactly one value")
            v = vals[0]
            if key == "prev-result-sha1":
                var["prev"].append(_sha(v, ln))
                continue
            if key in var:
                raise ManifestError(f"line {ln}: duplicate '{key}'")
            if key in ("orig-sha1", "unpacked-orig-sha1", "result-sha1", "packed-sha1", "diff-sha1"):
                var[key] = _sha(v, ln)
            elif key == "orig-size":
                var[key] = _int(v, ln, (1 << 64) - 1)
            elif key == "result-size":
                var[key] = _int(v, ln, 0xFFFFFFFF)
            elif key == "diff":
                bad = check_rel_path(v)
                if bad:
                    raise ManifestError(f"line {ln}: bad diff path {v!r}: {bad}")
                var[key] = v
            continue
        if key == "variant":
            if vals:
                raise ManifestError(f"line {ln}: 'variant' takes no value")
            if cur is None:
                raise ManifestError(f"line {ln}: 'variant' before any 'file'")
            var = {"refs": [], "prev": []}
            continue
        if key == "end" or key in _VARIANT_KEYS:
            raise ManifestError(f"line {ln}: '{key}' outside a variant")
        if key == "file":
            if len(vals) != 1:
                raise ManifestError(f"line {ln}: 'file' takes exactly one path")
            bad = check_mlc_path(vals[0])
            if bad:
                raise ManifestError(f"line {ln}: bad file path {vals[0]!r}: {bad}")
            if vals[0] in seen_paths:
                raise ManifestError(f"line {ln}: file {vals[0]} listed twice")
            if cur is not None and not cur.variants:
                raise ManifestError(f"line {ln}: file {cur.path} has no variant")
            seen_paths.add(vals[0])
            cur = FileEntry(vals[0])
            files.append(cur)
            continue
        if key in _TOP_ONE or key == "prev-version":
            if len(vals) != 1:
                raise ManifestError(f"line {ln}: '{key}' takes exactly one value")
            if key == "prev-version":
                prev_versions.append(vals[0])
            elif key in top:
                raise ManifestError(f"line {ln}: duplicate '{key}'")
            else:
                top[key] = vals[0]
            continue
        if key == "total":
            if total is not None:
                raise ManifestError(f"line {ln}: duplicate 'total'")
            if len(vals) != 2 or not all(_COUNT.match(v) for v in vals):
                raise ManifestError(f"line {ln}: 'total <files> <variants>'")
            total = (int(vals[0]), int(vals[1]))
        elif key == "eof":
            if vals:
                raise ManifestError(f"line {ln}: 'eof' takes no value")
            eof = True
        # unknown key: ignored
    if not started:
        raise ManifestError("empty manifest (no 'KOPATCH 1')")
    if var is not None:
        raise ManifestError("missing 'end' at the end of the manifest")
    if cur is not None and not cur.variants:
        raise ManifestError(f"file {cur.path} has no variant")
    # packages from before 'total'/'eof' have neither and are read as before
    if (total is not None) != eof:
        raise ManifestError("'eof' without 'total'" if eof else "manifest is cut short ('eof' missing)")
    if total is not None and total != (len(files), sum(len(f.variants) for f in files)):
        raise ManifestError(f"manifest is incomplete: {len(files)} of {total[0]} files")
    for k in ("package", "version"):
        if k not in top:
            raise ManifestError(f"missing '{k}'")
    return Manifest(top["package"], top["version"], top.get("created"), prev_versions, files, fmt)


# ---------------------------------------------------------------- write
def _tok(v: str, what: str) -> str:
    if not _TOKEN_OK.match(v) or v.startswith("#"):
        raise ManifestError(f"{what} {v!r} cannot be written (empty, not printable ASCII, blank or '#')")
    return v


def write(m: Manifest) -> str:
    """manifest text exactly as given (callers sort); every value is checked like parse() would"""
    if m.format not in (1, 2):
        raise ManifestError(f"format {m.format}: only KOPATCH 1 and 2 exist")
    out = [f"KOPATCH {m.format}", f"total {len(m.files)} {sum(len(f.variants) for f in m.files)}", f"package {_tok(m.package, 'package')}", f"version {_tok(m.version, 'version')}"]
    out += [f"prev-version {_tok(p, 'prev-version')}" for p in m.prev_versions]
    if m.created:
        out.append(f"created {_tok(m.created, 'created')}")
    seen = set()
    for f in m.files:
        bad = check_mlc_path(f.path)
        if bad or f.path in seen or not f.variants:
            raise ManifestError(f"cannot write file {f.path!r}: {bad or 'duplicate or no variant'}")
        seen.add(f.path)
        out += ["", f"file {f.path}"]
        origs = set()
        for v in f.variants:
            if v.orig_sha1 in origs:
                raise ManifestError(f"{f.path}: two variants with orig-sha1 {v.orig_sha1}")
            origs.add(v.orig_sha1)
            if check_rel_path(v.diff):
                raise ManifestError(f"bad diff path {v.diff!r}")
            if not 0 <= v.result_size <= 0xFFFFFFFF:
                raise ManifestError(f"{f.path}: result-size {v.result_size} > 0xFFFFFFFF")
            for s in (v.orig_sha1, v.unpacked_orig_sha1, v.result_sha1, v.diff_sha1, v.packed_sha1,
                      *[r[1] for r in v.refs], *v.prev_result_sha1):
                if s is not None and not _HEX40.match(s):
                    raise ManifestError(f"{f.path}: bad sha1 {s!r}")
            out += ["variant", f"orig-sha1 {v.orig_sha1.lower()}", f"orig-size {v.orig_size}", f"wrap {v.wrap.text()}",
                    f"unpacked-orig-sha1 {v.unpacked_orig_sha1.lower()}", f"result-sha1 {v.result_sha1.lower()}",
                    f"result-size {v.result_size}"]
            if v.packed_sha1:
                out.append(f"packed-sha1 {v.packed_sha1.lower()}")
            out += [f"diff {v.diff}", f"diff-sha1 {v.diff_sha1.lower()}"]
            for rp, rs in v.refs:
                if check_mlc_path(rp):
                    raise ManifestError(f"bad ref path {rp!r}")
                out.append(f"ref {rp} {rs.lower()}")
            out += [f"prev-result-sha1 {s.lower()}" for s in v.prev_result_sha1]
            out.append("end")
    return "\n".join([*out, "", "eof"]) + "\n"
