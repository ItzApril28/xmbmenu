#!/usr/bin/env python3
"""
All-in-one PSP EBOOT.PBP -> Geometry Dash Geode PSP XMB asset pipeline.

Zero-argument usage (from your mod project folder):
    python -u extract_eboot.py

What it automates:
  1. Auto-extracts any tool .zip (and .7z via 7-Zip if installed) from tools/ or Downloads/.
  2. Reads mod.json to target <GD>/geode/config/<mod-id>/psp_xmb automatically.
  3. Reuses existing DATA/F0 or DATA.PSAR, or unpacks EBOOT.PBP + runs pspdecrypt.exe.
  4. Splits all 12 concatenated monthly BMPs inside 01-12.bmp into theme/01-12.png
     and theme/months/01.png..12.png, and prints any 01-12 references found in src/.
  5. Copies ltn0.pgf and all .rco files into psp_xmb/.
  6. Dumps .rco archives with rcomage.exe (when present).
  7. Converts .gim -> .png (gimconv.exe, or built-in pure-Python GIM decoder).
  8. Converts .vag -> .wav (vgmstream-cli.exe, or built-in pure-Python VAG ADPCM decoder)
     and SND0.AT3 -> .wav (when vgmstream-cli.exe is present).
  9. Auto-fills unambiguous starter files in icons/ and sfx/ (without overwriting existing ones)
     and writes converted/asset_list.txt with dimensions and durations.
"""

from __future__ import annotations

import argparse
import array
import json
import os
import re
import shlex
import shutil
import struct
import subprocess
import sys
import wave
import zipfile
import zlib
from pathlib import Path

PBP_MAGIC = b"\x00PBP"
PSAR_MAGIC = b"PSAR"
PSF_MAGIC = b"\x00PSF"
GIM_MAGIC_PREFIX = b"MIG.00.1PSP"
VAG_MAGIC = b"VAGp"

PBP_ENTRIES = (
    "PARAM.SFO",
    "ICON0.PNG",
    "ICON1.PMF",
    "PIC0.PNG",
    "PIC1.PNG",
    "SND0.AT3",
    "DATA.PSP",
    "DATA.PSAR",
)
COPY_CHUNK_SIZE = 1024 * 1024

DEFAULT_GD_CONFIG_ROOT = Path(
    r"C:\Program Files (x86)\Steam\steamapps\common\Geometry Dash\geode\config"
)

VAG_FILTERS = (
    (0.0, 0.0),
    (60.0 / 64.0, 0.0),
    (115.0 / 64.0, -52.0 / 64.0),
    (98.0 / 64.0, -55.0 / 64.0),
    (122.0 / 64.0, -60.0 / 64.0),
)

TOOL_KEYWORDS = ("pspdecrypt", "rcomage", "vgmstream", "gimconv")

SFX_RULES: list[tuple[str, re.Pattern[str]]] = [
    ("move.wav", re.compile(r"cursor|move|focus|hover|scroll|tick", re.I)),
    ("confirm.wav", re.compile(r"decide|confirm|enter|accept|snd_ok|_ok\b", re.I)),
    ("cancel.wav", re.compile(r"cancel|back|return|close", re.I)),
    ("option.wav", re.compile(r"option|sub_?menu|context|toggle|menu|select", re.I)),
]

ICON_RULES: list[tuple[str, re.Pattern[str]]] = [
    ("play.png", re.compile(r"(?:^|[^a-z])(game|play)(?:[^a-z]|$)", re.I)),
    ("profile.png", re.compile(r"friend|profile|user|account|network|psn", re.I)),
    ("theme.png", re.compile(r"theme|photo|colou?r|wallpaper|pic", re.I)),
    ("system.png", re.compile(r"settings?|sysconf|system|config", re.I)),
]


# ---------------------------------------------------------------------------
# Tool discovery & automatic archive unpacking
# ---------------------------------------------------------------------------


def find_7zip() -> Path | None:
    found = shutil.which("7z") or shutil.which("7z.exe")
    if found:
        return Path(found).resolve()
    for candidate in (
        Path(r"C:\Program Files\7-Zip\7z.exe"),
        Path(r"C:\Program Files (x86)\7-Zip\7z.exe"),
    ):
        if candidate.is_file():
            return candidate
    return None


def find_tool(name: str, tools_dir: Path | None) -> Path | None:
    candidates = [name]
    if not name.lower().endswith(".exe"):
        candidates.append(f"{name}.exe")
    lower_set = {c.lower() for c in candidates}

    if tools_dir and tools_dir.is_dir():
        for cand in candidates:
            direct = tools_dir / cand
            if direct.is_file():
                return direct.resolve()
        for item in tools_dir.rglob("*"):
            if item.is_file() and item.name.lower() in lower_set:
                return item.resolve()

    for cand in candidates:
        found = shutil.which(cand)
        if found:
            return Path(found).resolve()
    return None


def _safe_extract_zip(archive: Path, dest: Path) -> None:
    dest_resolved = dest.resolve()
    dest.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive, "r") as zf:
        for member in zf.infolist():
            target = (dest / member.filename).resolve()
            if not str(target).startswith(str(dest_resolved) + os.sep) and target != dest_resolved:
                continue
            zf.extract(member, dest)


def auto_extract_tool_archives(tools_dir: Path, scan_downloads: bool = True) -> None:
    tools_dir.mkdir(parents=True, exist_ok=True)
    missing = [
        kw
        for kw, exe_name in (
            ("pspdecrypt", "pspdecrypt"),
            ("rcomage", "rcomage"),
            ("vgmstream", "vgmstream-cli"),
            ("gimconv", "gimconv"),
        )
        if find_tool(exe_name, tools_dir) is None
    ]
    if not missing:
        return

    search_dirs = [tools_dir]
    if scan_downloads:
        dl = Path.home() / "Downloads"
        if dl.is_dir():
            search_dirs.append(dl)

    seven_zip = find_7zip()
    for sdir in search_dirs:
        for item in sorted(sdir.iterdir()):
            if not item.is_file():
                continue
            ext = item.suffix.lower()
            if ext not in (".zip", ".7z"):
                continue
            low = item.name.lower()
            matched_kw = next((kw for kw in missing if kw in low), None)
            if not matched_kw:
                continue

            dest = tools_dir / item.stem
            if dest.is_dir() and any(dest.rglob("*.exe")):
                continue

            if ext == ".zip":
                print(f"  [Tools] Auto-extracting {item.name} -> {dest}")
                try:
                    _safe_extract_zip(item, dest)
                except Exception as exc:
                    print(f"  [Warn] Failed to unzip {item.name}: {exc}")
            elif ext == ".7z":
                if seven_zip:
                    print(f"  [Tools] Auto-extracting {item.name} via 7-Zip -> {dest}")
                    dest.mkdir(parents=True, exist_ok=True)
                    proc = subprocess.run(
                        [str(seven_zip), "x", str(item), f"-o{dest}", "-y"],
                        capture_output=True,
                        text=True,
                        check=False,
                    )
                    if proc.returncode != 0:
                        print(f"  [Warn] 7-Zip exited with {proc.returncode} for {item.name}")
                else:
                    print(
                        f"  [Info] Found {item}, but 7-Zip is not installed. "
                        f"Extract it manually into: {tools_dir}"
                    )


