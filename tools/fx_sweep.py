#!/usr/bin/env python3
"""Effect sweep report: every effect at 7 speeds x 7 Effect-slider values, pictured, with a range boxed.

    python3 tools/fx_sweep.py [TABLE.txt] [--mapped] [--out DIR]

Builds tools/fx_sweep.cpp natively, runs it, and writes DIR/index.html plus one picture per effect
(DIR defaults to .pio/sweep). TABLE is a table like docs/11_effect_tuning_proposed.txt (default) or
docs/12_effect_review_0.2.0.txt: its Spd/Eff min-max are boxed, everything outside is dimmed, and a
Verdict column (OK / MINOR / CHANGE), when present, sorts the effects.
--mapped: the grid is page-slider %, mapped onto each effect's range (src/fx/effects_tune.def) as the
garland does, and sound effects hear a synthetic 120 bpm song. Without it the grid is the raw value.
Each cell of a picture: 100 LEDs left to right, 6 s top to bottom at 10 frames per second.
"""
import html, json, re, subprocess, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageEnhance

ROOT = Path(__file__).resolve().parent.parent
PTS = [0, 15, 30, 50, 70, 85, 100]
N, ROWS, SHOW = 100, 120, 60          # LEDs, rows stored per cell, rows shown (6 s)
CW, CH, GAP, LM, TM = N * 2, SHOW, 6, 34, 22   # cells drawn 2x wide so single LEDs stay visible


def build_and_run(out, mapped):
    exe = out / "fx_sweep"
    srcs = [str(p) for p in [ROOT / "tools/fx_sweep.cpp", *sorted((ROOT / "src/fx").glob("*.cpp")),
                             *sorted((ROOT / "src/fx/effects").glob("*.cpp")), *sorted((ROOT / "src/pal").glob("*.cpp"))]]
    subprocess.run(["g++", "-std=gnu++17", "-O2", "-DGARLAND_NATIVE", f"-I{ROOT/'src'}", *srcs, "-o", str(exe)], check=True)
    subprocess.run([str(exe), str(out), "all", *(["mapped", "music"] if mapped else [])], check=True, stderr=subprocess.DEVNULL)


def effects():
    rows = []
    for f in ["basic", "legacy", "batch1", "batch2", "sound", "fun"]:
        for line in open(ROOT / f"src/fx/effects_{f}.def"):
            m = re.match(r'\s*EFFECT\((\w+),\s*\w+,\s*"([^"]*)",\s*(\w+),\s*(\d+)\)', line)
            if m:
                fid, meta, pal, ix = m.groups()
                name, _, rest = meta.partition("@")
                rows.append(dict(id=fid, name=name, lab=(rest.split(";") + [""])[0], pal=pal, dix=round(int(ix) / 2.55)))
    return rows


def ranges(path):
    r, col = {}, None
    num = lambda s, d: int(s) if s.isdigit() else d
    for line in open(path):
        c = [x.strip() for x in line.split("|")]
        if col is None:
            if "Spd min" in c:
                col = {h: k for k, h in enumerate(c)}
            continue
        m = re.search(r"\((\w+)\)", c[1]) if len(c) > col["Comment"] else None
        if not m:
            continue
        r[m.group(1)] = dict(s=(num(c[col["Spd min"]], 0), num(c[col["Spd max"]], 100)),
                             i=(num(c[col["Eff min"]], 0), num(c[col["Eff max"]], 100)),
                             none=c[col["Eff min"]] == "—", note=" | ".join(c[col["Comment"]:]).strip(),
                             verdict=c[col["Verdict"]] if "Verdict" in col else None)
    return r


