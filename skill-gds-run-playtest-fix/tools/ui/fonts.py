#!/usr/bin/env python3
"""A self-contained library of subsetted OFL/Apache typefaces for game UI, stored as text.

Run it as a small command line tool:

    tools/fonts.py list [--tag sci-fi] [--role body] [--pixel]
    tools/fonts.py show cinzel-bold
    tools/fonts.py suggest --brief "gothic ruins at night, dark fantasy survivorlike"
    tools/fonts.py check --project game
    tools/fonts.py specimen --fonts cinzel-bold,alegreya-sans,alegreya-sans-bold --title "ASHEN CRYPT" --out /tmp/spec.png
    tools/fonts.py install cinzel-bold alegreya-sans alegreya-sans-bold --dest game/fonts

suggest ranks every face against the words in the brief, using tags, synonyms and
the "reads as" notes, then prints display + body + numbers trios with a short
reason for each. specimen draws title / HUD numerals / menu / paragraph for each
face, on dark and light halves, through headless Godot (gdimage.py), so you can
look at the faces before committing. install decodes faces into <dest>/files/ as
ordinary project resources that the exporter packs, writes LICENSES.txt and
<dest>/font_loader.gd, and prints the GDScript lines that use them. Only the
standard library is needed, plus the Godot binary for specimen.
"""

# Standard library only.
import argparse
import base64
import json
import os
import re
import struct
import sys
import zlib
from collections.abc import Callable, Generator, Iterable, Mapping
from typing import NoReturn, TypedDict

HERE = os.path.dirname(os.path.abspath(__file__))
PACK = os.path.join(HERE, "fontpack")
CATALOG = os.path.join(HERE, "catalog.json")

# A brief word implies these catalog tags. The mapping stays small on purpose;
# a word also matches a catalog tag directly, without going through this table.
SYN = {
    "underwater": "sci-fi clean",
    "neon-lit": "neon",
    "grim": "grimdark",
    "dark": "dark-fantasy gothic",
    "platformer": "platformer",
    "defense": "strategy",
    "tower": "strategy",
    "strategy": "strategy",
    "rpg": "rpg",
    "roguelike": "roguelike",
    "survivorlike": "survivorlike",
    "rock": "rock",
    "metal": "metal",
    "sim": "simulation",
    "simulator": "simulation",
    "pilot": "aviation cockpit",
    "flight": "aviation",
    "aviation": "aviation",
    "abstract": "abstract minimal",
    "clean": "clean",
    "minimal": "minimal clean",
    "epic": "epic",
    "fantasy": "fantasy",
    "medieval": "medieval",
    "gothic": "gothic",
    "romance": "romance",
    "luxury": "luxury elegant",
    "elegant": "elegant",
    "fairytale": "fairy-tale storybook",
    "book": "storybook book",
    "storybook": "storybook",
    "sketch": "sketch handwritten",
    "notebook": "notes handwritten",
    "diary": "diary",
    "journal": "journal handwritten",
    "diner": "diner retro 50s",
    "summer": "summer",
    "island": "island",
    "tropical": "tropical",
    "beach": "beach surf",
    "skate": "skate",
    "punk": "punk",
    "graffiti": "graffiti",
    "street": "street urban",
    "urban": "urban",
    "city": "city urban",
    "factory": "factory industrial",
    "industrial": "industrial",
    "steampunk": "victorian industrial",
    "victorian": "victorian",
    "jazz": "jazz",
    "deco": "art-deco",
    "1920s": "1920s art-deco",
    "70s": "70s",
    "80s": "80s",
    "neon": "neon",
    "computer": "computer",
    "terminal": "terminal",
    "crt": "crt",
    "snes": "snes 16-bit",
    "nes": "nes 8-bit",
    "arcade": "arcade",
    "16-bit": "16-bit pixel",
    "8bit": "8-bit pixel",
    "8-bit": "8-bit pixel",
    "retro": "retro",
    "pixel": "pixel retro",
    "brawler": "brawler",
    "hero": "superhero",
    "superhero": "superhero comic",
    "comic": "comic",
    "cartoon": "cartoon",
    "toy": "toy",
    "party": "party",
    "mobile": "mobile casual",
    "casual": "casual",
    "candy": "candy",
    "match": "puzzle casual mobile",
    "puzzle": "puzzle casual",
    "kids": "kids",
    "cute": "cute kids",
    "garden": "cozy farm",
    "farming": "farm cozy",
    "farm": "farm cozy",
    "cozy": "cozy",
    "dojo": "dojo martial-arts",
    "kung": "martial-arts",
    "japan": "japanese",
    "ninja": "ninja japanese",
    "samurai": "samurai japanese",
    "boxing": "sports fighting",
    "fighting": "fighting martial-arts",
    "sport": "sports",
    "basketball": "sports",
    "soccer": "sports",
    "football": "sports",
    "speed": "speed racing",
    "kart": "racing cartoon arcade",
    "car": "racing cars",
    "race": "racing",
    "racing": "racing speed",
    "tank": "military",
    "ww2": "ww2 military stencil",
    "tactical": "tactical military",
    "soldier": "military",
    "army": "military army",
    "war": "military war",
    "spy": "spy cold-war",
    "mystery": "mystery",
    "detective": "detective mystery noir",
    "noir": "noir detective",
    "carnival": "carnival circus",
    "circus": "circus carnival",
    "saloon": "saloon western",
    "desert": "western frontier",
    "wild": "western frontier",
    "cowboy": "western cowboy",
    "treasure": "pirate map",
    "ocean": "pirate surf",
    "sea": "pirate",
    "pirate": "pirate",
    "survival": "survival-horror",
    "blood": "blood horror",
    "scary": "horror",
    "spooky": "spooky halloween",
    "ghost": "spooky haunted",
    "haunted": "haunted horror spooky",
    "zombie": "zombie horror",
    "eldritch": "lovecraft horror occult",
    "lovecraft": "lovecraft horror",
    "cult": "occult folk-horror",
    "occult": "occult",
    "witch": "witch occult",
    "fairy": "fairy fairy-tale",
    "elves": "elven fantasy",
    "elf": "elven fantasy",
    "celtic": "celtic",
    "egypt": "ancient mythology",
    "greece": "greek classical",
    "rome": "roman classical",
    "viking": "runic epic",
    "norse": "runic mythology epic",
    "mythic": "mythology epic",
    "myth": "mythology",
    "temple": "temple classical",
    "ruins": "ancient",
    "hell": "hell demon",
    "demon": "demon hell metal",
    "vampire": "vampire gothic",
    "souls-like": "dark-fantasy grimdark",
    "souls": "dark-fantasy grimdark",
    "undead": "dark-fantasy horror gothic",
    "crypt": "gothic dark-fantasy horror",
    "sword": "sword medieval",
    "magic": "magic fantasy",
    "mage": "magic fantasy",
    "wizard": "magic fantasy",
    "castle": "medieval castle",
    "knight": "medieval knight",
    "dragon": "fantasy epic",
    "dungeon": "dungeon fantasy medieval",
    "vaporwave": "neon 80s retro",
    "synthwave": "synthwave neon 80s",
    "bullet": "shmup arcade",
    "shooter": "shooter",
    "shmup": "arcade shmup",
    "drone": "drone tech",
    "mech": "mech military",
    "spaceship": "sci-fi space starship",
    "starship": "sci-fi space",
    "station": "sci-fi space industrial",
    "science": "lab sci-fi",
    "laboratory": "lab",
    "portal": "portal lab din",
    "futuristic": "sci-fi",
    "future": "futuristic sci-fi",
    "hacker": "hacker terminal",
    "cyberpunk": "cyber neon sci-fi",
    "robot": "sci-fi robot mech",
    "alien": "sci-fi",
    "galaxy": "sci-fi space",
    "space": "sci-fi space",
}
# Words that carry no signal about the brief and are dropped before scoring.
STOP = set(
    "genre mood feel like theme style set games game to for with on in of or and the at an a".split()
)
ROLE_PRIOR = {
    "numeric": ("numeric",),
    "body": ("body",),
    "display": ("display",),
}


