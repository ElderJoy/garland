#!/usr/bin/env python3
"""Build docs/08_palette_preview.html from src/pal/palettes.def (+ WLED candidates from the research survey).

Run: python3 tools/palette_preview.py   — rewrites the page; open it in a browser.
"""
import json
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEF = ROOT / "src/pal/palettes.def"
SURVEY = ROOT / "docs/research/30_effects_survey.md"
# palettes.def as it was before the 2026-11-27 review: the colours each palette came with from its source
SOURCES = ROOT / "tools/palette_sources.def"
# firmware id -> WLED array in the survey, for palettes added in that review
FROM_WLED = {"yelblu_hot": "yelblu_hot_gp", "rewhi": "ib15_gp", "magenta": "BlacK_Blue_Magenta_White_gp",
             "red_reaf": "red_reaf_gp", "fairy_reaf": "fairy_reaf_gp", "temperature": "temperature_gp",
             "toxy_reaf": "toxy_reaf_gp", "sunset": "Sunset_Real_gp"}
OUT = ROOT / "docs/08_palette_preview.html"

LEGACY = "Legacy · ESPurna garland"
TWINKLE = "FastLED · TwinkleFox example"
FASTLED = "FastLED · built-in"
WLED = "WLED v0.14.4"
OWN = "Dmitry · custom palette"

# id -> (origin, meaning, origin note)
META = {
    "rgb": (LEGACY, "Pure red, green and blue in turn: the three LED primaries, nothing in between but blends.", ""),
    "rainbow": (LEGACY, "The full spectrum red → orange → yellow → green → cyan → blue → violet, wrapping back to red.", ""),
    "party": (LEGACY, "Purple, red, orange and yellow, then back through pink to blue. No green at all.", "The same 16 colours as FastLED PartyColors_p."),
    "heat": (LEGACY, "Purple → red → yellow → pale cream: glowing hot metal.", ""),
    "fire": (LEGACY, "Deep maroon rising to red, orange and gold: embers in a fireplace.", ""),
    "blue": (LEGACY, "White, blue and cyan: cold and icy.", ""),
    "sun": (LEGACY, "Five close shades from lemon yellow to orange: warm sunshine.", ""),
    "lime": (LEGACY, "Dark green, then bright lime → yellow → amber.", "Recoloured 2026-11-27."),
    "greens": (LEGACY, "Pale mint down to dark forest green: a fir tree.", ""),
    "pastel": (LEGACY, "Muted green, blue, sand, brick and lavender: soft and calm.", ""),
    "summer": (LEGACY, "Red, pink, orange, yellow, lime, sea green, teal and navy: a beach mix.", ""),
    "autumn": (LEGACY, "Rust, amber, pine green, burgundy, plum and olive brown: autumn leaves.", ""),
    "winter": (LEGACY, "Mauve, cream, frost white, mint, teal, sky blue, slate and midnight: a winter evening.", ""),
    "gaang": (LEGACY, "Saffron, sky blue, brown, sage, mauve and slate. The name likely refers to the hero team of the cartoon “Avatar”.", ""),
    "retro_c9": (TWINKLE, "Old-fashioned C9 incandescent bulbs: mostly red and orange, some green and blue, one yellow.", "Colour data was authored without gamma; the firmware linearises it."),
    "rgw": (TWINKLE, "Mostly red, a short white glint, then green: classic Christmas trio.", ""),
    "holly": (TWINKLE, "Holly-leaf green with one red berry.", ""),
    "candycane": (TWINKLE, "Red and white in equal stripes: a candy cane.", "FastLED calls it RedWhite_p."),
    "fairy": (TWINKLE, "Warm gold fairy lights, with a few half- and quarter-bright spots.", "Was “Fairy Light”; id kept as fairy."),
    "snow": (TWINKLE, "Dim grey-blue with one bright white flake.", ""),
    "ice": (TWINKLE, "Dark navy, a little blue, one icy highlight.", ""),
    "bluewhite": (TWINKLE, "Deep blue with a short white glint.", ""),
    "jul": (WLED, "“Jul” is Swedish for Christmas: red → dark green → green → dark red.", "WLED ib_jul01_gp, from cpt-city ing/xmas."),
    "c9_new": (WLED, "Four solid blocks with hard edges: red, orange, green, blue. C9 bulbs.", "WLED C9_new_gp."),
    "candy": (WLED, "Yellow → orange → purple → deep navy.", "WLED candy_gp, from cpt-city bhw1_04."),
    "lava": (WLED, "Black → dark red → red → orange → yellow → white: a real fire from coals to flame tip.", "WLED calls it “Fire” (lava_gp)."),
    "heat2": (FASTLED, "Black → red → orange → yellow → white in 16 even steps: the palette of the classic Fire 2012 effect.", "FastLED HeatColors_p (a list); converted by Claude into a 16-stop gradient."),
    "red_tide": (WLED, "Alternating bands of red, orange, gold and cream.", "WLED red_tide_gp."),
    "orangery": (WLED, "Oranges and reds alternating with brown.", "WLED Orangery_gp."),
    "icefire": (WLED, "Black → navy → blue → cyan → white: cold fire.", "WLED fierce_ice_gp."),
    "aurora": (WLED, "Navy, then bands of green, back to navy: northern lights.", "WLED Aurora_gp."),
    "semi_blue": (WLED, "Mostly black with a soft blue-violet glow in the middle. Very dark.", "WLED semi_blue_gp."),
    "april_night": (WLED, "Dark navy sky with five narrow coloured flashes: teal, green, amber, orange, pink.", "WLED April_Night_gp."),
    "breeze": (WLED, "Dark teal → teal → light blue → sea teal: an ocean breeze.", "WLED es_ocean_breeze_036_gp, from cpt-city."),
    "rainbow_stripe": (FASTLED, "Eight rainbow colours with black between each one: separated stripes.", "FastLED RainbowStripeColors_p."),
    "yelblu_hot": (WLED, "Near-black violet → dark red → orange → yellow.", "WLED yelblu_hot_gp, recoloured 2026-11-27."),
    "rewhi": (WLED, "Lavender, rose, orange, red, mauve and dusky violet.", "WLED ib15_gp, recoloured 2026-11-27."),
    "magenta": (WLED, "Navy → blue → violet → magenta → white.", "WLED BlacK_Blue_Magenta_White_gp, recoloured 2026-11-27."),
    "red_reaf": (WLED, "Navy → light blue → red → dark red.", "WLED red_reaf_gp."),
    "fairy_reaf": (WLED, "Magenta → turquoise → pale aqua → white.", "WLED fairy_reaf_gp."),
    "temperature": (WLED, "Blue → cyan → green → yellow → orange → red: a thermometer scale.", "WLED temperature_gp."),
    "toxy_reaf": (WLED, "Neon green → purple.", "WLED toxy_reaf_gp."),
    "carousel": (OWN, "Orange, blue, green, pink, sky blue and violet: a bright fairground mix.", "Made on the garland page as custom palette 1; added 2026-11-30."),
    "sunset": (WLED, "Dark red → orange → rose → purple → deep blue: a real sunset.", "WLED Sunset_Real_gp."),
}
GROUPS = {"G_XMAS": "Christmas", "G_WARM": "Warm", "G_COLD": "Cold", "G_GREEN": "Green", "G_COLOR": "Colourful"}