def sheet(out, fid, rg):
    raw = (out / f"{fid}.rgb").read_bytes()
    blk = N * ROWS * 3
    W, H = LM + 7 * (CW + GAP), TM + 7 * (CH + GAP)
    im = Image.new("RGB", (W, H), (14, 15, 20))
    d = ImageDraw.Draw(im)
    for c, p in enumerate(PTS):
        d.text((LM + c * (CW + GAP) + CW // 2 - 8, 5), f"{p}%", fill=(150, 152, 170))
    for r, s in enumerate(PTS):
        d.text((4, TM + r * (CH + GAP) + CH // 2 - 6), f"{s}%", fill=(150, 152, 170))
        for c, i in enumerate(PTS):
            k = r * 7 + c
            cell = Image.frombytes("RGB", (N, ROWS), raw[k * blk:(k + 1) * blk]).crop((0, 0, N, SHOW)).resize((CW, CH), Image.NEAREST)
            ok = rg is None or (rg["s"][0] <= s <= rg["s"][1] and (rg["none"] or rg["i"][0] <= i <= rg["i"][1]))
            if not ok:
                cell = ImageEnhance.Brightness(cell).enhance(0.22)
            im.paste(cell, (LM + c * (CW + GAP), TM + r * (CH + GAP)))
    if rg:
        rs = [r for r, s in enumerate(PTS) if rg["s"][0] <= s <= rg["s"][1]]
        cs = list(range(7)) if rg["none"] else [c for c, i in enumerate(PTS) if rg["i"][0] <= i <= rg["i"][1]]
        if rs and cs:
            x0, y0 = LM + cs[0] * (CW + GAP) - 3, TM + rs[0] * (CH + GAP) - 3
            x1, y1 = LM + cs[-1] * (CW + GAP) + CW + 2, TM + rs[-1] * (CH + GAP) + CH + 2
            d.rectangle((x0, y0, x1, y1), outline=(255, 196, 92), width=2)
    im.save(out / f"{fid}.jpg", quality=82)


KINDS = {False: dict(fix="Needs a code change", steps="Stepped slider", range="Range only"),
         True: dict(fix="Change", steps="Minor", range="OK")}


def kind(r):
    if r.get("verdict"):
        return dict(CHANGE="fix", MINOR="steps").get(r["verdict"], "range")
    note = r["note"]
    if re.search(r"BUG|Remap|broken|changes almost nothing|only works|hide it|Not tested|cannot judge|Very dim", note):
        return "fix"
    if re.search(r"stepped|look the same|only 2 steps", note):
        return "steps"
    return "range"


def main():
    args = sys.argv[1:]
    out = Path(args[args.index("--out") + 1]) if "--out" in args else ROOT / ".pio/sweep"
    mapped = "--mapped" in args
    pos = [a for i, a in enumerate(args) if not a.startswith("--") and (i == 0 or args[i - 1] != "--out")]
    rpath = Path(pos[0]) if pos else ROOT / "docs/11_effect_tuning_proposed.txt"
    out.mkdir(parents=True, exist_ok=True)
    build_and_run(out, mapped)
    rg = ranges(rpath)
    review = any(v["verdict"] for v in rg.values())
    names = KINDS[review]
    find = {"fix": [], "steps": []}
    M = {}
    for line in open(out / "metrics.jsonl"):
        j = json.loads(line)
        M[(j["id"], j["s"], j["i"])] = j
    cards = []
    for e in effects():
        r = rg.get(e["id"])
        sheet(out, e["id"], r)
        k = kind(r) if r else "range"
        if k in find and r["note"]:
            find[k].append(f'<li><b>{html.escape(e["name"])}</b>: {html.escape(r["note"])}</li>')
        keep = "keep " if review else ""
        rng = "" if not r else (f'<span><b>{keep}Speed</b> {r["s"][0]}–{r["s"][1]}%</span>' +
                                ('<span><b>Effect</b> no slider</span>' if r["none"] else f'<span><b>{html.escape(e["lab"] or "Effect")}</b> {r["i"][0]}–{r["i"][1]}%</span>'))
        m = M[(e["id"], 50, 50)]
        cards.append(f'''<article class="fx k-{k}" data-k="{k}" data-q="{html.escape((e["name"] + " " + e["id"]).lower())}">
<header><h2>{html.escape(e["name"])}</h2><code>{e["id"]}</code><i class="chip c-{k}">{names[k]}</i></header>
<div class="rng">{rng}<span class="dim">palette {e["pal"]} · Effect default {e["dix"]}%</span></div>
<p>{html.escape(r["note"]) if r else ""}</p>
<figure><img loading="lazy" src="{e["id"]}.jpg" alt="{html.escape(e["name"])}: 7 speeds by 7 Effect values" width="{LM + 7 * (CW + GAP)}" height="{TM + 7 * (CH + GAP)}"></figure>
<div class="met">at 50 / 50: lit {m["lit"]:.0f}% · brightness {m["bri"]:.0f}% · abrupt changes {m["jump"]:.0f}% · swings {m["peaks"]:.1f}/s per LED</div>
</article>''')
    tmpl = (ROOT / "tools/fx_sweep.tmpl.html").read_text()
    counts = {k: sum(1 for c in cards if f'data-k="{k}"' in c) for k in ("fix", "steps", "range")}
    grid = ("page-slider positions 0, 15, 30, 50, 70, 85, 100 %, mapped onto each effect's range as the garland does "
            "(sound effects hear a synthetic 120 bpm song)" if mapped else
            "raw speeds 0, 15, 30, 50, 70, 85, 100 % and the same seven raw Effect values")
    box = "the part of each slider worth keeping" if review else "the proposed range"
    page = tmpl
    for key, val in {"CARDS": "\n".join(cards), "RANGES": html.escape(rpath.name), "GRID": grid, "BOX": box,
                     "FIX_H": names["fix"], "STEPS_H": names["steps"], "RANGE_H": names["range"],
                     "FIX_LIST": "\n".join(find["fix"]) or "<li>None.</li>", "STEPS_LIST": "\n".join(find["steps"]) or "<li>None.</li>",
                     "N_FIX": str(counts["fix"]), "N_STEPS": str(counts["steps"]), "N_RANGE": str(counts["range"]),
                     "TITLE": "Effect review " + (re.search(r"\d+\.\d+\.\d+", rpath.name) or [""])[0] if review else "Effect sweep"}.items():
        page = page.replace("{{" + key + "}}", val)
    (out / "index.html").write_text(page)
    for f in out.glob("*.rgb"):
        f.unlink()
    print(f"{len(cards)} effects → {out/'index.html'}")


if __name__ == "__main__":
    main()