def die(msg: str) -> NoReturn:
    print(f"ERROR {msg}")
    sys.exit(2)


def load_catalog():
    with open(CATALOG, encoding="utf-8") as handle:
        payload = json.load(handle)
    return payload["faces"]


def by_id(faces):
    return {face["id"]: face for face in faces}


_PACKS = {}


def font_bytes(face):
    chunks = {}
    for pack_name in face["packs"]:
        if pack_name not in _PACKS:
            table = {}
            with open(os.path.join(PACK, pack_name)) as handle:
                for line in handle:
                    face_id, part_no, blob = line.rstrip("\n").split("\t")
                    table.setdefault(face_id, {})[int(part_no)] = blob
            _PACKS[pack_name] = table
        chunks.update(_PACKS[pack_name].get(face["id"], {}))
    joined = "".join(chunks[i] for i in sorted(chunks))
    return zlib.decompress(base64.b64decode(joined))


def words(text: str) -> list[str]:
    found = []
    for token in re.findall(r"[a-z0-9][a-z0-9\-]*", text.lower()):
        if token in STOP:
            continue
        found.append(token)
        if len(token) > 3 and token.endswith("s"):
            found.append(token[:-1])
        if "-" in token:
            found.extend(token.split("-"))
    return found


def expand(ws: Iterable[str]) -> dict[str, int]:
    weights = {}
    for word in ws:
        weights[word] = max(weights.get(word, 0), 3)
        for tag in SYN.get(word, "").split():
            weights[tag] = max(weights.get(tag, 0), 2)
    return weights


def score(face, wanted):
    face_tags = set(face["tags"])
    reads = set(re.findall(r"[a-z0-9\-]+", face["reads"].lower()))
    total, matched = 0.0, []
    for tag, weight in wanted.items():
        if tag in face_tags:
            total += weight
            matched.append(tag)
        elif any(
            tag == part for tag_in_face in face_tags for part in tag_in_face.split("-")
        ):
            total += weight * 0.5
            matched.append(tag)
    for tag in wanted:
        if tag in reads and tag not in matched:
            total += 0.5
            matched.append(tag)
    return total, matched


def summary(face: Mapping[str, object]) -> str:
    notes = []
    if face.get("pixel"):
        notes.append(f"pixel {face['pixel_native_px']}px")
    if face.get("tabular_digits"):
        notes.append("tabular digits")
    elif face.get("tnum"):
        notes.append("tnum")
    if face.get("caps_only"):
        notes.append("caps only")
    return ", ".join(notes)


def cmd_list(a: argparse.Namespace) -> None:
    catalog = load_catalog()
    shown = 0
    for face in catalog:
        if a.tag and a.tag not in face["tags"]:
            continue
        if a.role and a.role not in face["roles"]:
            continue
        if a.pixel and not face.get("pixel"):
            continue
        detail = summary(face)
        line = f"{face['id']:22s} {face['family'][:20]:20s} {'/'.join(face['roles']):24s} {face['reads'][:70]}"
        if detail:
            line += f" [{detail}]"
        print(line)
        shown += 1
    print(
        f"FONTS listed={shown} of {len(catalog)}  (filters: --tag, --role display|heading|body|numeric, --pixel)"
    )


def cmd_show(a: argparse.Namespace) -> None:
    lookup = by_id(load_catalog())
    for face_id in a.ids:
        face = lookup.get(face_id) or die(f"unknown font id {face_id}")
        visible = {k: v for k, v in face.items() if k not in ("packs",)}
        print(json.dumps(visible, ensure_ascii=False))


def numeric_ok(f):
    return "numeric" in f["roles"] and (f.get("tabular_digits") or f.get("tnum"))


def jitter(title: str, fid: str, amp: float) -> float:
    """A stable pseudo-random bonus in [0, amp) derived from the game title.

    Games that share a brief do not all land on the same faces, while genuinely
    strong matches still come out on top.
    """
    if title:
        key = f"{title.strip().lower()}|{fid}".encode()
        return amp * zlib.crc32(key) / 0xFFFFFFFF
    return 0.0


