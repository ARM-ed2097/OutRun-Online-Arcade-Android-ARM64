"""The race HUD's sheets straight from the game's sprite files, for every language
and every car (docs/HUD.md). The words' sheets come once per language and the
speedometer dial once per car, so no game run is needed to measure them or to
find their hashes.

A Sprite\\spr_SPRANI_*xst.sz file is zlib: a header, the sprite table (texture,
u0 v0 u1 v1, x0 y0 x1 y1 in texels, y up), a table of (description, data offset)
per texture, then the textures as the Xbox 360 samples them (tiled BC blocks,
16-bit words big-endian).

    python tools/hud-art/sprite_sheets.py <Sprite folder>

prints the sheets' hashes per language, the rows of kTranslated in
src/native_hud_table.h, and checks the dials' (needs the xxhash package). Read
only; no game pixels leave this script except into make_hud_art.py's measuring.
"""
import os
import struct
import sys
import zlib

from PIL import Image

LANGUAGES = {'G': 'German', 'S': 'Spanish', 'F': 'French', 'I': 'Italian'}  # E: English
# English hash -> file, index of the texture in it, width, height, bytes, BC format.
SHEETS = {
    '4D23944303D91F91': ('ETC_CVT', 1, 512, 512, 0x40000, 'BC3'),
    'ED74516E980E98A6': ('ETC_CVT', 2, 512, 512, 0x40000, 'BC2'),
    '92F50FBE36F99AC3': ('ETC_CVT', 3, 512, 512, 0x40000, 'BC2'),
    '21D36C6DC75459AC': ('ETC_CVT', 4, 512, 512, 0x40000, 'BC2'),
    '317EE6F69584CF9E': ('ETC_CVT', 5, 1024, 512, 0x80000, 'BC3'),
    'FBB0D9D26BAA003A': ('ETC_CVT', 9, 1024, 512, 0x80000, 'BC3'),
    '3597BE2E914C3A66': ('GAME_CVT', 0, 1024, 1024, 0x100000, 'BC3'),
    '24F1DD45F35912CD': ('GAME_CVT', 1, 1024, 1024, 0x100000, 'BC3'),
    'D9BED32D7F70BE13': ('GAME_CVT', 2, 1024, 512, 0x80000, 'BC3'),
}
# A car's dial: hash -> file (spr_sprani_meter_<car>_xst.sz; texture 0, 128x128 BC3).
# The needle, texture 1, is the same in all of them.
DIALS = {
    'D7FE7762B5CC649B': '246gts',
    '62BEEDCD980ABD56': '250gto',
    '723DA8527F027E0F': '288gts',
    '1BC004066663BAB5': '360',
    'C383FBCFB48CA786': '365gts',
    '79F57795CF5077A9': '512bb',
    'A643C552A043DC19': 'f40',
    '1EF05844465FA269': 'f50',
    '3BDEF23D3AD5F100': 'fx',
    'D93EC6BC04097AB7': 'testa',
}
REV_LAMP = 'F3A3C4ACE9420978'  # spr_etc_xst.sz, texture 0: 128x64 BC2, the same for every language


def texture_bytes(path, index, size):
    """The guest bytes of a file's texture (as the renderer hashes them)."""
    with open(path, 'rb') as f:
        b = zlib.decompress(f.read())
    data, _, _, table = struct.unpack_from('<4I', b)
    offset = 8 + data + struct.unpack_from('<I', b, 8 + table + 8 * index + 4)[0]
    if offset + size > len(b):
        raise ValueError(f'{path}: texture {index} runs past the end of the file')
    return b[offset:offset + size]


def dial_bytes(folder, dial):
    return texture_bytes(os.path.join(folder, f'spr_sprani_meter_{DIALS[dial]}_xst.sz'), 0, 0x4000)


def rev_lamp_bytes(folder):
    return texture_bytes(os.path.join(folder, 'spr_etc_xst.sz'), 0, 0x4000)


def needle_bytes(folder):
    """The speedometer needle (texture 1 of every car's meter file, 16x128 BC3)."""
    return texture_bytes(os.path.join(folder, 'spr_sprani_meter_f50_xst.sz'), 1, 0x4000)


