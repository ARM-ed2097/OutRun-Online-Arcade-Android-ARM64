"""The keys of OutRun's own textures, read from the game's files (read-only), exactly as the game makes them at run
time: src/texture_packs.cpp SourceKey of the level 0 that src/native_gpu.cpp prepares (prepare_bc, else prepare_rgba).

    python tools/texture_keys.py [--assets private/assets] [--list] [--export <dir>] [--keys <keys.txt>]

--list    writes src/ai_textures.inc: the unique keys AI textures may upscale (2D, 32 to 1024 a side), sorted.
--export  writes each unique texture's level 0 as <w>x<h>_<key>_<FMT>.png in a folder per group (car, driver,
          stage-<code>, sprites, menus...). These are the game's own pictures: keep them on this PC.
--keys    writes every key with its group, size and format (one a line) for comparing with a run's texture log.

Where the textures are (docs/TEXTURE-FORMATS.md): *_smt.sz models, Sprite/*xst.sz sprite sheets and the
PL_XB/Projects/*/*.dat PTEX pages (their data in the .gpz). Each has the 360 D3D header with the 6-word fetch
constant; its base address is 0 in the files and the game points it at the data on load (nothing else changes).
"""
import argparse
import collections
import re
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
import xxhash

AI_MIN, AI_MAX = 32, 1024
SWIZZLE_IDENTITY = 0x688
FMT_NAME = {2: "8", 3: "1555", 4: "565", 6: "8888", 10: "88", 15: "4444", 18: "DXT1", 19: "DXT3", 20: "DXT5"}
TEX_FORMAT = {2: (1, 1), 3: (2, 1), 4: (2, 1), 10: (2, 1), 15: (2, 1), 6: (4, 1), 18: (8, 4), 19: (16, 4), 20: (16, 4)}
STAGES = {}  # stage folder codes are kept as they are (ALAS, AMAZ, BEAC...)


# --- where the textures are -------------------------------------------------------------------------------------

def inflate(path):
    d = path.read_bytes()
    return zlib.decompress(d) if d[:1] == b"\x78" else d


def group_of(path, assets):
    rel = path.relative_to(assets).parts
    top = rel[0]
    if top == "Stage" and len(rel) > 2:
        return f"stage-{rel[1]}"
    if top == "PL_XB":
        return "menus"
    return {"Cars": "car", "Driver": "driver", "Chr": "characters", "Sprite": "sprites", "Common": "common",
            "BK": "backgrounds"}.get(top, top.lower())


def textures_smt(d):
    """(fetch words, data bytes, data offset) of a model file's textures."""
    _, n, body, gpu_size = struct.unpack_from("<4I", d, 0)
    if n == 0 or 0x10 + body + gpu_size != len(d):
        return
    xpr = d.find(b"XPR0")
    _, hsize = struct.unpack_from("<II", d, xpr + 4)
    if xpr < 4 * n or (hsize - 12) // 20 != n:
        return
    ptrs = struct.unpack_from(f"<{n}I", d, xpr - 4 * n)
    gpu = 0x10 + body
    for k in range(n):
        data_off = struct.unpack_from("<I", d, xpr + 12 + 20 * k + 4)[0]
        hdr = 0x10 + ptrs[k]
        if struct.unpack_from(">I", d, hdr)[0] != 3:
            continue
        yield struct.unpack_from(">6I", d, hdr + 28), d, gpu + data_off


def textures_xst(d):
    head, gpu_size, _, table, n = struct.unpack_from("<5I", d, 0)
    if 8 + head + gpu_size > len(d):
        return
    for k in range(n):
        hdr, data_off = struct.unpack_from("<2I", d, 8 + table + 8 * k)
        if hdr == 0 or struct.unpack_from(">I", d, 8 + hdr)[0] != 3:
            continue
        yield struct.unpack_from(">6I", d, 8 + hdr + 28), d, 8 + head + data_off


def textures_ptex(dat_path):
    d = dat_path.read_bytes()
    gpz = dat_path.with_suffix(".gpz")
    if not gpz.exists():
        return
    off = 0
    while off + 16 <= len(d):
        tag = d[off:off + 4]
        size = struct.unpack_from(">I", d, off + 4)[0]
        if size < 16 or not re.fullmatch(rb"[A-Z0-9 ]{4}", tag):
            break
        if tag == b"PTEX":
            payload = off + 16
            _, pages, table = struct.unpack_from(">3I", d, payload)
            g = inflate(gpz)
            for k in range(pages):
                hdr, data_off = struct.unpack_from(">2I", d, payload + table + 8 * k)
                if struct.unpack_from(">I", d, payload + hdr)[0] != 3:
                    continue
                yield struct.unpack_from(">6I", d, payload + hdr + 28), g, 4 + data_off
        off += size