def cmd_suggest(a: argparse.Namespace) -> None:  # noqa: C901
    catalog = load_catalog()
    lookup = by_id(catalog)
    weights = expand(words(a.brief))
    if not weights:
        die("empty brief")
    rated = {face["id"]: score(face, weights) for face in catalog}
    pixel_wanted = any(
        tag in weights for tag in ("pixel", "8-bit", "16-bit", "nes", "snes")
    )

    def rank(role, pool=None, bonus=None):
        ranked = []
        for face in pool or catalog:
            if role not in face["roles"]:
                continue
            if (face.get("pixel") or "pixel" in face["tags"]) and not pixel_wanted:
                continue
            pts, hits = rated[face["id"]]
            pts += (bonus or {}).get(face["id"], 0)
            ranked.append((pts, face["id"], hits))
        ranked.sort(key=lambda entry: (-entry[0], entry[1]))
        if a.title and ranked and ranked[0][0] > 0:
            # Any face within reach of the best is a fair pick: order by title.
            close = [entry for entry in ranked if entry[0] >= 0.5 * ranked[0][0]]
            reshuffled = sorted(
                close,
                key=lambda entry: (
                    jitter(a.title, lookup[entry[1]]["family"], 1.0),
                    -entry[0],
                ),
            )
            ranked = reshuffled + ranked[len(close) :]
        return ranked

    picked, seen_families = [], set()
    for pts, face_id, hits in rank("display"):
        family = lookup[face_id]["family"]
        if family in seen_families or pts <= 0:
            continue
        seen_families.add(family)
        picked.append((pts, face_id, hits))
        if len(picked) == a.n:
            break
    if not picked:
        print(
            "SUGGEST no thematic match; neutral fallback below. Add setting/era/material/genre words to --brief."
        )
        fallbacks = [(0, "bebas", []), (0, "cinzel-bold", []), (0, "orbitron", [])]
        picked = fallbacks[: a.n]
    print(f"SUGGEST brief_tags={','.join(sorted(weights))}")
    for i, (pts, display_id, hits) in enumerate(picked, 1):
        display = lookup[display_id]
        bonus = dict.fromkeys(display["pairs"], 4)
        body = next(
            (
                face_id
                for _, face_id, _ in rank("body", bonus=bonus)
                if lookup[face_id]["family"] != display["family"]
            ),
            "inter",
        )
        body_face = lookup[body]
        # Numbers: the display face itself when its digits are steady; otherwise
        # a body sibling or pair with tabular digits.
        numeric_pool = [face for face in catalog if numeric_ok(face)]
        number_bonus = dict.fromkeys(display["pairs"] + body_face["pairs"], 4)
        number_bonus.update({display_id: 6, body: 5})
        for face in numeric_pool:
            if face["family"] in (display["family"], body_face["family"]):
                number_bonus[face["id"]] = number_bonus.get(face["id"], 0) + 3
        number = next(
            (
                face_id
                for _, face_id, _ in rank(
                    "numeric", pool=numeric_pool, bonus=number_bonus
                )
            ),
            "jetbrainsmono-bold",
        )
        why = (
            f"matches {','.join(hits[:5]) or 'fallback'}; "
            f"display reads as {display['reads'].split(';')[0]}"
        )
        if display.get("caps_only"):
            why += "; caps-only: titles/short labels, never sentences"
        print(
            f"{i}. display={display_id}  body={body}  numbers={number}   (score {pts:.1f})"
        )
        print(
            f"   why: {why}. body: {body_face['reads'].split(';')[0]}. "
            f"numbers: {summary(lookup[number]) or 'proportional'}"
        )
    top = picked[0][1]
    top_face = lookup[top]
    body = next(
        (
            face_id
            for _, face_id, _ in rank("body", bonus=dict.fromkeys(top_face["pairs"], 4))
            if lookup[face_id]["family"] != top_face["family"]
        ),
        "inter",
    )
    ids = ",".join(entry[1] for entry in picked[:4])
    nxt = (
        f"NEXT python3 {os.path.relpath(__file__)} specimen --fonts {ids},{body} "
        f'--title "{a.title or "YOUR TITLE"}" --out /tmp/fonts_spec.png'
    )
    print(nxt)
    print(
        "Next: open the PNG, pick ONE display + ONE body (+ numbers), and run install with those ids."
    )


# --------------------------------------------------------------------------- specimen

PARA = "The gate opens at dusk. Gather three relics, keep your torch lit, and reach the tower before the bell tolls twelve. Press E to interact."


_CMAPS = {}
FALLBACK_IDS = ("symbols", "symbols-b")
# What the engine's bundled font (Godot 4: Open Sans SemiBold, cmap taken from the
# 4.6 binary's font) covers out of the characters games actually use: Latin letters
# with accents, Cyrillic, digits, punctuation, en/em dashes, quotes, daggers,
# bullet, ellipsis, primes, euro and trademark. Arrows, stars, hearts, shapes,
# dingbats and emoji are outside it.
DEFAULT_FONT_SAFE = (
    {
        0x2122,
        0x20AC,
        0x203A,
        0x2039,
        0x2033,
        0x2032,
        0x2030,
        0x2026,
        0x2022,
        0x2021,
        0x2020,
        0x201E,
        0x201D,
        0x201C,
        0x201B,
        0x201A,
        0x2019,
        0x2018,
        0x2017,
        0x2015,
        0x2014,
        0x2013,
    }
    | set(range(0x400, 0x460))
    | set(range(0xA0, 0x180))
    | set(range(0x20, 0x7F))
)