def build_command(exe: Path, template: str, mapping: dict[str, str]) -> list[str]:
    raw_tokens = shlex.split(template, posix=True)
    tokens: list[str] = []
    for tok in raw_tokens:
        for key, value in mapping.items():
            tok = tok.replace("{" + key + "}", value)
        tokens.append(tok)
    return [str(exe), *tokens]


# ---------------------------------------------------------------------------
# Mod ID & destination detection
# ---------------------------------------------------------------------------


def read_mod_id(project_dir: Path) -> str | None:
    mod_json = project_dir / "mod.json"
    if not mod_json.is_file():
        return None
    try:
        data = json.loads(mod_json.read_text(encoding="utf-8-sig"))
        mod_id = data.get("id")
        return str(mod_id).strip() if mod_id else None
    except Exception:
        return None


def resolve_xmb_dir(
    project_dir: Path,
    explicit_xmb_dir: Path | None,
    work_dir: Path,
) -> Path:
    mod_id = read_mod_id(project_dir)
    if explicit_xmb_dir is not None:
        target = explicit_xmb_dir.expanduser().resolve()
        if mod_id and mod_id.lower() not in str(target).lower():
            print(
                f"[Warn] mod.json id is '{mod_id}', but --xmb-dir is:\n"
                f"       {target}\n"
                "       Geometry Dash only loads assets from geode/config/<mod-id>/psp_xmb/."
            )
    elif mod_id and DEFAULT_GD_CONFIG_ROOT.is_dir():
        target = DEFAULT_GD_CONFIG_ROOT / mod_id / "psp_xmb"
        old_dir = DEFAULT_GD_CONFIG_ROOT / "itzapril28.psp-xmb-menu" / "psp_xmb"
        if mod_id != "itzapril28.psp-xmb-menu" and old_dir.is_dir():
            print(
                f"[Info] Using mod.json id '{mod_id}' -> {target}\n"
                f"       (Older folder exists at: {old_dir})"
            )
    else:
        target = work_dir / "psp_xmb_staging"
        print(f"[Info] Could not auto-detect GD config dir; staging into: {target}")

    fallback = work_dir / "psp_xmb_staging"
    try:
        target.mkdir(parents=True, exist_ok=True)
        probe = target / ".write_probe"
        probe.write_bytes(b"")
        probe.unlink(missing_ok=True)
        return target
    except OSError as exc:
        print(
            f"[Warn] Cannot write to {target} ({exc}).\n"
            f"       Staging into fallback instead: {fallback}",
            file=sys.stderr,
        )
        fallback.mkdir(parents=True, exist_ok=True)
        return fallback


def print_src_theme_hints(project_dir: Path) -> None:
    src_dir = project_dir / "src"
    if not src_dir.is_dir():
        return
    hits: list[str] = []
    for path in sorted(src_dir.rglob("*")):
        if not path.is_file() or path.suffix.lower() not in (".cpp", ".hpp", ".h", ".c"):
            continue
        try:
            lines = path.read_text(encoding="utf-8", errors="ignore").splitlines()
        except OSError:
            continue
        for idx, line in enumerate(lines, 1):
            if "01-12" in line:
                hits.append(f"    {path.relative_to(project_dir)}:{idx}: {line.strip()}")
                if len(hits) >= 6:
                    break
        if len(hits) >= 6:
            break
    if hits:
        print("  [Hint] Found '01-12' references in src/:")
        for h in hits:
            print(h)


# ---------------------------------------------------------------------------
# PBP / PSAR detection & unpacking
# ---------------------------------------------------------------------------


def detect_input_type(path: Path) -> str:
    if path.is_dir():
        return "dir"
    try:
        with path.open("rb") as f:
            magic = f.read(4)
    except OSError as exc:
        print(f"Error: could not read {path}: {exc}", file=sys.stderr)
        return "unknown"

    if magic == PBP_MAGIC:
        return "pbp"
    if magic == PSAR_MAGIC:
        return "psar"
    if path.suffix.lower() == ".pbp":
        return "pbp"
    if path.suffix.lower() == ".psar":
        return "psar"
    return "unknown"


def parse_param_sfo(sfo_path: Path) -> dict[str, str | int]:
    try:
        data = sfo_path.read_bytes()
    except OSError:
        return {}
    if len(data) < 20:
        return {}
    magic, _version, key_start, data_start, entry_count = struct.unpack_from("<4sIIII", data, 0)
    if magic != PSF_MAGIC:
        return {}

    result: dict[str, str | int] = {}
    for i in range(entry_count):
        off = 20 + i * 16
        if off + 16 > len(data):
            break
        key_off, data_fmt, data_len, _max_len, data_off = struct.unpack_from("<HHIII", data, off)
        abs_key = key_start + key_off
        if abs_key >= len(data):
            continue
        key_end = data.find(b"\x00", abs_key)
        if key_end == -1:
            continue
        key = data[abs_key:key_end].decode("utf-8", errors="replace")
        abs_val = data_start + data_off
        if abs_val + data_len > len(data):
            continue
        raw = data[abs_val : abs_val + data_len]
        if data_fmt == 0x0404 and len(raw) >= 4:
            result[key] = struct.unpack_from("<I", raw, 0)[0]
        elif data_fmt in (0x0204, 0x0004):
            result[key] = raw.rstrip(b"\x00").decode("utf-8", errors="replace")
    return result


