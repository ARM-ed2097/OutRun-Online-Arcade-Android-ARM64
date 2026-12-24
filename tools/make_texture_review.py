"""Makes the AI textures' review pack: every texture on the list upscaled offline with the game's own steps
(ai_tool: PBRify SPAN 4x, grain, block compression), as before/after pairs in an index.html with a "Keep original"
tick box on each and a button that saves keep-original.txt (one key in hex a line).

    python tools/make_texture_review.py <textures dir> <out dir> --ai-tool <ai_tool(.exe)> [--scales 4,2] [--cpu]
        [--jpeg-after [quality]]

--jpeg-after: the "after" images as JPEG (default quality 90) over the page's checkerboard, to keep the pack small;
the originals stay PNG.

<textures dir>: the game's textures as PNG (or DDS) files named with their key (texture dumps, or
tools/texture_keys.py --export), in a folder each per group (track, front end, file); files at the top go in
one group "Other". Only sizes AI textures upscales (32 to 1024 a side) are taken.

The pack holds the game's own pictures: keep it on your own PC or in the project's private files, never anywhere
public.
"""
import argparse
import html
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

KEY = re.compile(r"(?:^|_)([0-9a-fA-F]{16})(?:_|$)")
MIN_SIDE, MAX_SIDE = 32, 1024