def sfnt_cmap(data: bytes) -> set[int]:
    """Code points a TTF/OTF maps to a real glyph, using only stdlib struct.

    The subtable preference order matches fontTools' getBestCmap.
    """
    base = struct.unpack(">I", data[12:16])[0] if data[:4] == b"ttcf" else 0
    table_count = struct.unpack(">H", data[base + 4 : base + 6])[0]
    cmap_off = None
    for i in range(table_count):
        tag, _checksum, offset, _length = struct.unpack(
            ">4sIII", data[base + 12 + 16 * i : base + 28 + 16 * i]
        )
        if tag == b"cmap":
            cmap_off = offset
    if cmap_off is None:
        return set()
    sub_count = struct.unpack(">H", data[cmap_off + 2 : cmap_off + 4])[0]
    subtables: dict[tuple[int, int], int] = {}
    for i in range(sub_count):
        platform, encoding, offset = struct.unpack(
            ">HHI", data[cmap_off + 4 + 8 * i : cmap_off + 12 + 8 * i]
        )
        subtables.setdefault((platform, encoding), cmap_off + offset)
    preference = (
        (3, 10),
        (0, 6),
        (0, 4),
        (3, 1),
        (0, 3),
        (0, 2),
        (0, 1),
        (0, 0),
        (3, 0),
    )
    for candidate in preference:
        if candidate in subtables:
            return _cmap_sub(data, subtables[candidate])
    return set()


def _cmap_sub(d: bytes, o: int) -> set[int]:  # noqa: C901
    fmt = struct.unpack(">H", d[o : o + 2])[0]
    covered = set()
    if fmt == 4:
        seg_bytes = struct.unpack(">H", d[o + 6 : o + 8])[0]
        seg = seg_bytes // 2
        end_codes = struct.unpack(">%dH" % seg, d[o + 14 : o + 14 + seg_bytes])
        start_codes = struct.unpack(
            ">%dH" % seg, d[o + 16 + seg_bytes : o + 16 + 2 * seg_bytes]
        )
        deltas = struct.unpack(
            ">%dh" % seg, d[o + 16 + 2 * seg_bytes : o + 16 + 3 * seg_bytes]
        )
        range_pos = o + 16 + 3 * seg_bytes
        range_offsets = struct.unpack(
            ">%dH" % seg, d[range_pos : range_pos + seg_bytes]
        )
        for i in range(seg):
            for code in range(start_codes[i], end_codes[i] + 1):
                if code == 0xFFFF:
                    continue
                if range_offsets[i] == 0:
                    glyph = (code + deltas[i]) & 0xFFFF
                else:
                    glyph_pos = (
                        range_pos
                        + 2 * i
                        + range_offsets[i]
                        + 2 * (code - start_codes[i])
                    )
                    if glyph_pos + 2 <= len(d):
                        glyph = struct.unpack(">H", d[glyph_pos : glyph_pos + 2])[0]
                    else:
                        glyph = 0
                    if glyph:
                        glyph = (glyph + deltas[i]) & 0xFFFF
                if glyph:
                    covered.add(code)
    elif fmt in (12, 13):
        group_count = struct.unpack(">I", d[o + 12 : o + 16])[0]
        for i in range(group_count):
            lo, hi, glyph = struct.unpack(">III", d[o + 16 + 12 * i : o + 28 + 12 * i])
            if fmt == 13:
                if glyph == 0:
                    continue
                covered.update(range(lo, hi + 1))
            elif glyph:
                covered.update(range(lo, hi + 1))
            else:
                covered.update(range(lo + 1, hi + 1))
    elif fmt == 6:
        first, count = struct.unpack(">HH", d[o + 6 : o + 10])
        glyphs = struct.unpack(">%dH" % count, d[o + 10 : o + 10 + 2 * count])
        covered.update(first + i for i, glyph in enumerate(glyphs) if glyph)
    elif fmt == 0:
        covered.update(i for i, glyph in enumerate(d[o + 6 : o + 262]) if glyph)
    return covered


def cmap_of(face: Mapping[str, object]) -> set[int]:
    key = face["id"]
    if key not in _CMAPS:
        _CMAPS[key] = sfnt_cmap(font_bytes(face))
    return _CMAPS[key]


LABEL_FONTS = (
    "/usr/share/fonts/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
)


def godot_fonts(idx, ids, work):
    """Decode faces (plus the symbol fallbacks) into work/ and describe them for gdimage.gd."""
    manifest = {
        "label": {
            "path": next(
                (candidate for candidate in LABEL_FONTS if os.path.exists(candidate)),
                "",
            )
        }
    }
    ordered = list(dict.fromkeys(list(ids) + list(FALLBACK_IDS)))
    for face_id in ordered:
        face = idx[face_id]
        target = os.path.join(work, "f_" + face["file"])
        with open(target, "wb") as handle:
            handle.write(font_bytes(face))
        manifest[face_id] = {"path": target, "pixel": bool(face.get("pixel"))}
        if face_id not in FALLBACK_IDS:
            manifest[face_id]["fallbacks"] = list(FALLBACK_IDS)
    return manifest


def cmd_specimen(a):
    import shutil

    sys.path.insert(0, HERE)
    sys.dont_write_bytecode = True  # keep __pycache__ out of skill/tools
    import gdimage

    catalog = load_catalog()
    lookup = by_id(catalog)
    if a.tag:
        wanted = [face["id"] for face in catalog if a.tag in face["tags"]]
    else:
        wanted = [x.strip() for x in (a.fonts or "").split(",") if x.strip()]
    if not wanted:
        die("give --fonts a,b,c or --tag <tag>")
    for face_id in wanted:
        if face_id not in lookup:
            die(f"unknown font id {face_id} (see: fonts.py list)")
    workdir = gdimage.tmpdir()
    try:
        manifest = godot_fonts(lookup, wanted, workdir)
        if a.compact:
            return compact_sheet(a, lookup, wanted, manifest, workdir, gdimage)
        return full_sheet(a, lookup, wanted, manifest, workdir, gdimage)
    except gdimage.GodotError as err:
        die(f"specimen needs headless Godot: {err}")
    finally:
        shutil.rmtree(workdir, ignore_errors=True)