CAND = {
    "C9": "Four solid blocks, red, orange, green, blue: the darker, older version of C9.",
    "C9 2": "Solid blocks of green, blue, red, orange and amber.",
    "Candy2": "Gold and orange glints on near-black brown and blue: ornaments in the dark.",
    "Red Reaf": "Navy → light blue → red → dark red.",
    "Pink Candy": "White, blue and magenta in turn, with a purple dip.",
    "Fairy Reaf": "Magenta → turquoise → pale aqua → white.",
    "Aurora 2": "Green → lime → teal → pink → lilac: a softer, more colourful aurora.",
    "Atlantica": "Navy → blue → green → teal → green: deep sea.",
    "Lite Light": "Almost black with faint grey and violet. Too dim for most effects.",
    "Red Flash": "Black → red → a peach flash → red → black.",
    "Blink Red": "Near-black and dark violet, then pink, purple and blue.",
    "Red Shift": "Plum → dark red → gold → orange → red → black.",
    "Departure": "Dark brown → orange → cream → white → light green → green → dark green.",
    "Tiamat": "Navy → teal → aqua → magenta → purple → aqua → light blue → white.",
    "Sakura": "Red, coral, pink and salmon: cherry blossom.",
    "Temperature": "Blue → cyan → green → yellow → orange → red: a thermometer scale.",
    "Retro Clown": "Orange → red → purple.",
    "Toxy Reaf": "Neon green → purple.",
    "Aqua Flash": "Black → aqua → yellow → white flash → yellow → aqua → black.",
    "Yelblu Hot": "Near-black violet → dark red → orange → yellow.",
    "Sunset": "Dark red → orange → rose → purple → deep blue: a real sunset.",
    "Rewhi": "Lavender, rose, orange, red, mauve and dusky violet.",
    "Red & Blue": "Navy, plum, red, purple and slate: a red and blue mix.",
    "Magenta": "Black → navy → blue → violet → magenta → pink → white.",
}