def image_size(path):
    data = path.read_bytes()[:32]
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        return int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")
    if data[:4] == b"DDS ":
        return int.from_bytes(data[16:20], "little"), int.from_bytes(data[12:16], "little")
    return 0, 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("textures", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--ai-tool", type=Path, required=True)
    ap.add_argument("--scales", default="4,2")
    ap.add_argument("--cpu", action="store_true")
    ap.add_argument("--keep", type=Path, help="an existing keep-original.txt, its keys ticked")
    ap.add_argument("--jpeg-after", type=int, nargs="?", const=90, default=0, metavar="QUALITY",
                    help="after images as JPEG of this quality over the checkerboard (originals stay PNG)")
    args = ap.parse_args()
    scales = [int(s) for s in args.scales.split(",")]
    img = args.out / "img"
    img.mkdir(parents=True, exist_ok=True)

    groups = {}  # group -> [(key, path, w, h)]
    seen = set()
    for p in sorted(args.textures.rglob("*")):
        if p.suffix.lower() not in (".png", ".dds"):
            continue
        m = KEY.search(p.stem)
        if not m:
            continue
        key = m.group(1).lower()
        w, h = image_size(p)
        if not (MIN_SIDE <= w <= MAX_SIDE and MIN_SIDE <= h <= MAX_SIDE) or key in seen:
            continue
        seen.add(key)
        rel = p.parent.relative_to(args.textures)
        group = str(rel).replace("\\", "/") if str(rel) != "." else "Other"
        groups.setdefault(group, []).append((key, p, w, h))

    jobs = []
    for items in groups.values():
        for key, p, w, h in items:
            orig = img / f"{key}.png"
            if p.suffix.lower() == ".png":
                shutil.copyfile(p, orig)
            else:
                jobs.append(f"1\t{p}\t{orig}")  # scale 1: the DDS original as PNG
            for s in scales:
                out = img / f"{key}_{s}x.png"
                if not out.exists() and not out.with_suffix(".jpg").exists():
                    jobs.append(f"{s}\t{p}\t{out}")
    if jobs:
        lst = args.out / "jobs.txt"
        lst.write_text("\n".join(jobs) + "\n", encoding="utf-8")
        cmd = [str(args.ai_tool), "--batch", str(lst)] + (["cpu"] if args.cpu else [])
        print(f"{len(jobs)} upscales...", flush=True)
        subprocess.run(cmd, check=False)
        lst.unlink()
    if args.jpeg_after:
        to_jpeg(img, scales, args.jpeg_after)
    after_ext = ".jpg" if args.jpeg_after else ".png"

    keep = set()
    if args.keep and args.keep.exists():
        keep = {l.strip().lower() for l in args.keep.read_text().splitlines() if l.strip()}
    total = sum(len(v) for v in groups.values())
    data = {g: [{"key": k, "w": w, "h": h} for k, _, w, h in v] for g, v in groups.items()}
    (args.out / "index.html").write_text(PAGE.replace("__DATA__", json.dumps(data))
                                         .replace("__SCALES__", json.dumps(scales))
                                         .replace("__KEEP__", json.dumps(sorted(keep)))
                                         .replace("__TOTAL__", str(total))
                                         .replace("__AFTER__", after_ext), encoding="utf-8")
    print(f"{total} textures in {len(groups)} groups: {args.out / 'index.html'}")


def to_jpeg(img, scales, quality):
    """Each after PNG as JPEG over the page's checkerboard (8 px squares of #2a2a2a / #3a3a3a, as the CSS draws
    16 px tiles at the image's own scale), then the PNG goes."""
    from PIL import Image
    done = 0
    for s in scales:
        for p in sorted(img.glob(f"*_{s}x.png")):
            im = Image.open(p).convert("RGBA")
            w, h = im.size
            cell = max(8, w // 64)
            board = Image.new("RGB", (w, h), (0x3a, 0x3a, 0x3a))
            dark = Image.new("RGB", (cell, cell), (0x2a, 0x2a, 0x2a))
            for y in range(0, h, cell):
                for x in range((y // cell) % 2 * cell, w, 2 * cell):
                    board.paste(dark, (x, y))
            board.paste(im, (0, 0), im)
            board.save(p.with_suffix(".jpg"), quality=quality, optimize=True)
            p.unlink()
            done += 1
    print(f"{done} after images as JPEG (quality {quality})")


PAGE = r"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>OutRun AI textures: review</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
:root { color-scheme: dark; --bg:#121418; --card:#1c1f26; --line:#2c313b; --text:#e8e8ea; --dim:#9aa0aa; --keep:#e0a030; }
body { margin:0; font:14px/1.4 system-ui, sans-serif; background:var(--bg); color:var(--text); }
header { position:sticky; top:0; z-index:2; background:#0d0f12ee; border-bottom:1px solid var(--line);
  padding:10px 16px; display:flex; gap:16px; align-items:center; flex-wrap:wrap; }
header h1 { font-size:16px; margin:0; }
header .dim { color:var(--dim); }
button, select { background:#2a2f3a; color:var(--text); border:1px solid #3a4150; border-radius:6px; padding:6px 10px; font:inherit; cursor:pointer; }
button.primary { background:#c0392b; border-color:#d9493a; }
main { padding:12px 16px 40px; }
h2 { font-size:15px; margin:22px 0 8px; color:var(--dim); font-weight:600; }
.grid { display:grid; grid-template-columns:repeat(auto-fill, minmax(560px, 1fr)); gap:10px; }
.pair { background:var(--card); border:1px solid var(--line); border-radius:8px; padding:8px; }
.pair.keep { border-color:var(--keep); }
.imgs { display:grid; grid-template-columns:1fr 1fr; gap:6px; }
.imgs figure { margin:0; }
.imgs img { width:100%; aspect-ratio:var(--ar); object-fit:contain; background:
  repeating-conic-gradient(#2a2a2a 0% 25%, #3a3a3a 0% 50%) 0 0 / 16px 16px; display:block; cursor:zoom-in; }
.imgs img.orig { image-rendering:pixelated; }
figcaption { color:var(--dim); font-size:12px; margin-top:2px; }
.meta { display:flex; justify-content:space-between; align-items:center; margin-top:6px; font-size:12px; }
.meta code { color:var(--dim); }
label.k { display:flex; gap:6px; align-items:center; cursor:pointer; user-select:none; }
#zoom { position:fixed; inset:0; background:#000e; display:none; z-index:5; overflow:auto; }
#zoom.on { display:grid; grid-template-columns:1fr 1fr; gap:8px; padding:8px; }
#zoom img { width:100%; image-rendering:auto; }
#zoom img.orig { image-rendering:pixelated; }
</style></head><body>
<header>
  <h1>OutRun AI textures: review</h1>
  <span class="dim">__TOTAL__ textures. Tick <b>Keep original</b> where the AI spoils wording, a seam or a shape.</span>
  <label>After: <select id="scale"></select></label>
  <label class="k"><input type="checkbox" id="onlykeep"> Show ticked only</label>
  <span id="count" class="dim"></span>
  <button class="primary" id="save">Save keep-original.txt</button>
</header>
<main id="main"></main>
<div id="zoom" title="Click to close"></div>
<script>
const DATA = __DATA__, SCALES = __SCALES__, START = __KEEP__;
const store = "outrun-ai-review-keep";
let keep = new Set(JSON.parse(localStorage.getItem(store) || "null") || START);
const sel = document.getElementById("scale");
for (const s of SCALES) sel.add(new Option(`AI ${s}x`, s));
function save() { localStorage.setItem(store, JSON.stringify([...keep])); count(); }
function count() { document.getElementById("count").textContent = `${keep.size} kept original`; }
function render() {
  const s = sel.value, only = document.getElementById("onlykeep").checked, main = document.getElementById("main");
  main.innerHTML = "";
  for (const [group, items] of Object.entries(DATA)) {
    const shown = items.filter(t => !only || keep.has(t.key));
    if (!shown.length) continue;
    const h = document.createElement("h2"); h.textContent = `${group} (${shown.length})`; main.append(h);
    const grid = document.createElement("div"); grid.className = "grid"; main.append(grid);
    for (const t of shown) {
      const d = document.createElement("div"); d.className = "pair" + (keep.has(t.key) ? " keep" : "");
      d.style.setProperty("--ar", `${t.w} / ${t.h}`);
      d.innerHTML = `<div class="imgs"><figure><img class="orig" loading="lazy" src="img/${t.key}.png">
        <figcaption>Original ${t.w}x${t.h}</figcaption></figure><figure><img loading="lazy" src="img/${t.key}_${s}x__AFTER__">
        <figcaption>AI ${s}x ${t.w*s}x${t.h*s}</figcaption></figure></div>
        <div class="meta"><code>${t.key}</code><label class="k"><input type="checkbox" ${keep.has(t.key) ? "checked" : ""}> Keep original</label></div>`;
      d.querySelector("input").onchange = e => { e.target.checked ? keep.add(t.key) : keep.delete(t.key);
        d.classList.toggle("keep", e.target.checked); save(); };
      d.querySelectorAll("img").forEach(i => i.onclick = () => {
        const z = document.getElementById("zoom"); z.innerHTML = "";
        d.querySelectorAll("img").forEach(j => z.append(j.cloneNode())); z.classList.add("on"); });
      grid.append(d);
    }
  }
}
document.getElementById("zoom").onclick = e => e.currentTarget.classList.remove("on");
sel.onchange = render; document.getElementById("onlykeep").onchange = render;
document.getElementById("save").onclick = () => {
  const text = [...keep].sort().join("\n") + (keep.size ? "\n" : "");
  const a = document.createElement("a"); a.href = URL.createObjectURL(new Blob([text], {type: "text/plain"}));
  a.download = "keep-original.txt"; a.click(); };
count(); render();
</script></body></html>
"""

if __name__ == "__main__":
    sys.exit(main())