def all_textures(assets):
    for p in sorted(assets.rglob("*_smt.sz")):
        for t in textures_smt(inflate(p)):
            yield (p,) + t
    for p in sorted(assets.rglob("*xst.sz")):
        for t in textures_xst(inflate(p)):
            yield (p,) + t
    for p in sorted((assets / "PL_XB").rglob("*.dat")):
        for t in textures_ptex(p):
            yield (p,) + t


# --- native_gpu.cpp's texture preparation ------------------------------------------------------------------------

def tiled_offset(x, y, pitch, bpb):
    """XGAddress2DTiledOffset (native_gpu.cpp tiled_offset) over arrays of block x, y."""
    x = x.astype(np.int64)
    y = y.astype(np.int64)
    aligned = (pitch + 31) & ~31
    log_bpp = (bpb >> 2) + ((bpb >> 1) >> (bpb >> 2))
    macro = ((x >> 5) + (y >> 5) * (aligned >> 5)) << (log_bpp + 7)
    micro = ((x & 7) + ((y & 6) << 2)) << log_bpp
    off = macro + ((micro & ~15) << 1) + (micro & 15) + ((y & 8) << (3 + log_bpp)) + ((y & 1) << 4)
    return (((off & ~511) << 3) + ((off & 448) << 2) + (off & 63) + ((y & 16) << 7) +
            (((((y & 8) >> 2) + (x >> 3)) & 3) << 6)) >> log_bpp