def extract_pbp(pbp_path: Path, out_dir: Path) -> dict[str, Path]:
    out_dir.mkdir(parents=True, exist_ok=True)
    file_size = pbp_path.stat().st_size
    if file_size < 40:
        raise ValueError(f"File too small to be a valid PBP ({file_size} bytes): {pbp_path}")

    extracted: dict[str, Path] = {}
    with pbp_path.open("rb") as src:
        magic, _version, *offsets = struct.unpack("<4sI8I", src.read(40))
        if magic != PBP_MAGIC:
            raise ValueError(f"Invalid PBP magic header: {magic!r}")
        for idx, name in enumerate(PBP_ENTRIES):
            start = offsets[idx]
            end = offsets[idx + 1] if idx + 1 < len(PBP_ENTRIES) else file_size
            if not (0 <= start <= end <= file_size):
                raise ValueError(f"Invalid PBP offset range for {name}: {start}..{end}")
            length = end - start
            if length == 0:
                continue
            dest = out_dir / name
            src.seek(start)
            remaining = length
            with dest.open("wb") as dst:
                while remaining > 0:
                    chunk = src.read(min(COPY_CHUNK_SIZE, remaining))
                    if not chunk:
                        break
                    dst.write(chunk)
                    remaining -= len(chunk)
            extracted[name] = dest
            print(f"  [PBP] {name:10s} -> {dest} ({length:,} bytes)")
    return extracted


def find_f0_root(search_root: Path) -> Path | None:
    if not search_root.is_dir():
        return None
    best_dir: Path | None = None
    best_score = -1
    base_depth = len(search_root.parts)

    for dirpath, dirnames, filenames in os.walk(search_root):
        current = Path(dirpath)
        if len(current.parts) - base_depth > 5:
            dirnames[:] = []
            continue
        dir_low = {d.lower() for d in dirnames}
        file_low = {f.lower() for f in filenames}
        score = 0
        if "vsh" in dir_low:
            score += 5
            if (current / "vsh" / "resource").is_dir():
                score += 10
        if "font" in dir_low:
            score += 5
            if (current / "font" / "ltn0.pgf").is_file():
                score += 10
        if "01-12.bmp" in file_low:
            score += 4
        if "ltn0.pgf" in file_low:
            score += 4
        if any(f.endswith(".rco") for f in file_low):
            score += 3
        if current.name.lower() in ("f0", "flash0"):
            score += 3

        if score > best_score and score >= 4:
            best_score = score
            best_dir = current

    if best_dir is not None:
        if best_dir.name.lower() == "resource" and best_dir.parent.name.lower() == "vsh":
            return best_dir.parent.parent
        if best_dir.name.lower() == "font" and (best_dir.parent / "vsh").is_dir():
            return best_dir.parent
    return best_dir


def run_pspdecrypt(
    pspdecrypt: Path,
    psar_path: Path,
    out_dir: Path,
    custom_args: str | None,
) -> Path | None:
    out_dir.mkdir(parents=True, exist_ok=True)
    parent_before = {p.resolve() for p in psar_path.parent.iterdir()}

    if custom_args:
        cmd_candidates = [
            build_command(
                pspdecrypt,
                custom_args,
                {"input": str(psar_path), "psar": str(psar_path), "out": str(out_dir)},
            )
        ]
    else:
        cmd_candidates = [
            [str(pspdecrypt), "-e", str(psar_path)],
            [str(pspdecrypt), str(psar_path)],
        ]

    for cmd in cmd_candidates:
        print(f"  [CMD] {' '.join(cmd)}")
        try:
            proc = subprocess.run(
                cmd,
                cwd=str(out_dir),
                capture_output=True,
                text=True,
                check=False,
            )
        except OSError as exc:
            print(f"  [Warn] Failed to launch pspdecrypt: {exc}")
            return None

        if proc.stdout.strip():
            lines = proc.stdout.strip().splitlines()
            if len(lines) > 12:
                print("\n".join(lines[:6]))
                print(f"  ... ({len(lines) - 10} lines omitted) ...")
                print("\n".join(lines[-4:]))
            else:
                print(proc.stdout.strip())
        if proc.stderr.strip():
            print(proc.stderr.strip(), file=sys.stderr)

        for probe in (psar_path.parent / "DATA" / "F0", out_dir):
            found = find_f0_root(probe)
            if found:
                return found

        for item in psar_path.parent.iterdir():
            if item.resolve() not in parent_before and item.is_dir():
                found = find_f0_root(item)
                if found:
                    return found

        if proc.returncode == 0:
            break

    return find_f0_root(out_dir)


# ---------------------------------------------------------------------------
# Pure-Python PNG, multi-BMP (01-12.bmp), GIM -> PNG, and VAG -> WAV decoders
# ---------------------------------------------------------------------------


def encode_png(width: int, height: int, color_type: int, rows: list[bytes]) -> bytes:
    def chunk(ctype: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(ctype + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + ctype + payload + struct.pack(">I", crc)

    raw = b"".join(b"\x00" + row for row in rows)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(raw, level=6))
        + chunk(b"IEND", b"")
    )


def _extract_masked_channel(value: int, mask: int) -> int:
    if mask == 0:
        return 0
    shift = (mask & -mask).bit_length() - 1
    max_val = mask >> shift
    return ((value & mask) >> shift) * 255 // max_val if max_val > 0 else 0