def parse_def(path=DEF):
    text = path.read_text()
    text = re.sub(r"//[^\n]*", "", text)
    out = []
    for m in re.finditer(r"PAL_(LIST|GRAD)\((.*?)\)\s*(?=PAL_|$)", text, re.S):
        kind, body = m.group(1), m.group(2)
        parts = [p.strip() for p in body.split(",")]
        pid, name, group, flags = parts[0], parts[1].strip('"'), parts[2], parts[3]
        vals = [int(p, 0) for p in parts[4:] if p]
        origin, meaning, note = META.get(pid, ("?", "", ""))
        item = {"id": pid, "name": name, "group": GROUPS.get(group, group), "kind": kind.lower(),
                "bright": "F_BRIGHT" in flags, "pregamma": "F_PREGAMMA" in flags,
                "origin": origin, "meaning": meaning, "note": note, "inFw": True}
        if kind == "LIST":
            item["colors"] = [f"{v:06x}" for v in vals]
        else:
            item["stops"] = [vals[i:i + 4] for i in range(0, len(vals), 4)]
        out.append(item)
    return out


def parse_candidates(have):
    """WLED v0.14.4 gradients listed in the survey (section 4.4) that the firmware does not carry."""
    text = SURVEY.read_text()
    sec = text.split("### 4.4", 1)[1].split("\n###", 1)[0].split("**Further", 1)[0]
    taken = {"ib_jul01_gp", "C9_new_gp", "candy_gp", "lava_gp", "red_tide_gp", "Orangery_gp", "fierce_ice_gp",
             "Aurora_gp", "semi_blue_gp", "April_Night_gp", "es_ocean_breeze_036_gp",
             "yelblu_hot_gp", "ib15_gp", "BlacK_Blue_Magenta_White_gp", "red_reaf_gp", "fairy_reaf_gp", "temperature_gp",
             "toxy_reaf_gp", "Sunset_Real_gp"}
    out = []
    for row in sec.splitlines():
        m = re.match(r"\|\s*([^|]+?)\s*\|\s*`(\w+)`[^|]*\|\s*`([\d,\s]+)`\s*\|\s*([^|]*)\|", row)
        if not m or m.group(2) in taken:
            continue
        vals = [int(v) for v in m.group(3).replace(" ", "").split(",") if v]
        pid = "c_" + re.sub(r"\W+", "_", m.group(1).lower()).strip("_")
        out.append({"id": pid, "name": m.group(1), "group": "Candidate", "kind": "grad", "bright": False,
                    "pregamma": True, "origin": WLED, "meaning": CAND.get(m.group(1), ""), "inFw": False,
                    "note": f"WLED {m.group(2)}. Survey rating: {m.group(4).strip() or '—'}.",
                    "stops": [vals[i:i + 4] for i in range(0, len(vals), 4)]})
    return out


def survey_rows():
    text = SURVEY.read_text()
    sec = text.split("### 4.4", 1)[1].split("\n###", 1)[0].split("**Further", 1)[0]
    for row in sec.splitlines():
        m = re.match(r"\|\s*([^|]+?)\s*\|\s*`(\w+)`[^|]*\|\s*`([\d,\s]+)`\s*\|\s*([^|]*)\|", row)
        if m:
            vals = [int(v) for v in m.group(3).replace(" ", "").split(",") if v]
            yield m, [vals[i:i + 4] for i in range(0, len(vals), 4)]


def add_originals(pals):
    """Attach the source colours to every palette whose colours differ from them (shown by the page's flip)."""
    src = {p["id"]: p for p in parse_def(SOURCES)}
    wled = {m.group(2): stops for m, stops in survey_rows()}
    for p in pals:
        k = "colors" if p["kind"] == "list" else "stops"
        o = src[p["id"]].get(k) if p["id"] in src else wled.get(FROM_WLED.get(p["id"]))
        if o is not None and o != p[k]:
            p["orig"] = o


def main():
    pals = parse_def()
    add_originals(pals)
    missing = [p["id"] for p in pals if p["origin"] == "?"]
    assert not missing, f"no META for {missing}"
    cands = parse_candidates({p["id"] for p in pals})
    page = (ROOT / "tools/palette_preview.tmpl.html").read_text()
    OUT.write_text(page.replace("/*DATA*/", "const PALS=" + json.dumps(pals + cands, ensure_ascii=False) + ";"))
    print(f"{OUT.relative_to(ROOT)}: {len(pals)} in firmware, {len(cands)} candidates, "
          f"{sum('orig' in p for p in pals)} differ from their source")


if __name__ == "__main__":
    main()