def packed_base_offset(f, w, h, block):
    if not (f[5] >> 11) & 1:
        return 0, 0
    lw, lh = (w - 1).bit_length(), (h - 1).bit_length()
    if min(lw, lh) > 4:
        return 0, 0
    return (0, 16 // block) if lw > lh else (16 // block, 0)


def gather_blocks(data, base, tiled, bw, bh, pitch_blocks, bpb, ox, oy):
    """The level's blocks in row order, (bh, bw, bpb) bytes, as read from guest memory (no swap)."""
    by, bx = np.mgrid[0:bh, 0:bw]
    if tiled:
        idx = tiled_offset(bx + ox, by + oy, pitch_blocks, bpb)
    else:
        idx = (by + oy).astype(np.int64) * pitch_blocks + bx + ox
    start = base + idx * bpb
    need = int(start.max()) + bpb
    buf = np.frombuffer(data, np.uint8)
    short = need > len(buf)
    if short:  # (memory past the file's data: zeros here)
        buf = np.concatenate([buf, np.zeros(need - len(buf), np.uint8)])
    return buf[start[..., None] + np.arange(bpb)], short


def swap16(blocks):
    b = blocks.reshape(blocks.shape[:-1] + (-1, 2))
    return b[..., ::-1].reshape(blocks.shape)


def fields(f):
    return dict(fmt=f[1] & 0x3F, endian=(f[1] >> 6) & 3, tiled=bool((f[0] >> 31) & 1),
                w=(f[2] & 0x1FFF) + 1, h=((f[2] >> 13) & 0x1FFF) + 1, pitch=((f[0] >> 22) & 0x1FF) * 32,
                swizzle=(f[3] >> 1) & 0xFFF, dim=(f[5] >> 9) & 3)


def prepare_bc(f, data, base):
    """prepare_bc's level 0: tight BC rows, or None when the texture goes to prepare_rgba."""
    x = fields(f)
    fmt, w, h = x["fmt"], x["w"], x["h"]
    if fmt not in (18, 19, 20) or x["swizzle"] != SWIZZLE_IDENTITY or w % 4 or h % 4:
        return None
    pow2 = (w & (w - 1)) == 0 and (h & (h - 1)) == 0
    if not pow2 and not x["tiled"]:
        return None
    bpb = 8 if fmt == 18 else 16
    bw, bh = w // 4, h // 4
    ox, oy = packed_base_offset(f, w, h, 4)
    blocks, short = gather_blocks(data, base, x["tiled"], bw, bh, max(x["pitch"] // 4, bw), bpb, ox, oy)
    if x["endian"] in (1, 2):
        blocks = swap16(blocks)
    return np.ascontiguousarray(blocks).tobytes(), short


def rgb565(c):
    c = c.astype(np.int32)
    return np.stack([((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31], -1)


def decode_blocks(fmt, b):
    """decode_block over (N, bpb) little-endian blocks: (N, texels, 4) in x,y,z,w order."""
    n = b.shape[0]
    b = b.astype(np.int32)
    if fmt == 2:
        return np.repeat(b[:, :1, None], 4, 2)
    if fmt == 10:
        return np.stack([b[:, 0], b[:, 1], np.zeros(n, np.int32), np.full(n, 255)], -1)[:, None]
    c = b[:, 0] | b[:, 1] << 8 if b.shape[1] >= 2 else None
    if fmt == 4:
        return np.stack([((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31,
                         np.full(n, 255)], -1)[:, None]
    if fmt == 3:
        return np.stack([(c & 31) * 255 // 31, ((c >> 5) & 31) * 255 // 31, ((c >> 10) & 31) * 255 // 31,
                         np.where(c >> 15, 255, 0)], -1)[:, None]
    if fmt == 15:
        return np.stack([((c >> (4 * k)) & 15) * 17 for k in range(4)], -1)[:, None]
    if fmt == 6:
        return b[:, None, :4]
    cb = b if fmt == 18 else b[:, 8:]
    c0, c1 = cb[:, 0] | cb[:, 1] << 8, cb[:, 2] | cb[:, 3] << 8
    p0, p1 = rgb565(c0), rgb565(c1)
    four = (fmt != 18) | (c0 > c1)
    p2 = np.where(four[:, None], (2 * p0 + p1) // 3, (p0 + p1) // 2)
    p3 = np.where(four[:, None], (p0 + 2 * p1) // 3, 0)
    pal = np.stack([p0, p1, p2, p3], 1)  # (n, 4, 3)
    alpha = np.full((n, 4), 255)
    alpha[:, 3] = np.where(four, 255, 0)
    pal = np.concatenate([pal, alpha[..., None]], -1)
    bits = cb[:, 4] | cb[:, 5] << 8 | cb[:, 6] << 16 | cb[:, 7].astype(np.int64) << 24
    sel = (bits[:, None] >> (2 * np.arange(16))) & 3
    out = np.take_along_axis(pal, np.repeat(sel[..., None], 4, 2), 1)
    t = np.arange(16)
    if fmt == 19:
        out[..., 3] = ((b[:, t // 2] >> (4 * (t & 1))) & 15) * 17
    elif fmt == 20:
        a0, a1 = b[:, 0], b[:, 1]
        k = np.arange(8)
        a8 = np.where((a0 > a1)[:, None], ((8 - k) * a0[:, None] + (k - 1) * a1[:, None]) // 7,
                      ((6 - k) * a0[:, None] + (k - 1) * a1[:, None]) // 5)
        a8[:, 0], a8[:, 1] = a0, a1
        six = ~(a0 > a1)
        a8[six, 6], a8[six, 7] = 0, 255
        ab = sum(b[:, 2 + k].astype(np.int64) << (8 * k) for k in range(6))
        out[..., 3] = np.take_along_axis(a8, (ab[:, None] >> (3 * t)) & 7, 1)
    return out


def decode_rgba(f, data, base, swizzle=None):
    """decode_texture_seh of level 0 (prepare_rgba): RGBA8 (h, w, 4), or None for an unknown format."""
    x = fields(f)
    fmt, w, h = x["fmt"], x["w"], x["h"]
    if fmt not in TEX_FORMAT:
        return None
    bpb, block = TEX_FORMAT[fmt]
    bw, bh = (w + block - 1) // block, (h + block - 1) // block
    pitch = max(x["pitch"], w)
    ox, oy = packed_base_offset(f, w, h, block)
    blocks, short = gather_blocks(data, base, x["tiled"], bw, bh, max(pitch // block, bw), bpb, ox, oy)
    blocks = blocks.reshape(-1, bpb)
    e = x["endian"]
    if bpb >= 4:
        words = blocks.view(np.uint8).reshape(-1, bpb // 4, 4)
        if e == 1:
            words = words[..., [1, 0, 3, 2]]
        elif e == 2:
            words = words[..., ::-1]
        elif e == 3:
            words = words[..., [2, 3, 0, 1]]
        blocks = words.reshape(-1, bpb)
    elif e in (1, 2):
        blocks = swap16(blocks) if bpb == 2 else np.zeros_like(blocks)  # (one byte: the swap leaves 0, as there)
    tex = decode_blocks(fmt, blocks)  # (n, block*block, 4)
    tex = tex.reshape(bh, bw, block, block, 4).transpose(0, 2, 1, 3, 4).reshape(bh * block, bw * block, 4)[:h, :w]
    sw = x["swizzle"] if swizzle is None else swizzle
    out = np.empty((h, w, 4), np.uint8)
    for c in range(4):
        sel = (sw >> (3 * c)) & 7
        out[..., c] = tex[..., sel] if sel < 4 else (0 if sel == 4 else 255)
    return out, short


def runtime_key(f, data, base):
    """(key, form, level-0 description) as the game makes it, or None for textures it never keys."""
    x = fields(f)
    if x["dim"] != 1 or x["fmt"] not in TEX_FORMAT or x["w"] > 4096 or x["h"] > 4096:
        return None
    bc = prepare_bc(f, data, base)
    if bc is not None:
        level, short = bc
        form = 0
    else:
        r = decode_rgba(f, data, base)
        if r is None:
            return None
        rgba, short = r
        level, form = rgba.tobytes(), 1
    seed = xxhash.xxh3_64_intdigest(struct.pack("<4I", x["fmt"], x["w"], x["h"], form))
    key = xxhash.xxh3_64_intdigest(level, seed) or 1
    return key, form, short


# --- main ---------------------------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--assets", type=Path, default=Path("private/assets"))
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--export", type=Path)
    ap.add_argument("--keys", type=Path)
    ap.add_argument("--inc", type=Path, default=Path(__file__).resolve().parent.parent / "src" / "ai_textures.inc")
    args = ap.parse_args()
    if not args.assets.is_dir():
        sys.exit(f"no assets folder at {args.assets}")

    records = 0
    skipped = collections.Counter()
    unique = {}  # key -> (group, w, h, fmt, form, path, f, data, base)
    shorts = 0
    for path, f, data, base in all_textures(args.assets):
        records += 1
        x = fields(f)
        r = runtime_key(f, data, base)
        if r is None:
            skipped["cube" if x["dim"] == 3 else f"not uploaded (fmt {x['fmt']} dim {x['dim']})"] += 1
            continue
        key, form, short = r
        shorts += short
        if key not in unique:
            unique[key] = (group_of(path, args.assets), x["w"], x["h"], x["fmt"], form, path, f, data, base)

    by_fmt = collections.Counter(FMT_NAME.get(v[3], v[3]) + (" rgba" if v[4] else "") for v in unique.values())
    by_size = collections.Counter(f"{v[1]}x{v[2]}" for v in unique.values())
    ai = sorted(k for k, v in unique.items() if AI_MIN <= v[1] <= AI_MAX and AI_MIN <= v[2] <= AI_MAX)
    print(f"texture records {records}, keyed {records - sum(skipped.values())}, unique keys {len(unique)}")
    print(f"not keyed: {dict(skipped)}; data past the file's end: {shorts}")
    print("by format:", dict(by_fmt.most_common()))
    print("by size:", dict(by_size.most_common(20)))
    print("by group:", dict(collections.Counter(v[0] for v in unique.values()).most_common()))
    print(f"AI range ({AI_MIN}..{AI_MAX} a side, 2D): {len(ai)}")

    if args.keys:
        with open(args.keys, "w", encoding="utf-8") as out:
            for k, v in sorted(unique.items(), key=lambda kv: (kv[1][0], kv[0])):
                out.write(f"{k:016x}\t{v[0]}\t{v[1]}x{v[2]}\t{FMT_NAME.get(v[3], v[3])}\t{v[5].name}\n")
        print(f"keys: {args.keys}")

    if args.list:
        head = [l for l in args.inc.read_text(encoding="utf-8").splitlines() if l.startswith("//")]
        args.inc.write_text("\n".join(head + [f"0x{k:016x}ull," for k in ai]) + "\n", encoding="utf-8", newline="\n")
        print(f"{len(ai)} keys: {args.inc}")

    if args.export:
        from PIL import Image
        n = 0
        for k, (group, w, h, fmt, form, path, f, data, base) in unique.items():
            folder = args.export / group
            folder.mkdir(parents=True, exist_ok=True)
            rgba, _ = decode_rgba(f, data, base, None if form else SWIZZLE_IDENTITY)
            Image.fromarray(rgba, "RGBA").save(folder / f"{w}x{h}_{k:016x}_{FMT_NAME.get(fmt, 'F')}.png")
            n += 1
        print(f"{n} PNG files in {args.export}")


if __name__ == "__main__":
    main()