def decode_all_bmps(data: bytes) -> list[tuple[int, int, list[bytes]]]:
    """Decode one or more concatenated BMP images into RGB rows."""
    frames: list[tuple[int, int, list[bytes]]] = []
    pos = 0
    while pos + 54 <= len(data):
        if data[pos : pos + 2] != b"BM":
            pos += 1
            continue

        file_size = struct.unpack_from("<I", data, pos + 2)[0]
        pixel_off = struct.unpack_from("<I", data, pos + 10)[0]
        dib_size = struct.unpack_from("<I", data, pos + 14)[0]
        if dib_size < 40 or file_size < 54 or pos + file_size > len(data):
            pos += 1
            continue

        width, raw_h, planes, bpp, comp = struct.unpack_from("<iiHHI", data, pos + 18)
        if planes != 1 or width <= 0 or raw_h == 0 or bpp not in (8, 24, 32):
            pos += 1
            continue

        top_down = raw_h < 0
        height = abs(raw_h)
        stride = ((width * bpp + 31) // 32) * 4
        if pixel_off + stride * height > file_size:
            pos += 1
            continue

        y_iter = range(height) if top_down else range(height - 1, -1, -1)
        rows: list[bytes] = []

        if bpp == 24 and comp == 0:
            for y in y_iter:
                base = pos + pixel_off + y * stride
                row = bytearray(width * 3)
                for x in range(width):
                    p = base + x * 3
                    row[x * 3] = data[p + 2]
                    row[x * 3 + 1] = data[p + 1]
                    row[x * 3 + 2] = data[p]
                rows.append(bytes(row))
            frames.append((width, height, rows))
        elif bpp == 32 and comp in (0, 3):
            if comp == 3 and pixel_off >= 54 + 16:
                r_m, g_m, b_m, _a_m = struct.unpack_from("<IIII", data, pos + 54)
            elif comp == 3 and pixel_off >= 54 + 12:
                r_m, g_m, b_m = struct.unpack_from("<III", data, pos + 54)
            else:
                r_m, g_m, b_m = 0x00FF0000, 0x0000FF00, 0x000000FF
            for y in y_iter:
                base = pos + pixel_off + y * stride
                row = bytearray(width * 3)
                for x in range(width):
                    px = struct.unpack_from("<I", data, base + x * 4)[0]
                    row[x * 3] = _extract_masked_channel(px, r_m)
                    row[x * 3 + 1] = _extract_masked_channel(px, g_m)
                    row[x * 3 + 2] = _extract_masked_channel(px, b_m)
                rows.append(bytes(row))
            frames.append((width, height, rows))
        elif bpp == 8 and comp == 0:
            colors_used = struct.unpack_from("<I", data, pos + 46)[0] or 256
            pal_start = pos + 14 + dib_size
            palette = []
            for i in range(colors_used):
                p = pal_start + i * 4
                if p + 3 >= pos + file_size:
                    break
                palette.append((data[p + 2], data[p + 1], data[p]))
            while len(palette) < 256:
                palette.append((0, 0, 0))
            for y in y_iter:
                base = pos + pixel_off + y * stride
                row = bytearray(width * 3)
                for x in range(width):
                    r, g, b = palette[data[base + x]]
                    row[x * 3] = r
                    row[x * 3 + 1] = g
                    row[x * 3 + 2] = b
                rows.append(bytes(row))
            frames.append((width, height, rows))
        else:
            pos += 1
            continue

        pos += file_size
    return frames


def convert_theme_bmp(bmp_path: Path, theme_dir: Path, layout: str) -> int:
    frames = decode_all_bmps(bmp_path.read_bytes())
    if not frames:
        raise ValueError("No valid BMP frames found inside 01-12.bmp")

    months_dir = theme_dir / "months"
    months_dir.mkdir(parents=True, exist_ok=True)
    for idx, (w, h, rows) in enumerate(frames, 1):
        (months_dir / f"{idx:02d}.png").write_bytes(encode_png(w, h, 2, rows))

    fw, fh, first_rows = frames[0]
    out_png = theme_dir / "01-12.png"
    if len(frames) == 1 or layout == "single":
        out_png.write_bytes(encode_png(fw, fh, 2, first_rows))
        print(f"  [Theme] 01-12.png ({fw}x{fh}, single frame) + {len(frames)} month file(s)")
    elif layout == "horizontal" and all(w == fw and h == fh for w, h, _ in frames):
        joined = [b"".join(rs[y] for _, _, rs in frames) for y in range(fh)]
        out_png.write_bytes(encode_png(fw * len(frames), fh, 2, joined))
        print(f"  [Theme] 01-12.png ({fw * len(frames)}x{fh}, horizontal strip) + {len(frames)} month file(s)")
    else:
        stacked = [r for w, _, rs in frames if w == fw for r in rs]
        total_h = len(stacked)
        out_png.write_bytes(encode_png(fw, total_h, 2, stacked))
        print(f"  [Theme] 01-12.png ({fw}x{total_h}, vertical strip of {len(frames)}) + {len(frames)} month file(s)")
    return len(frames)


def _psp_unswizzle(src: bytes, row_bytes: int, height: int) -> bytes:
    if row_bytes <= 0 or row_bytes % 16 != 0:
        return src
    width_blocks = row_bytes // 16
    height_blocks = (height + 7) // 8
    dst = bytearray(row_bytes * height)
    src_off = 0
    for by in range(height_blocks):
        for bx in range(width_blocks):
            for r in range(8):
                if src_off + 16 > len(src):
                    return bytes(dst)
                y = by * 8 + r
                if y < height:
                    dst_off = y * row_bytes + bx * 16
                    dst[dst_off : dst_off + 16] = src[src_off : src_off + 16]
                src_off += 16
    return bytes(dst)


def _parse_gim_image_block(data: bytes, block_pos: int, block_end: int) -> dict[str, object]:
    if block_pos + 16 > block_end:
        raise ValueError("Truncated GIM block header")
    _bid, _unk, _next_off, _child_off, data_off = struct.unpack_from("<HHIII", data, block_pos)
    dpos = block_pos + data_off
    if dpos + 48 > block_end:
        raise ValueError("Truncated GIM image header")

    (
        _hdr_size,
        _ref,
        fmt,
        order,
        width,
        height,
        bpp,
        pitch_align,
        _height_align,
        _dim_count,
        _res0,
        _res1,
        offsets_off,
        images_off,
        _total_size,
    ) = struct.unpack_from("<HHHHHHHHHHHHIII", data, dpos)

    if width == 0 or height == 0:
        raise ValueError(f"Invalid GIM dimensions: {width}x{height}")

    pixel_start = None
    if offsets_off and dpos + offsets_off + 4 <= block_end:
        rel = struct.unpack_from("<I", data, dpos + offsets_off)[0]
        cand = dpos + rel
        if dpos <= cand < block_end:
            pixel_start = cand
    if pixel_start is None and images_off:
        cand = dpos + images_off
        if dpos <= cand < block_end:
            pixel_start = cand
    if pixel_start is None:
        pixel_start = dpos + 0x40
    if pixel_start >= block_end:
        raise ValueError("Invalid GIM pixel data offset")

    raw_row = (width * bpp + 7) // 8
    align = pitch_align if pitch_align > 0 else 1
    stride = ((raw_row + align - 1) // align) * align
    if order == 1 and stride % 16 != 0:
        stride = ((raw_row + 15) // 16) * 16

    pixels = data[pixel_start:block_end]
    if order == 1:
        pixels = _psp_unswizzle(pixels, stride, height)

    return {
        "fmt": fmt,
        "order": order,
        "width": width,
        "height": height,
        "bpp": bpp,
        "stride": stride,
        "pixels": pixels,
    }


def _decode_direct_color(pixels: bytes, offset: int, fmt: int) -> tuple[int, int, int, int]:
    if fmt == 0:  # RGB565
        px = struct.unpack_from("<H", pixels, offset)[0]
        return (
            (px & 0x1F) * 255 // 31,
            ((px >> 5) & 0x3F) * 255 // 63,
            ((px >> 11) & 0x1F) * 255 // 31,
            255,
        )
    if fmt == 1:  # RGBA5551
        px = struct.unpack_from("<H", pixels, offset)[0]
        return (
            (px & 0x1F) * 255 // 31,
            ((px >> 5) & 0x1F) * 255 // 31,
            ((px >> 10) & 0x1F) * 255 // 31,
            255 if (px >> 15) & 1 else 0,
        )
    if fmt == 2:  # RGBA4444
        px = struct.unpack_from("<H", pixels, offset)[0]
        return (
            (px & 0xF) * 17,
            ((px >> 4) & 0xF) * 17,
            ((px >> 8) & 0xF) * 17,
            ((px >> 12) & 0xF) * 17,
        )
    if fmt == 3:  # RGBA8888
        return pixels[offset], pixels[offset + 1], pixels[offset + 2], pixels[offset + 3]
    raise ValueError(f"Unsupported GIM direct color format: {fmt}")


def decode_gim_to_png(gim_path: Path, png_path: Path) -> None:
    data = gim_path.read_bytes()
    if len(data) < 32 or not data.startswith(GIM_MAGIC_PREFIX):
        raise ValueError("Not a MIG.00.1PSP GIM file")

    image_info: dict[str, object] | None = None
    palette_info: dict[str, object] | None = None
    visited: set[int] = set()

    def walk(pos: int, limit: int) -> None:
        nonlocal image_info, palette_info
        while pos + 16 <= limit and pos not in visited:
            visited.add(pos)
            bid, _unk, next_off, child_off, _data_off = struct.unpack_from("<HHIII", data, pos)
            block_end = min(limit, pos + next_off) if next_off > 0 else limit
            if bid == 0x04 and image_info is None:
                image_info = _parse_gim_image_block(data, pos, block_end)
            elif bid == 0x05 and palette_info is None:
                palette_info = _parse_gim_image_block(data, pos, block_end)
            if child_off > 0 and pos + child_off < block_end:
                walk(pos + child_off, block_end)
            if next_off == 0 or pos + next_off >= limit:
                break
            pos += next_off

    walk(0x10, len(data))
    if image_info is None:
        raise ValueError("No image block (0x04) found in GIM")

    fmt = int(image_info["fmt"])
    width = int(image_info["width"])
    height = int(image_info["height"])
    stride = int(image_info["stride"])
    pixels = bytes(image_info["pixels"])

    if fmt in (8, 9, 10):
        raise ValueError(f"DXT-compressed GIM (fmt={fmt}) needs gimconv.exe")
    if fmt not in (0, 1, 2, 3, 4, 5):
        raise ValueError(f"Unsupported GIM pixel format: {fmt}")

    palette: list[tuple[int, int, int, int]] = []
    if fmt in (4, 5):
        needed = 16 if fmt == 4 else 256
        if palette_info is not None:
            pfmt = int(palette_info["fmt"])
            pw = int(palette_info["width"])
            ph = int(palette_info["height"])
            pstride = int(palette_info["stride"])
            ppix = bytes(palette_info["pixels"])
            pbpp_bytes = 4 if pfmt == 3 else 2
            for py in range(ph):
                for px in range(pw):
                    off = py * pstride + px * pbpp_bytes
                    if off + pbpp_bytes <= len(ppix):
                        palette.append(_decode_direct_color(ppix, off, pfmt))
                    if len(palette) >= needed:
                        break
                if len(palette) >= needed:
                    break
        while len(palette) < needed:
            g = (len(palette) * 255) // max(1, needed - 1)
            palette.append((g, g, g, 255))

    rows: list[bytes] = []
    for y in range(height):
        row = bytearray(width * 4)
        base = y * stride
        if fmt in (0, 1, 2, 3):
            step = 4 if fmt == 3 else 2
            for x in range(width):
                off = base + x * step
                if off + step <= len(pixels):
                    r, g, b, a = _decode_direct_color(pixels, off, fmt)
                    row[x * 4 : x * 4 + 4] = bytes((r, g, b, a))
        elif fmt == 4:  # INDEX4
            for x in range(width):
                off = base + (x // 2)
                idx = (pixels[off] & 0x0F if (x & 1) == 0 else (pixels[off] >> 4) & 0x0F) if off < len(pixels) else 0
                row[x * 4 : x * 4 + 4] = bytes(palette[idx])
        elif fmt == 5:  # INDEX8
            for x in range(width):
                off = base + x
                idx = pixels[off] if off < len(pixels) else 0
                row[x * 4 : x * 4 + 4] = bytes(palette[idx])
        rows.append(bytes(row))

    png_path.parent.mkdir(parents=True, exist_ok=True)
    png_path.write_bytes(encode_png(width, height, 6, rows))


def decode_vag_to_wav(vag_path: Path, wav_path: Path) -> None:
    data = vag_path.read_bytes()
    if len(data) < 64 or data[:4] != VAG_MAGIC:
        raise ValueError("Not a VAGp ADPCM file")

    data_size = struct.unpack_from(">I", data, 12)[0]
    sample_rate = struct.unpack_from(">I", data, 16)[0] or 44100
    end_off = min(len(data), 48 + data_size) if data_size > 0 else len(data)

    samples = array.array("h")
    s_1 = 0.0
    s_2 = 0.0
    pos = 48
    while pos + 16 <= end_off:
        b0 = data[pos]
        flags = data[pos + 1]
        if flags == 0x07:
            break
        predict = (b0 >> 4) & 0x0F
        shift = b0 & 0x0F
        if predict >= len(VAG_FILTERS):
            predict = 0
        f0, f1 = VAG_FILTERS[predict]
        for byte in data[pos + 2 : pos + 16]:
            for raw_nib in (byte & 0x0F, (byte >> 4) & 0x0F):
                nib = raw_nib - 16 if raw_nib >= 8 else raw_nib
                val = float((nib << 12) >> shift) + s_1 * f0 + s_2 * f1
                s_2 = s_1
                s_1 = val
                clamped = int(round(val))
                if clamped > 32767:
                    clamped = 32767
                elif clamped < -32768:
                    clamped = -32768
                samples.append(clamped)
        if flags == 0x01:
            break
        pos += 16

    if not samples:
        raise ValueError("VAG decoded to 0 samples")

    if sys.byteorder != "little":
        samples.byteswap()

    wav_path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(wav_path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(samples.tobytes())


# ---------------------------------------------------------------------------
# Staging, auto-picking, and manifest generation
# ---------------------------------------------------------------------------


def find_file_ci(root: Path, relative_parts: tuple[str, ...]) -> Path | None:
    current = root
    for part in relative_parts:
        target = part.lower()
        match = None
        if current.is_dir():
            for child in current.iterdir():
                if child.name.lower() == target:
                    match = child
                    break
        if match is None:
            return None
        current = match
    return current if current.is_file() else None


def find_file_recursive_ci(root: Path, filename: str) -> Path | None:
    target = filename.lower()
    for item in root.rglob("*"):
        if item.is_file() and item.name.lower() == target:
            return item
    return None


def safe_asset_name(asset: Path, base_dir: Path, new_ext: str | None = None) -> str:
    try:
        rel = asset.relative_to(base_dir)
        joined = "__".join(rel.parts)
    except ValueError:
        joined = asset.name
    if new_ext is not None:
        return str(Path(joined).with_suffix(new_ext))
    return joined


def read_png_size(path: Path) -> str:
    try:
        with path.open("rb") as f:
            hdr = f.read(24)
        if len(hdr) == 24 and hdr[:8] == b"\x89PNG\r\n\x1a\n":
            w, h = struct.unpack_from(">II", hdr, 16)
            return f"{w}x{h}"
    except OSError:
        pass
    return "?"


def read_wav_duration(path: Path) -> str:
    try:
        with wave.open(str(path), "rb") as wf:
            frames = wf.getnframes()
            rate = wf.getframerate()
            if rate > 0:
                return f"{frames / rate:.2f}s"
    except Exception:
        pass
    return "?"


def auto_pick_assets(
    stage_root: Path,
    converted_icons_dir: Path,
    converted_sfx_dir: Path,
) -> None:
    icons_dir = stage_root / "icons"
    sfx_dir = stage_root / "sfx"

    icon_candidates = sorted(
        (p for p in converted_icons_dir.glob("*.png") if p.is_file()),
        key=lambda p: (0 if "topmenu_icon" in p.name.lower() else 1 if "topmenu" in p.name.lower() else 2, p.name.lower()),
    )
    sfx_candidates = sorted(
        (p for p in converted_sfx_dir.glob("*.wav") if p.is_file()),
        key=lambda p: (0 if "system_plugin" in p.name.lower() else 1, p.name.lower()),
    )

    used_icons: set[Path] = set()
    for target_name, pattern in ICON_RULES:
        dest = icons_dir / target_name
        if dest.is_file():
            continue
        match = next((p for p in icon_candidates if p not in used_icons and pattern.search(p.stem)), None)
        if match:
            shutil.copy2(match, dest)
            used_icons.add(match)
            print(f"  [Auto-Icon] {match.name} -> icons\\{target_name}")

    used_sfx: set[Path] = set()
    for target_name, pattern in SFX_RULES:
        dest = sfx_dir / target_name
        if dest.is_file():
            continue
        match = next((p for p in sfx_candidates if p not in used_sfx and pattern.search(p.stem)), None)
        if match:
            shutil.copy2(match, dest)
            used_sfx.add(match)
            print(f"  [Auto-SFX]  {match.name} -> sfx\\{target_name}")


def write_manifest(
    converted_dir: Path,
    converted_icons_dir: Path,
    converted_sfx_dir: Path,
) -> Path:
    lines = ["=== Extracted PNG Icons ==="]
    for p in sorted(converted_icons_dir.glob("*.png")):
        lines.append(f"  {p.name} ({read_png_size(p)}, {p.stat().st_size:,} bytes)")
    if len(lines) == 1:
        lines.append("  (none yet — dump .rco files with rcomage.exe)")

    lines.append("\n=== Extracted WAV Sound Effects ===")
    sfx_start = len(lines)
    for p in sorted(converted_sfx_dir.glob("*.wav")):
        lines.append(f"  {p.name} ({read_wav_duration(p)}, {p.stat().st_size:,} bytes)")
    if len(lines) == sfx_start:
        lines.append("  (none yet — dump .rco files with rcomage.exe)")

    manifest = converted_dir / "asset_list.txt"
    manifest.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return manifest


def stage_xmb_assets(
    f0_root: Path,
    project_dir: Path,
    work_dir: Path,
    stage_root: Path,
    tools_dir: Path | None,
    rcomage_args: str | None,
    theme_layout: str,
    auto_pick: bool,
    outer_snd_at3: Path | None = None,
) -> None:
    theme_dir = stage_root / "theme"
    font_dir = stage_root / "font"
    rco_raw_dir = stage_root / "rco_raw"
    icons_dir = stage_root / "icons"
    sfx_dir = stage_root / "sfx"
    converted_dir = stage_root / "converted"
    converted_icons_dir = converted_dir / "icons"
    converted_sfx_dir = converted_dir / "sfx"

    for folder in (
        theme_dir,
        font_dir,
        rco_raw_dir,
        icons_dir,
        sfx_dir,
        converted_icons_dir,
        converted_sfx_dir,
    ):
        folder.mkdir(parents=True, exist_ok=True)

    print(f"\n[3/4] Staging XMB assets -> {stage_root}")

    # 1. All 12 monthly theme gradients from 01-12.bmp
    bmp_path = find_file_ci(f0_root, ("vsh", "resource", "01-12.bmp")) or find_file_recursive_ci(
        f0_root, "01-12.bmp"
    )
    if bmp_path:
        shutil.copy2(bmp_path, theme_dir / "01-12.bmp")
        try:
            convert_theme_bmp(bmp_path, theme_dir, theme_layout)
        except Exception as exc:
            print(f"  [Warn] Failed to decode 01-12.bmp: {exc}")
        print_src_theme_hints(project_dir)
    else:
        print("  [Theme] 01-12.bmp not found.")

    # 2. Collect .rco files
    vsh_res = f0_root / "vsh" / "resource"
    rco_files = (
        sorted(p for p in vsh_res.iterdir() if p.is_file() and p.suffix.lower() == ".rco")
        if vsh_res.is_dir()
        else []
    )
    if not rco_files:
        rco_files = sorted(p for p in f0_root.rglob("*") if p.is_file() and p.suffix.lower() == ".rco")
    for rco in rco_files:
        shutil.copy2(rco, rco_raw_dir / rco.name)
    print(f"  [RCO]   Copied {len(rco_files)} .rco file(s) -> {rco_raw_dir}")

    # 3. Copy ltn0.pgf reference font
    ltn_font = find_file_ci(f0_root, ("font", "ltn0.pgf")) or find_file_recursive_ci(f0_root, "ltn0.pgf")
    if ltn_font:
        dest_font = font_dir / "ltn0.pgf"
        shutil.copy2(ltn_font, dest_font)
        print(f"  [Font]  ltn0.pgf -> {dest_font}")
    else:
        print("  [Font]  ltn0.pgf not found.")

    # 4. Dump RCOs + convert GIM/VAG/AT3
    rcomage = find_tool("rcomage", tools_dir)
    gimconv = find_tool("gimconv", tools_dir)
    vgmstream = find_tool("vgmstream-cli", tools_dir)

    print("\n[4/4] Extracting & converting RCO resources...")
    print(f"  rcomage:       {rcomage or 'not found'}")
    print(f"  gimconv:       {gimconv or 'not found (using built-in GIM decoder)'}")
    print(f"  vgmstream-cli: {vgmstream or 'not found (using built-in VAGp decoder)'}")

    rco_dump_root = work_dir / "rco_dumped"
    if rcomage and rco_files:
        rco_dump_root.mkdir(parents=True, exist_ok=True)
        dumped_ok = 0
        sample_err: str | None = None
        for rco in rco_files:
            out_sub = rco_dump_root / rco.stem
            out_xml = rco_dump_root / f"{rco.stem}.xml"
            out_sub.mkdir(parents=True, exist_ok=True)
            template = rcomage_args or "dump {rco} {xml} --resdir {out}"
            cmd = build_command(
                rcomage,
                template,
                {"rco": str(rco), "xml": str(out_xml), "out": str(out_sub)},
            )
            try:
                proc = subprocess.run(
                    cmd,
                    cwd=str(out_sub),
                    capture_output=True,
                    text=True,
                    check=False,
                )
                if proc.returncode == 0 and any(out_sub.rglob("*")):
                    dumped_ok += 1
                elif sample_err is None:
                    detail = (proc.stderr or proc.stdout).strip().splitlines()
                    sample_err = f"{rco.name} (code {proc.returncode}): {detail[0] if detail else 'no output'}"
            except OSError as exc:
                sample_err = str(exc)
                break
        print(f"  [RCO]   Dumped {dumped_ok}/{len(rco_files)} archive(s) -> {rco_dump_root}")
        if sample_err:
            print(f"  [Note]  First rcomage warning: {sample_err}")
    elif rco_files and not rcomage:
        print(
            "\n  [Action needed for icons/SFX]\n"
            f"    Put rcomage.exe into: {tools_dir or Path('tools')}\n"
            "    Download: https://github.com/kakaroto/RCOMage/releases\n"
            "    (Optional for SND0.AT3: https://github.com/vgmstream/vgmstream/releases)\n"
            "    Then simply re-run: python -u extract_eboot.py"
        )

    png_count = 0
    gim_ok = 0
    gim_builtin = 0
    gim_skip = 0
    wav_count = 0
    vag_ok = 0
    vag_builtin = 0
    vag_skip = 0

    scan_roots = [rco_dump_root] if rco_dump_root.is_dir() else []
    scan_roots.append(f0_root)

    for scan_root in scan_roots:
        for asset in sorted(scan_root.rglob("*")):
            if not asset.is_file():
                continue
            ext = asset.suffix.lower()

            if ext == ".png":
                shutil.copy2(asset, converted_icons_dir / safe_asset_name(asset, scan_root))
                png_count += 1
            elif ext == ".gim":
                out_png = converted_icons_dir / safe_asset_name(asset, scan_root, ".png")
                converted = False
                if gimconv:
                    proc = subprocess.run(
                        [str(gimconv), str(asset), "-o", str(out_png)],
                        capture_output=True,
                        text=True,
                        check=False,
                    )
                    if proc.returncode == 0 and out_png.is_file():
                        gim_ok += 1
                        converted = True
                if not converted:
                    try:
                        decode_gim_to_png(asset, out_png)
                        gim_builtin += 1
                    except Exception:
                        gim_skip += 1
            elif ext == ".wav":
                shutil.copy2(asset, converted_sfx_dir / safe_asset_name(asset, scan_root))
                wav_count += 1
            elif ext == ".vag":
                out_wav = converted_sfx_dir / safe_asset_name(asset, scan_root, ".wav")
                converted = False
                if vgmstream:
                    proc = subprocess.run(
                        [str(vgmstream), "-o", str(out_wav), str(asset)],
                        capture_output=True,
                        text=True,
                        check=False,
                    )
                    if proc.returncode == 0 and out_wav.is_file():
                        vag_ok += 1
                        converted = True
                if not converted:
                    try:
                        decode_vag_to_wav(asset, out_wav)
                        vag_builtin += 1
                    except Exception:
                        vag_skip += 1

    if outer_snd_at3 and outer_snd_at3.is_file() and vgmstream:
        out_wav = converted_sfx_dir / "SND0.wav"
        proc = subprocess.run(
            [str(vgmstream), "-o", str(out_wav), str(outer_snd_at3)],
            capture_output=True,
            text=True,
            check=False,
        )
        if proc.returncode == 0 and out_wav.is_file():
            vag_ok += 1

    if auto_pick and (png_count + gim_ok + gim_builtin + wav_count + vag_ok + vag_builtin) > 0:
        print("\n[Auto-Pick] Populating missing starter icons/SFX...")
        auto_pick_assets(stage_root, converted_icons_dir, converted_sfx_dir)

    manifest = write_manifest(converted_dir, converted_icons_dir, converted_sfx_dir)

    print(
        f"\n[Done] PNG: {png_count} | GIM->PNG: {gim_ok} (gimconv) + {gim_builtin} (built-in), "
        f"{gim_skip} skipped\n"
        f"       WAV: {wav_count} | VAG->WAV: {vag_ok} (vgmstream) + {vag_builtin} (built-in), "
        f"{vag_skip} skipped"
    )
    print(f"       Staged root: {stage_root}")
    print(f"       Manifest:    {manifest}")

    missing_slots = [
        rel
        for rel in (
            "theme/01-12.png",
            "icons/play.png",
            "icons/profile.png",
            "icons/theme.png",
            "icons/system.png",
            "sfx/move.wav",
            "sfx/confirm.wav",
            "sfx/cancel.wav",
            "sfx/option.wav",
        )
        if not (stage_root / rel).is_file()
    ]
    if missing_slots:
        print("       Still empty: " + ", ".join(missing_slots))


# ---------------------------------------------------------------------------
# Entry point
# ---------------------------------------------------------------------------


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Automated PSP EBOOT.PBP -> Geode PSP XMB asset extractor."
    )
    parser.add_argument(
        "input",
        type=Path,
        nargs="?",
        default=None,
        help="Optional EBOOT.PBP, DATA.PSAR, or F0 folder (auto-detected if omitted)",
    )
    parser.add_argument(
        "-o",
        "--out",
        type=Path,
        default=Path("eboot_extracted"),
        help="Working output directory (default: eboot_extracted)",
    )
    parser.add_argument(
        "--xmb-dir",
        type=Path,
        default=None,
        help="Override destination <GD>/geode/config/<mod-id>/psp_xmb (auto-detected from mod.json)",
    )
    parser.add_argument(
        "--tools-dir",
        type=Path,
        default=Path("tools"),
        help="Folder containing helper executables (default: tools)",
    )
    parser.add_argument("--pspdecrypt-args", type=str, default=None)
    parser.add_argument("--rcomage-args", type=str, default=None)
    parser.add_argument(
        "--theme-layout",
        choices=("vertical", "horizontal", "single"),
        default="vertical",
        help="How to pack the 12 BMP frames of 01-12.bmp into theme/01-12.png (default: vertical)",
    )
    parser.add_argument("--skip-psar", action="store_true", help="Only extract outer EBOOT.PBP files")
    parser.add_argument("--no-auto-pick", action="store_true", help="Do not auto-copy matched icons/SFX")
    parser.add_argument(
        "--no-auto-extract-tools",
        action="store_true",
        help="Skip scanning tools/ and Downloads/ for helper archives",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Re-unpack EBOOT.PBP / DATA.PSAR even if already extracted",
    )
    args = parser.parse_args()

    project_dir = Path(__file__).resolve().parent
    work_dir = args.out.expanduser().resolve()
    work_dir.mkdir(parents=True, exist_ok=True)
    tools_dir = args.tools_dir.expanduser().resolve()

    if not args.no_auto_extract_tools:
        auto_extract_tool_archives(tools_dir, scan_downloads=True)

    stage_root = resolve_xmb_dir(project_dir, args.xmb_dir, work_dir)

    src = args.input.expanduser().resolve() if args.input else None
    if src is None:
        existing_f0 = find_f0_root(work_dir / "pbp" / "DATA" / "F0")
        existing_psar = work_dir / "pbp" / "DATA.PSAR"
        local_pbp = project_dir / "EBOOT.PBP"
        if existing_f0 and not args.force:
            src = existing_f0
        elif existing_psar.is_file() and not args.force:
            src = existing_psar
        elif local_pbp.is_file():
            src = local_pbp
        else:
            print(
                f"Error: could not find EBOOT.PBP, DATA.PSAR, or unpacked F0 in {project_dir}.",
                file=sys.stderr,
            )
            return 1

    if not src.exists():
        print(f"Error: input path does not exist: {src}", file=sys.stderr)
        return 1

    file_type = detect_input_type(src)
    if file_type == "unknown":
        print(f"Error: unrecognized input (expected EBOOT.PBP, DATA.PSAR, or F0 folder): {src}", file=sys.stderr)
        return 1

    psar_path: Path | None = None
    f0_root: Path | None = None
    outer_snd_at3 = work_dir / "pbp" / "SND0.AT3"
    if not outer_snd_at3.is_file():
        outer_snd_at3 = None

    if file_type == "dir":
        f0_root = find_f0_root(src) or src
        print(f"[1/4] Reusing unpacked F0 directory: {f0_root}")
    elif file_type == "pbp":
        print(f"[1/4] Unpacking PBP: {src}")
        pbp_out = work_dir / "pbp"
        try:
            extracted = extract_pbp(src, pbp_out)
        except Exception as exc:
            print(f"Error extracting PBP: {exc}", file=sys.stderr)
            return 1
        sfo = extracted.get("PARAM.SFO")
        if sfo:
            meta = parse_param_sfo(sfo)
            print(
                f"  [SFO] Title={meta.get('TITLE')!r} "
                f"Version={meta.get('UPDATER_VER') or meta.get('DISC_VERSION')!r}"
            )
        outer_snd_at3 = extracted.get("SND0.AT3")
        psar_path = extracted.get("DATA.PSAR")
        if args.skip_psar:
            print(f"\n[Done] Outer PBP entries extracted to: {pbp_out}")
            return 0
        if psar_path is None:
            print("Error: EBOOT.PBP does not contain DATA.PSAR.", file=sys.stderr)
            return 1
    elif file_type == "psar":
        psar_path = src
        print(f"[1/4] Using DATA.PSAR: {psar_path}")

    if f0_root is None and psar_path is not None:
        print(f"\n[2/4] Decrypting DATA.PSAR: {psar_path}")
        pspdecrypt = find_tool("pspdecrypt", tools_dir)
        if not pspdecrypt:
            print(
                f"  pspdecrypt.exe not found in {tools_dir} or PATH.\n"
                f"  Drop pspdecrypt.exe into {tools_dir} and re-run: python -u extract_eboot.py"
            )
            return 0
        psar_out = work_dir / "psar_extracted"
        f0_root = run_pspdecrypt(pspdecrypt, psar_path, psar_out, args.pspdecrypt_args)
        if not f0_root:
            print(
                f"Error: pspdecrypt ran, but no F0/flash0 directory was found under {psar_out} or {psar_path.parent}.",
                file=sys.stderr,
            )
            return 1

    if f0_root is None:
        print("Error: could not locate unpacked F0/flash0 contents.", file=sys.stderr)
        return 1

    stage_xmb_assets(
        f0_root=f0_root,
        project_dir=project_dir,
        work_dir=work_dir,
        stage_root=stage_root,
        tools_dir=tools_dir,
        rcomage_args=args.rcomage_args,
        theme_layout=args.theme_layout,
        auto_pick=not args.no_auto_pick,
        outer_snd_at3=outer_snd_at3,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())