def sheet_bytes(folder, english, language):
    group, index, _, _, size, _ = SHEETS[english]
    return texture_bytes(os.path.join(folder, f'spr_SPRANI_{group}_{language}xst.sz'), index, size)


def block_offset(x, y, pitch):
    """Byte offset of a 16-byte block in a tiled 2D texture (pitch in blocks, a multiple of 32)."""
    macro = ((y >> 5) * (pitch >> 5) + (x >> 5)) << 11
    micro = (((y & 6) << 2) + (x & 7)) << 4
    o = macro + ((micro & ~0xF) << 1) + ((y & 8) << 7) + ((y & 1) << 4)
    return (((o & ~0x1FF) << 3) + ((o & 0x1C0) << 2) + (o & 0x3F) + ((y & 16) << 7) +
            ((((y & 8) >> 2) + (x >> 3) & 3) << 6))


def decode(data, width, height, bc, cells):
    """RGBA picture of the sheet with only the `cells` (x, y, w, h: stored texels) decoded."""
    img = Image.new('RGBA', (width, height), (0, 0, 0, 0))
    px = img.load()
    pitch = (width // 4 + 31) & ~31
    blocks = {(bx, by) for x, y, w, h in cells for by in range(y // 4, (y + h + 3) // 4)
              for bx in range(x // 4, (x + w + 3) // 4)}
    for bx, by in blocks:
        o = block_offset(bx, by, pitch)
        words = struct.unpack('>8H', data[o:o + 16])
        if bc == 'BC2':
            alpha = [(words[i >> 2] >> (4 * (i & 3)) & 15) * 17 for i in range(16)]
        else:
            a0, a1 = words[0] & 255, words[0] >> 8
            ramp = ([((6 - i) * a0 + (i + 1) * a1) // 7 for i in range(6)] if a0 > a1 else
                    [((4 - i) * a0 + (i + 1) * a1) // 5 for i in range(4)] + [0, 255])
            bits = words[1] | words[2] << 16 | words[3] << 32
            alpha = [([a0, a1] + ramp)[bits >> (3 * i) & 7] for i in range(16)]
        c = [((w >> 11) * 255 // 31, (w >> 5 & 63) * 255 // 63, (w & 31) * 255 // 31) for w in words[4:6]]
        c += [tuple((2 * p + q) // 3 for p, q in zip(*c)), tuple((p + 2 * q) // 3 for p, q in zip(*c))]
        bits = words[6] | words[7] << 16
        for i in range(16):
            px[bx * 4 + (i & 3), by * 4 + (i >> 2)] = c[bits >> (2 * i) & 3] + (alpha[i],)
    return img


def main():
    import xxhash
    folder = sys.argv[1]
    for english in SHEETS:
        found = {l: '%016X' % xxhash.xxh3_64_intdigest(sheet_bytes(folder, english, l)) for l in 'E' + ''.join(LANGUAGES)}
        if found['E'] != english:
            sys.exit(f'{english}: the English file has {found["E"]} there (another revision of the game?)')
        print('    {0x%sull, {%s}},' % (english, ', '.join(f'0x{found[l]}ull' for l in LANGUAGES)))
    for dial, car in DIALS.items():
        found = '%016X' % xxhash.xxh3_64_intdigest(dial_bytes(folder, dial))
        if found != dial:
            sys.exit(f'{car}: the dial is {found}, not {dial} (another revision of the game?)')
    found = '%016X' % xxhash.xxh3_64_intdigest(needle_bytes(folder))
    if found != '97FFAFBB9F525669':
        sys.exit(f'the needle is {found}, not 97FFAFBB9F525669')
    found = '%016X' % xxhash.xxh3_64_intdigest(rev_lamp_bytes(folder))
    if found != REV_LAMP:
        sys.exit(f'the REV lamp is {found}, not {REV_LAMP} (another revision of the game?)')
    print(f'    // {len(DIALS)} dials and the REV lamp as listed')


if __name__ == '__main__':
    main()