def full_sheet(a, idx, ids, fonts, work, gdimage):
    """Draw title / HUD numerals / menu / paragraph per face on dark and light halves.

    Headless Godot draws the text with the same FontFile plus symbol fallbacks
    the game will end up using.
    """
    width, half = 1600, 800
    margin = 24
    paragraph = a.text or PARA
    layouts = []
    for face_id in ids:
        face = idx[face_id]
        pixel_px = face.get("pixel") and face.get("pixel_native_px")
        if pixel_px:
            multiple = max(1, int(56 // pixel_px))
            size_map = {
                "title": int(round(pixel_px * multiple)),
                "hud": int(round(pixel_px * max(1, int(28 // pixel_px)))),
                "menu": int(round(pixel_px * max(1, int(24 // pixel_px)))),
                "para": int(round(pixel_px * max(1, int(18 // pixel_px)))),
            }
        else:
            size_map = {"title": 56, "hud": 30, "menu": 26, "para": 19}
        layouts.append((face, size_map, bool(pixel_px)))
    measure_items = [
        {
            "font": face["id"],
            "size": size_map["para"],
            "text": paragraph,
            "wrap": half - 2 * margin,
        }
        for face, size_map, _ in layouts
    ]
    measure_ops = [{"op": "measure", "items": measure_items}]
    measured = gdimage.run(
        {"ops": measure_ops, "fonts": fonts}, work, getattr(a, "godot", None)
    )[0]["items"]
    block_heights = []
    for (_face, size_map, _pixel), measure in zip(layouts, measured):
        block_heights.append(
            margin
            + 20
            + size_map["title"] * 1.35
            + size_map["hud"] * 1.5
            + size_map["menu"] * 1.6
            + len(measure["lines"]) * size_map["para"] * 1.4
            + margin
        )
    total_h = int(sum(block_heights)) + 10
    draw_items = [
        {
            "t": "rect",
            "x": width // 2,
            "y": 0,
            "w": width - half + 1,
            "h": total_h + 1,
            "color": [236, 230, 216],
        }
    ]
    cursor = 0
    notes = []
    for (face, size_map, pixel), height, measure in zip(
        layouts, block_heights, measured
    ):
        title = a.title.upper() if face.get("caps_only") else a.title
        hud = "SCORE 0123456789  \u00d73  \u2605 \u2665 12:07"
        menu = "\u25b6 PLAY     Options     Quit"
        everything = title + hud + menu + paragraph
        face_cmap = cmap_of(face)
        need_fallback = sorted(
            {c for c in everything if not c.isspace() and ord(c) not in face_cmap}
        )
        missing = [
            c
            for c in need_fallback
            if not any(ord(c) in cmap_of(idx[s]) for s in FALLBACK_IDS)
        ]
        for left, main_color, dim, accent in (
            (0, (240, 236, 226), (150, 156, 170), (255, 200, 90)),
            (half, (24, 22, 28), (110, 100, 90), (170, 60, 30)),
        ):
            yy = cursor + margin
            pixel_note = ""
            if pixel:
                pixel_note = (
                    f", pixel {face['pixel_native_px']}px "
                    f"x{size_map['title'] // int(face['pixel_native_px'])}"
                )
            label = f"{face['id']}  ({face['family']}, {'/'.join(face['roles'])}{pixel_note})"
            draw_items.append(
                {
                    "t": "text",
                    "x": left + margin,
                    "y": yy,
                    "size": 13,
                    "font": "label",
                    "color": list(dim),
                    "text": label,
                }
            )
            yy += 20
            for text, key, color, step in (
                (title, "title", accent, 1.35),
                (hud, "hud", main_color, 1.5),
                (menu, "menu", main_color, 1.6),
            ):
                draw_items.append(
                    {
                        "t": "text",
                        "x": left + margin,
                        "y": yy,
                        "size": size_map[key],
                        "font": face["id"],
                        "color": list(color),
                        "text": text,
                    }
                )
                yy += size_map[key] * step
            for line in measure["lines"]:
                draw_items.append(
                    {
                        "t": "text",
                        "x": left + margin,
                        "y": yy,
                        "size": size_map["para"],
                        "font": face["id"],
                        "color": list(dim if left == 0 else main_color),
                        "text": line,
                    }
                )
                yy += size_map["para"] * 1.4
        cursor += height
        draw_items.append(
            {
                "t": "rect",
                "x": 0,
                "y": int(cursor - 2),
                "color": [90, 90, 100],
                "w": width,
                "h": 1,
            }
        )
        note = f"{face['id']}"
        if need_fallback:
            note += f" fallback:{''.join(need_fallback)}"
        if missing:
            note += f" MISSING:{''.join(missing)}"
        notes.append(note)
    out_path = os.path.abspath(a.out)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    render_ops = [
        {
            "op": "render",
            "w": width,
            "h": total_h,
            "bg": [20, 22, 28],
            "items": draw_items,
            "out": out_path,
        }
    ]
    gdimage.run({"ops": render_ops, "fonts": fonts}, work, getattr(a, "godot", None))
    print(
        f"SPECIMEN out={a.out} size={width}x{total_h} fonts={len(ids)}  "
        + "  ".join(notes)
    )
    print(
        "fallback = drawn by the bundled symbol font (install adds it as FontFile.fallbacks); MISSING = tofu, change the text."
    )
    print(
        "LOOK at the PNG now (read the image file). Judge at HUD and paragraph sizes, not only the title."
    )


def compact_sheet(a, idx, ids, fonts, work, gdimage):
    columns, col_w, row_h = 2, 800, 64
    row_count = (len(ids) + columns - 1) // columns
    digits_sample = "0123456789"
    entries = []
    for face_id in ids:
        face = idx[face_id]
        pixel_px = face.get("pixel") and face["pixel_native_px"]
        size = int(pixel_px * max(1, int(32 // pixel_px))) if pixel_px else 32
        entries.append(
            (face_id, face, size, a.title.upper() if face.get("caps_only") else a.title)
        )
    measure_items = [
        {"font": face_id, "size": size, "text": title}
        for face_id, face, size, title in entries
    ]
    measured = gdimage.run(
        {"ops": [{"op": "measure", "items": measure_items}], "fonts": fonts},
        work,
        getattr(a, "godot", None),
    )[0]["items"]
    draw_items = []
    for i, ((face_id, face, size, title), measure) in enumerate(zip(entries, measured)):
        x, y = (i // row_count) * col_w, (i % row_count) * row_h
        cell_x = x + 12
        label_y = y + 4
        draw_items.append(
            {
                "t": "text",
                "x": cell_x,
                "y": label_y,
                "size": 13,
                "font": "label",
                "color": [140, 146, 160],
                "text": f"{face_id}  ({face['family']})",
            }
        )
        draw_items.append(
            {
                "t": "text",
                "x": cell_x,
                "y": y + 20,
                "size": size,
                "font": face_id,
                "color": [255, 205, 110],
                "text": title,
            }
        )
        draw_items.append(
            {
                "t": "text",
                "x": cell_x + measure["w"] + 18,
                "y": y + 20,
                "size": size,
                "font": face_id,
                "text": digits_sample,
                "color": [236, 232, 220],
            }
        )
        draw_items.append(
            {
                "t": "rect",
                "x": x,
                "y": y + row_h - 1,
                "color": [40, 42, 50],
                "w": col_w + 1,
                "h": 1,
            }
        )
    out_path = os.path.abspath(a.out)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    render_ops = [
        {
            "op": "render",
            "w": columns * col_w,
            "h": row_count * row_h,
            "bg": [20, 22, 28],
            "items": draw_items,
            "out": out_path,
        }
    ]
    gdimage.run({"ops": render_ops, "fonts": fonts}, work, getattr(a, "godot", None))
    print(
        f"SPECIMEN compact out={a.out} size={columns * col_w}x{row_count * row_h} fonts={len(ids)}"
    )


# --------------------------------------------------------------------------- install

LOADER = """## font_loader.gd — written fresh by tools/fonts.py install; install again to rebuild it
## The faces live in {files_res} as imported resources, so the export includes them, and load on demand.
##   const Fonts := preload("{loader_res}")
##   $Title.add_theme_font_override("font", Fonts.get_font("{example}"))
##   $Score.label_settings = Fonts.label_settings("{example_num}", 32, Color.WHITE, 6, Color(0, 0, 0, 0.85))
##   Fonts.apply_theme(self, "{example_body}", 22)   # one body face for every Control below this node
extends RefCounted
## No state beyond the cache: every call goes through get_font.

const DIR := "{files_res}"
const FILES := {files}
const PIXEL := {pixel}   # face id -> native pixel size; only whole multiples of it look right
const TNUM := {tnum}      # faces whose digits turn tabular only with the OpenType 'tnum' feature

static var _cache := {{}}


static func get_font(id: String) -> Font:
    # Unknown ids never reach the cache, so this check may come first.
    if not FILES.has(id):
        push_error("font_loader: unknown font id '%s'" % id)
        return ThemeDB.fallback_font
    if _cache.has(id):
        return _cache[id]
    var font_path: String = DIR + FILES[id]
    var font_file: FontFile = null
    if ResourceLoader.exists(font_path):
        font_file = load(font_path) as FontFile
    if font_file == null:
        var raw := FileAccess.get_file_as_bytes(font_path)
        if raw.is_empty():
            push_error("font_loader: cannot load " + font_path + " (font missing from the build)")
            return ThemeDB.fallback_font
        font_file = FontFile.new()
        font_file.data = raw
    if PIXEL.has(id):
        font_file.antialiasing = TextServer.FONT_ANTIALIASING_NONE
        font_file.hinting = TextServer.HINTING_NONE
        font_file.subpixel_positioning = TextServer.SUBPIXEL_POSITIONING_DISABLED
        font_file.generate_mipmaps = false
    if not id.begins_with("symbols"):   # stars, hearts, arrows and shapes are supplied by the symbol faces
        font_file.fallbacks = [get_font("symbols"), get_font("symbols-b"), ThemeDB.fallback_font]
    var result: Font = font_file
    if id in TNUM:
        var variation := FontVariation.new()
        variation.base_font = font_file
        variation.opentype_features = {{TextServerManager.get_primary_interface().name_to_tag("tnum"): 1}}
        result = variation
    _cache[id] = result
    return result


## Pixel faces: snap to the closest whole multiple of the native size; everything else passes through.
static func size_for(id: String, wanted: int) -> int:
    if PIXEL.has(id):
        var native: int = PIXEL[id]
        return max(native, int(round(float(wanted) / native)) * native)
    return wanted


static func label_settings(id: String, size: int, color := Color.WHITE, outline := 0, outline_color := Color.BLACK) -> LabelSettings:
    var settings := LabelSettings.new()
    settings.font = get_font(id)
    settings.font_size = size_for(id, size)
    settings.font_color = color
    settings.outline_size = outline
    settings.outline_color = outline_color
    return settings


static func apply_theme(root: Control, body_id: String, size: int) -> Theme:
    var theme := root.theme if root.theme else Theme.new()
    theme.default_font = get_font(body_id)
    theme.default_font_size = size_for(body_id, size)
    root.theme = theme
    return theme
"""


def gd_indent(template: str) -> str:
    """The template uses 4-space indents; rewrite them as tabs for Godot."""

    def tabs(match):
        return "\t" * (len(match.group(1)) // 4)

    return re.sub(r"(?m)^((?:    )+)", tabs, template)


def project_root(path: str) -> str | None:
    cursor = os.path.abspath(path)
    while cursor != "/":
        if os.path.exists(os.path.join(cursor, "project.godot")):
            return cursor
        cursor = os.path.dirname(cursor)
    return None


def cmd_install(a: argparse.Namespace) -> None:
    import shutil

    catalog = load_catalog()
    lookup = by_id(catalog)
    for face_id in a.ids:
        if face_id not in lookup:
            die(f"unknown font id {face_id} (see: fonts.py list)")
    a.ids = [face_id for face_id in a.ids if face_id not in FALLBACK_IDS]
    target = os.path.abspath(a.dest)
    files_dir = os.path.join(target, "files")
    os.makedirs(files_dir, exist_ok=True)
    # A .gdignore entry would hide the fonts from the exporter, so the web build
    # would never receive them: clear it, whether it is a file or a folder.
    stale = os.path.join(files_dir, ".gdignore")
    if os.path.isdir(stale):
        shutil.rmtree(stale)
    elif os.path.exists(stale):
        os.remove(stale)
    for face_id in list(a.ids) + list(FALLBACK_IDS):
        with open(os.path.join(files_dir, lookup[face_id]["file"]), "wb") as handle:
            handle.write(font_bytes(lookup[face_id]))
    with (
        open(os.path.join(PACK, "LICENSES.txt"), encoding="utf-8") as source,
        open(os.path.join(target, "FONT_LICENSES.txt"), "w", encoding="utf-8") as dest,
    ):
        dest.write(source.read())
    # The loader covers everything sitting in files/, earlier installs included.
    present = {
        face["id"]: face
        for face in catalog
        if os.path.exists(os.path.join(files_dir, face["file"]))
    }
    root = project_root(target)
    if not root:
        print(
            "WARN no project.godot above --dest; res:// paths assume dest is res://fonts"
        )
        rel = "fonts"
    else:
        rel = os.path.relpath(target, root).replace(os.sep, "/")
    files_res = f"res://{rel}/files/"
    loader_res = f"res://{rel}/font_loader.gd"

    def to_gd_dict(mapping):
        return (
            "{" + ", ".join(f'"{key}": {value}' for key, value in mapping.items()) + "}"
        )

    files = to_gd_dict({k: f'"{v["file"]}"' for k, v in present.items()})
    pixel_faces = {
        k: int(round(v["pixel_native_px"]))
        for k, v in present.items()
        if v.get("pixel")
    }
    pixel = to_gd_dict(pixel_faces)
    tnum_faces = [
        k for k, v in present.items() if v.get("tnum") and not v.get("tabular_digits")
    ]
    tnum = "[" + ", ".join(f'"{k}"' for k in tnum_faces) + "]"
    display_id = next((i for i in a.ids if "display" in lookup[i]["roles"]), a.ids[0])
    body_id = next((i for i in a.ids if "body" in lookup[i]["roles"]), a.ids[-1])
    numbers_id = next((i for i in a.ids if numeric_ok(lookup[i])), body_id)
    loader_kwargs = {
        "files_res": files_res,
        "loader_res": loader_res,
        "files": files,
        "pixel": pixel,
        "tnum": tnum,
        "example": display_id,
        "example_body": body_id,
        "example_num": numbers_id,
    }
    with open(os.path.join(target, "font_loader.gd"), "w") as handle:
        handle.write(gd_indent(LOADER).format(**loader_kwargs))
    print(
        f"INSTALL ok={len(a.ids)} dir={files_dir} loader={loader_res} licenses={rel}/FONT_LICENSES.txt"
    )
    for face_id in a.ids:
        face = lookup[face_id]
        note = summary(face)
        line = f"  {face_id:20s} {face['file']:26s} {face['family']}"
        if note:
            line += f"  [{note}]"
        print(line)
    gdscript_header = "GDSCRIPT (no project.godot / theme.tres edits needed; do NOT set gui/theme/custom to a font theme):"
    print(gdscript_header)
    print(f'  const Fonts := preload("{loader_res}")')
    print(
        f'  Fonts.apply_theme($UI, "{body_id}", 22)                       # body font for every Control under $UI'
    )
    print(
        f'  $UI/Title.add_theme_font_override("font", Fonts.get_font("{display_id}"))'
    )
    print(
        f'  $UI/Score.label_settings = Fonts.label_settings("{numbers_id}", 32, Color.WHITE, 6, Color(0,0,0,0.85))'
    )
    pixel_ids = [i for i in a.ids if lookup[i].get("pixel")]
    if pixel_ids:
        print(
            f"PIXEL {','.join(pixel_ids)}: antialiasing off in the loader; use Fonts.size_for(id, n) so sizes are "
            f"whole multiples of the native size, and keep the UI unscaled or integer-scaled."
        )
    proportional = [
        i
        for i in a.ids
        if "display" not in lookup[i]["roles"]
        and not (lookup[i].get("tabular_digits") or lookup[i].get("tnum"))
    ]
    if proportional:
        print(
            f"NOTE proportional digits in {','.join(proportional)}: do not use for changing counters (they jitter)."
        )


# --------------------------------------------------------------------------- check

STR_RE = re.compile(r'"((?:[^"\\\n]|\\.)*)"')


def cmd_check(a: argparse.Namespace) -> None:  # noqa: C901
    catalog = load_catalog()
    lookup = by_id(catalog)
    project = os.path.abspath(a.project)
    if not os.path.exists(os.path.join(project, "project.godot")):
        die(f"no project.godot in {project}")
    errors, warnings = [], []
    installed, loader_refs, script_text, unknown = {}, [], {}, {}
    for dirpath, dirnames, filenames in os.walk(project):
        dirnames[:] = [d for d in dirnames if d not in (".godot", ".git")]
        under_ignore = any(
            os.path.exists(os.path.join(p, ".gdignore"))
            for p in _parents(dirpath, project)
        )
        for d in dirnames:
            if d.startswith("."):
                hidden_dir = os.path.relpath(os.path.join(dirpath, d), project)
                errors.append(
                    f"{hidden_dir}/: hidden folder in the project; exports skip hidden folders, so remove it"
                )
        for fn in filenames:
            p = os.path.join(dirpath, fn)
            rel = os.path.relpath(p, project)
            low = fn.lower()
            stem = os.path.splitext(fn)[0]
            if fn.startswith("."):
                errors.append(
                    f"{rel}: hidden file in the project; a .gdignore keeps fonts out of the web export, so remove it"
                )
                continue
            if low.endswith((".ttf", ".otf", ".woff", ".woff2")):
                if under_ignore:
                    errors.append(
                        f"{rel}: font inside a .gdignore folder is never exported, so the web build falls back to "
                        "the default font; remove the .gdignore (rerun fonts.py install)"
                    )
                elif stem in lookup:
                    installed[stem] = lookup[stem]
                else:
                    unknown[rel] = p
            elif fn == "font_loader.gd":
                loader_refs.append(rel)
            elif low.endswith((".gd", ".tscn")):
                try:
                    script_text[rel] = open(
                        p, encoding="utf-8", errors="replace"
                    ).read()
                except OSError:
                    pass
    proj_text = open(
        os.path.join(project, "project.godot"), encoding="utf-8", errors="replace"
    ).read()
    m = re.search(r'^gui/theme/custom\s*=\s*"([^"]+)"', proj_text, re.M)
    if m:
        errors.append(
            f"project.godot sets gui/theme/custom={m.group(1)}: breaks the capture's fresh import when the theme "
            "references bundled fonts; remove it and call Fonts.apply_theme() at runtime"
        )
    if not installed and not unknown:
        errors.append(
            "no font files in the project: run fonts.py suggest -> specimen -> install (never ship the default font for titles)"
        )
    combined = "\n".join(script_text.values())
    if installed and not any("font_loader.gd" in text for text in script_text.values()):
        errors.append(
            f"fonts installed ({','.join(installed)}) but no script preloads font_loader.gd: they are never used"
        )
    used = {
        match.group(1)
        for match in re.finditer(
            r'(?:get_font|label_settings|apply_theme|size_for)\(\s*"([\w-]+)"', combined
        )
    }
    for face_id in sorted(used):
        if face_id not in installed and face_id not in FALLBACK_IDS:
            errors.append(
                f'"{face_id}" is used in code but not installed (run: fonts.py install {face_id} --dest <same dest>)'
            )
    for face_id in sorted(set(installed) - used - set(FALLBACK_IDS)):
        warnings.append(
            f"{face_id} installed but never referenced by get_font/label_settings/apply_theme"
        )
    coverage = set()
    for face in installed.values():
        try:
            coverage |= cmap_of(face)
        except Exception:
            warnings.append(
                f"{face['file']}: could not parse its cmap; assuming the default font's coverage"
            )
    for rel, path in unknown.items():
        parsed = None
        try:
            with open(path, "rb") as handle:
                parsed = sfnt_cmap(handle.read())
        except Exception:
            parsed = None
        if parsed:
            coverage |= parsed
        else:
            # A cmap that cannot be read (truncated file, struct.error, missing
            # table, empty cmap) must warn, never silently count as zero glyphs.
            warnings.append(
                f"{rel}: could not parse its cmap; assuming the default font's coverage"
            )
    if not coverage:
        coverage = DEFAULT_FONT_SAFE
    if coverage:
        miss = {}
        for rel, text in script_text.items():
            for literal in STR_RE.findall(text):
                for ch in literal:
                    if ord(ch) > 0x7E and ord(ch) not in coverage and not ch.isspace():
                        miss.setdefault(ch, rel)
        for ch, rel in sorted(miss.items()):
            errors.append(
                f"'{ch}' U+{ord(ch):04X} (in {rel}) has no glyph in the fonts this build ships (the engine default font when none is installed): renders as a box; change the text or draw an icon"
            )
        if used and not any(
            face.get("tabular_digits") or face.get("tnum")
            for key, face in installed.items()
            if key in used
        ):
            warnings.append(
                "no used font has tabular digits: live counters will jitter; install a numbers face (see suggest)"
            )
    for err in errors:
        print("ERROR " + err)
    for warn in warnings:
        print("WARN " + warn)
    print(
        f"FONTS_CHECK errors={len(errors)} warnings={len(warnings)} installed={','.join(sorted(installed)) or '-'}"
    )
    sys.exit(1 if errors else 0)


def _parents(dp: str, root: str) -> Generator[str, None, None]:
    cursor = dp
    while True:
        yield cursor
        if os.path.abspath(cursor) == root or cursor == "/":
            return
        cursor = os.path.dirname(cursor)


class _ArgKwargs(TypedDict, total=False):
    action: str
    choices: list[str]
    nargs: str
    required: bool
    help: str
    default: str | int
    type: type[int]


def main() -> None:
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    subs = parser.add_subparsers(dest="cmd", required=True)
    # Each entry: subcommand name, its arguments as ((names...), kwargs), handler.
    # The table drives the parser so the per-command definitions stay in one place.
    table: list[
        tuple[
            str,
            tuple[tuple[tuple[str, ...], _ArgKwargs], ...],
            Callable[[argparse.Namespace], None],
        ]
    ] = [
        (
            "list",
            (
                (("--tag",), {}),
                (("--role",), {"choices": ["display", "heading", "body", "numeric"]}),
                (("--pixel",), {"action": "store_true"}),
            ),
            cmd_list,
        ),
        ("show", ((("ids",), {"nargs": "+"}),), cmd_show),
        (
            "suggest",
            (
                (
                    ("--brief",),
                    {
                        "required": True,
                        "help": "setting, era, material, mood, genre words",
                    },
                ),
                (
                    ("--title",),
                    {
                        "default": "",
                        "help": "the game's name: spreads near-equal picks across games",
                    },
                ),
                (("-n",), {"type": int, "default": 5}),
            ),
            cmd_suggest,
        ),
        (
            "specimen",
            (
                (("--fonts",), {"help": "comma-separated ids"}),
                (("--tag",), {"help": "every face with this tag instead of --fonts"}),
                (
                    ("--compact",),
                    {
                        "action": "store_true",
                        "help": "one line per face (title + digits) for browsing",
                    },
                ),
                (("--title",), {"default": "Game Title"}),
                (("--text",), {"default": ""}),
                (("--out",), {"default": "/tmp/fonts_spec.png"}),
                (
                    ("--godot",),
                    {
                        "help": "Godot binary (default: $GODOT_BIN, godot/godot4 on PATH)"
                    },
                ),
            ),
            cmd_specimen,
        ),
        (
            "install",
            ((("ids",), {"nargs": "+"}), (("--dest",), {"default": "game/fonts"})),
            cmd_install,
        ),
        ("check", ((("--project",), {"default": "game"}),), cmd_check),
    ]
    for name, args, handler in table:
        sub = subs.add_parser(name)
        for names, kwargs in args:
            sub.add_argument(*names, **kwargs)
        sub.set_defaults(fn=handler)
    parsed = parser.parse_args()
    parsed.fn(parsed)


if __name__ == "__main__":
    main()
