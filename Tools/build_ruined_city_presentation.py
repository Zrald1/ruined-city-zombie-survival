#!/usr/bin/env python3
"""Build the RUINED CITY hackathon presentation PDF.

Usage:
    python Tools/build_ruined_city_presentation.py [--verify]

Outputs:
    Presentation/Ruined_City_Hackathon_Presentation.pdf
    Presentation/assets/*.jpg          (compressed intermediate images)
    Presentation/verify/page_XX.png    (with --verify)
    Presentation/verify/contact_sheet.png (with --verify)

Self-contained: no Unreal, no network, no shell calls.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

# ---------------------------------------------------------------------------
# Paths
# ---------------------------------------------------------------------------

SCRIPT_DIR = Path(__file__).resolve().parent
ROOT = SCRIPT_DIR.parent
PRES_DIR = ROOT / "Presentation"
ASSETS_DIR = PRES_DIR / "assets"
VERIFY_DIR = PRES_DIR / "verify"
PDF_PATH = PRES_DIR / "Ruined_City_Hackathon_Presentation.pdf"

FONT_DIR = ROOT / "Fonts" / "files"
FONT_DISPLAY = FONT_DIR / "blackops.ttf"
FONT_BODY = FONT_DIR / "quantico.ttf"
FONT_LABEL = FONT_DIR / "barlow-condensed-bold.ttf"

# Source images (project-relative)
SRC_CONCEPT_CITY = ROOT / "concept" / "sheet-city.png"
SRC_CONCEPT_HORDE = ROOT / "concept" / "sheet-horde.png"
SRC_CONCEPT_ARMORY = ROOT / "concept" / "sheet-armory.png"
SRC_CONCEPT_SQUAD = ROOT / "concept" / "sheet-squad.png"
SRC_TOWER_GROUND = ROOT / "Intermediate" / "tower_ground.png"
SRC_TOWER_AIR = ROOT / "Intermediate" / "tower_air.png"
SRC_VISUAL_CHECK = ROOT / "Intermediate" / "game_visual_check.png"
SRC_LAYOUT_MAP = ROOT / "Intermediate" / "reference_layout_preview.png"
SRC_SLOT_KNIFE = ROOT / "Saved" / "Screenshots" / "WindowsEditor" / "RCSlot_knife.png"
SRC_SLOT_GRENADE = ROOT / "Saved" / "Screenshots" / "WindowsEditor" / "RCSlot_grenade.png"

# ---------------------------------------------------------------------------
# Page geometry + palette
# ---------------------------------------------------------------------------

PAGE_W = 960.0
PAGE_H = 540.0

BG = (0x08, 0x10, 0x17)
PANEL = (0x12, 0x1C, 0x26)
PANEL_2 = (0x18, 0x26, 0x35)
TEXT = (0xDC, 0xE5, 0xEC)
MUTED = (0x82, 0x94, 0xA4)
RED = (0xFF, 0x3B, 0x30)
AMBER = (0xF5, 0x9E, 0x0B)
CYAN = (0x38, 0xBD, 0xF8)
TEAL = (0x14, 0xB8, 0xA6)

FOOTER_TEXT = "RUINED CITY // AI GAME HACKATHON"

# Font registration names
F_DISPLAY = "RCBlackops"
F_BODY = "RCQuantico"
F_LABEL = "RCBarlow"


def hexcolor(rgb, alpha=1.0):
    from reportlab.lib.colors import Color
    return Color(rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0, alpha=alpha)


# ---------------------------------------------------------------------------
# Fonts
# ---------------------------------------------------------------------------

def register_fonts():
    from reportlab.pdfbase import pdfmetrics
    from reportlab.pdfbase.ttfonts import TTFont

    for name, path in (
        (F_DISPLAY, FONT_DISPLAY),
        (F_BODY, FONT_BODY),
        (F_LABEL, FONT_LABEL),
    ):
        if not path.is_file():
            raise FileNotFoundError(f"Font missing: {path}")
        pdfmetrics.registerFont(TTFont(name, str(path)))


# ---------------------------------------------------------------------------
# Image preprocessing (Pillow -> compressed JPEGs in Presentation/assets)
# ---------------------------------------------------------------------------

def _prep_image(src: Path, name: str, target_w: int = 1400,
                crop_box=None, quality: int = 82):
    """Open a source image, optionally crop, resize, and save as JPEG.

    Returns the path to the generated JPEG, or None if the source is missing.
    """
    if not src.is_file():
        return None
    from PIL import Image, ImageEnhance

    ASSETS_DIR.mkdir(parents=True, exist_ok=True)
    out_path = ASSETS_DIR / f"{name}.jpg"

    try:
        img = Image.open(src)
        img = img.convert("RGB")
        if crop_box is not None:
            # crop_box given as fractional (left, top, right, bottom)
            w, h = img.size
            box = (
                int(crop_box[0] * w),
                int(crop_box[1] * h),
                int(crop_box[2] * w),
                int(crop_box[3] * h),
            )
            img = img.crop(box)
        w, h = img.size
        if w > target_w:
            new_h = max(1, int(round(h * (target_w / float(w)))))
            img = img.resize((target_w, new_h), Image.LANCZOS)
        # Slight contrast boost to sit well on the dark deck
        img = ImageEnhance.Contrast(img).enhance(1.04)
        img.save(str(out_path), "JPEG", quality=quality, optimize=True)
    except Exception as exc:  # pragma: no cover - defensive
        print(f"[warn] could not prep {src}: {exc}")
        return None
    return out_path


def prepare_assets():
    """Generate compressed intermediates; return dict name -> path or None."""
    assets = {
        # Full-bleed-ish 16:10-ish crops for cards; keep aspect moderate.
        "tower_ground": _prep_image(SRC_TOWER_GROUND, "tower_ground", 1500, quality=84),
        "tower_air": _prep_image(SRC_TOWER_AIR, "tower_air", 1400, quality=84),
        "visual_check": _prep_image(SRC_VISUAL_CHECK, "visual_check", 1400, quality=84),
        "layout_map": _prep_image(SRC_LAYOUT_MAP, "layout_map", 1400, quality=86),
        "concept_city": _prep_image(SRC_CONCEPT_CITY, "concept_city", 1300, quality=82),
        "concept_horde": _prep_image(SRC_CONCEPT_HORDE, "concept_horde", 1300, quality=82),
        "concept_armory": _prep_image(SRC_CONCEPT_ARMORY, "concept_armory", 1100, quality=82),
        "concept_squad": _prep_image(SRC_CONCEPT_SQUAD, "concept_squad", 1000, quality=82),
        "slot_knife": _prep_image(SRC_SLOT_KNIFE, "slot_knife", 900, quality=82),
        "slot_grenade": _prep_image(SRC_SLOT_GRENADE, "slot_grenade", 900, quality=80),
    }
    return assets


# ---------------------------------------------------------------------------
# Drawing helpers
# ---------------------------------------------------------------------------

def draw_background(canvas):
    canvas.setFillColor(hexcolor(BG))
    canvas.rect(0, 0, PAGE_W, PAGE_H, stroke=0, fill=1)
    # subtle vertical gradient-ish bands (top slightly lighter)
    canvas.setFillColor(hexcolor((0x0C, 0x15, 0x1E)))
    canvas.rect(0, PAGE_H - 120, PAGE_W, 120, stroke=0, fill=1)
    canvas.setFillColor(hexcolor(BG))
    canvas.rect(0, PAGE_H - 60, PAGE_W, 60, stroke=0, fill=1)


def draw_flare(canvas, x, y, length=240, color=RED, alpha=0.55, width=1.6):
    """Thin lens-flare-like accent line with a bright core + soft tail."""
    c = hexcolor(color, alpha)
    canvas.setStrokeColor(c)
    canvas.setLineWidth(width)
    canvas.line(x, y, x + length, y)
    # bright core segment
    core = hexcolor(color, min(1.0, alpha + 0.35))
    canvas.setStrokeColor(core)
    canvas.setLineWidth(width + 1.4)
    canvas.line(x, y, x + length * 0.28, y)
    # soft glow
    canvas.setStrokeColor(hexcolor(color, 0.12))
    canvas.setLineWidth(6.0)
    canvas.line(x, y, x + length, y)


def draw_section_label(canvas, text, x=48, y=None, color=CYAN):
    if y is None:
        y = PAGE_H - 40
    canvas.setFont(F_LABEL, 12)
    canvas.setFillColor(hexcolor(color))
    canvas.drawString(x, y, text.upper())


def draw_headline(canvas, text, x=48, y=None, size=40, color=TEXT):
    if y is None:
        y = PAGE_H - 82
    canvas.setFont(F_DISPLAY, size)
    canvas.setFillColor(hexcolor(color))
    canvas.drawString(x, y, text)


def draw_tactical_frame(canvas, x, y, w, h, color=CYAN, alpha=0.5, lw=1.0):
    """Thin full rectangle frame plus corner ticks."""
    canvas.setStrokeColor(hexcolor(color, alpha))
    canvas.setLineWidth(lw)
    canvas.rect(x, y, w, h, stroke=1, fill=0)
    # corner ticks (brighter)
    canvas.setStrokeColor(hexcolor(color, min(1.0, alpha + 0.4)))
    canvas.setLineWidth(lw + 0.8)
    t = 10
    for cx, cy, dx, dy in (
        (x, y, 1, 1), (x + w, y, -1, 1),
        (x, y + h, 1, -1), (x + w, y + h, -1, -1),
    ):
        canvas.line(cx, cy, cx + dx * t, cy)
        canvas.line(cx, cy, cx, cy + dy * t)


def draw_footer(canvas, page_no, total=10):
    canvas.setFont(F_LABEL, 9.5)
    canvas.setFillColor(hexcolor(MUTED))
    canvas.drawString(48, 22, FOOTER_TEXT)
    canvas.drawRightString(PAGE_W - 48, 22, f"{page_no:02d} / {total:02d}")
    # thin baseline rule
    canvas.setStrokeColor(hexcolor((0x22, 0x30, 0x3E)))
    canvas.setLineWidth(0.6)
    canvas.line(48, 34, PAGE_W - 48, 34)


def draw_panel(canvas, x, y, w, h, fill=PANEL, stroke=None, radius=0):
    canvas.setFillColor(hexcolor(fill))
    if stroke is None:
        canvas.rect(x, y, w, h, stroke=0, fill=1)
    else:
        canvas.setStrokeColor(hexcolor(stroke, 0.6))
        canvas.setLineWidth(0.8)
        canvas.rect(x, y, w, h, stroke=1, fill=1)


def draw_image(canvas, path, x, y, w, h, border=None, label=None,
               label_color=MUTED, fit="cover"):
    """Draw an image filling the box (aspect-preserving cover crop)."""
    if not path:
        return False
    from PIL import Image as PILImage
    from reportlab.lib.utils import ImageReader

    iw, ih = PILImage.open(path).size
    box_ar = w / h
    img_ar = iw / ih
    # cover: scale so image covers the box, then crop via clip
    canvas.saveState()
    p = canvas.beginPath()
    p.rect(x, y, w, h)
    canvas.clipPath(p, stroke=0, fill=0)
    if fit == "cover":
        if img_ar > box_ar:
            # image wider than box -> match height, crop width
            dh = h
            dw = h * img_ar
        else:
            dw = w
            dh = w / img_ar
        dx = x + (w - dw) / 2.0
        dy = y + (h - dh) / 2.0
    else:  # contain
        if img_ar > box_ar:
            dw = w
            dh = w / img_ar
        else:
            dh = h
            dw = h * img_ar
        dx = x + (w - dw) / 2.0
        dy = y + (h - dh) / 2.0
    canvas.drawImage(ImageReader(str(path)), dx, dy, dw, dh,
                     preserveAspectRatio=True, mask='auto')
    canvas.restoreState()

    if border is not None:
        draw_tactical_frame(canvas, x, y, w, h, color=border, alpha=0.7)
    if label:
        canvas.setFont(F_LABEL, 8.5)
        lw = canvas.stringWidth(label.upper(), F_LABEL, 8.5)
        pad = 5
        canvas.setFillColor(hexcolor((0x08, 0x10, 0x17), 0.82))
        canvas.rect(x + 6, y + h - 20, lw + pad * 2, 14, stroke=0, fill=1)
        canvas.setFillColor(hexcolor(label_color))
        canvas.drawString(x + 6 + pad, y + h - 16, label.upper())
    return True


def draw_pill(canvas, x, y, text, color=CYAN, size=9.5, pad_x=8, pad_y=4,
              filled=False):
    """Draw a small label pill; returns width."""
    canvas.setFont(F_LABEL, size)
    tw = canvas.stringWidth(text.upper(), F_LABEL, size)
    w = tw + pad_x * 2
    h = size + pad_y * 2
    if filled:
        canvas.setFillColor(hexcolor(color, 0.9))
        canvas.rect(x, y, w, h, stroke=0, fill=1)
        canvas.setFillColor(hexcolor(BG))
    else:
        canvas.setStrokeColor(hexcolor(color, 0.8))
        canvas.setLineWidth(0.9)
        canvas.rect(x, y, w, h, stroke=1, fill=0)
        canvas.setFillColor(hexcolor(color))
    canvas.drawString(x + pad_x, y + pad_y + 1, text.upper())
    return w


def _draw_bullet(canvas, x, y, text, color=TEXT, size=12, dot=CYAN,
                max_w=None, font=F_BODY):
    canvas.setFillColor(hexcolor(dot))
    canvas.rect(x, y + 3.5, 5, 5, stroke=0, fill=1)
    canvas.setFillColor(hexcolor(color))
    canvas.setFont(font, size)
    canvas.drawString(x + 14, y, text)


def wrapped_lines(canvas, text, font, size, max_w):
    words = text.split()
    lines = []
    cur = ""
    for w in words:
        trial = (cur + " " + w).strip()
        if canvas.stringWidth(trial, font, size) <= max_w or not cur:
            cur = trial
        else:
            lines.append(cur)
            cur = w
    if cur:
        lines.append(cur)
    return lines


def draw_wrapped(canvas, text, x, y, max_w, font=F_BODY, size=12,
                 color=TEXT, leading=None):
    if leading is None:
        leading = size * 1.28
    canvas.setFillColor(hexcolor(color))
    canvas.setFont(font, size)
    lines = wrapped_lines(canvas, text, font, size, max_w)
    for i, line in enumerate(lines):
        canvas.drawString(x, y - i * leading, line)
    return y - len(lines) * leading


def stat_block(canvas, x, y, number, label, num_color=CYAN, size=44,
               sub=MUTED):
    canvas.setFont(F_LABEL, size)
    canvas.setFillColor(hexcolor(num_color))
    canvas.drawString(x, y, number)
    canvas.setFont(F_LABEL, 10)
    canvas.setFillColor(hexcolor(sub))
    canvas.drawString(x, y - 15, label.upper())


# ---------------------------------------------------------------------------
# Slide renderers
# ---------------------------------------------------------------------------

def _footer(canvas, page_no):
    draw_footer(canvas, page_no)


def slide_cover(canvas, assets):
    canvas.saveState()
    # Full-bleed in-game aerial capture: the ruined city + landmark tower read
    # immediately on the right two-thirds of the cover.
    hero = assets.get("tower_air") or assets.get("tower_ground") or assets.get("concept_city")
    if hero:
        draw_image(canvas, hero, 0, 0, PAGE_W, PAGE_H, fit="cover")
    # Left-to-right dark gradient scrim (vertical strips) so the title stays
    # dominant while the city remains visible and legible on the right.
    grad_w = PAGE_W * 0.58
    strips = 46
    for i in range(strips):
        t = i / float(strips - 1)
        a = 0.965 * (1.0 - t) ** 1.35
        x = grad_w * i / float(strips)
        canvas.setFillColor(hexcolor(BG, min(0.97, a)))
        canvas.rect(x, 0, grad_w / float(strips) + 1.0, PAGE_H, stroke=0, fill=1)
    # Bottom scrim so the subtitle + footer sit on clean dark ground.
    for i in range(12):
        t = i / 11.0
        canvas.setFillColor(hexcolor(BG, 0.72 * (1.0 - t)))
        canvas.rect(0, 0, PAGE_W, 26 + i * 13, stroke=0, fill=1)
    # Thin red edge accent framing the right side (tactical frame)
    canvas.setStrokeColor(hexcolor(RED, 0.55))
    canvas.setLineWidth(1.0)
    canvas.line(PAGE_W - 26, 44, PAGE_W - 26, PAGE_H - 44)
    canvas.restoreState()

    # small capture label
    draw_pill(canvas, 48, PAGE_H - 62, "IN-GAME CAPTURE // UE 5.9",
              color=CYAN, size=9.5)
    # big title
    canvas.setFont(F_DISPLAY, 88)
    canvas.setFillColor(hexcolor(TEXT))
    canvas.drawString(46, 244, "RUINED")
    canvas.drawString(46, 158, "CITY")
    # flare accent
    draw_flare(canvas, 50, 202, 300, color=RED, alpha=0.7, width=1.6)
    # subtitle
    canvas.setFont(F_BODY, 16)
    canvas.setFillColor(hexcolor(TEXT))
    canvas.drawString(48, 124, "Hardcore first-person zombie escape")
    canvas.setFont(F_BODY, 13)
    canvas.setFillColor(hexcolor(MUTED))
    canvas.drawString(48, 104, "built with AI in Unreal Engine 5.9")
    # bottom-left small tags
    draw_pill(canvas, 48, 58, "SOLO SURVIVOR", color=AMBER, size=8.5)
    _footer(canvas, 1)


def slide_pitch(canvas, assets):
    draw_section_label(canvas, "01 // THE PITCH", color=CYAN)
    draw_headline(canvas, "A city that hears you", y=PAGE_H - 76, size=38)

    # left: fantasy paragraph (short)
    y = 398
    y = draw_wrapped(
        canvas,
        "You crash inside a ruined city. Cross a horde-controlled plaza and "
        "commercial canyon, survive the river-gate holdout, and exfiltrate "
        "through the fortified river gate.",
        48, y, 380, font=F_BODY, size=13, color=TEXT, leading=17)

    # core loop chips (wrap within the left column; remember the lowest row)
    loop = ["Move quiet", "Read the city", "Fight or evade", "Scavenge", "Push the route"]
    cx = 48
    cy = y - 22
    for i, step in enumerate(loop):
        canvas.setFont(F_LABEL, 9.5)
        pill_w = canvas.stringWidth(step.upper(), F_LABEL, 9.5) + 16
        if cx + pill_w > 428:
            cx = 48
            cy -= 28
        w = draw_pill(canvas, cx, cy, step,
                      color=(CYAN if i % 2 == 0 else AMBER), size=9.5)
        cx += w + 8
        if i < len(loop) - 1:
            canvas.setFont(F_LABEL, 11)
            canvas.setFillColor(hexcolor(MUTED))
            canvas.drawString(cx - 6, cy + 3, ">")
            cx += 10
    chips_bottom = cy

    # three value props, stacked below the chips and above the footer rule (y=34)
    props = [
        ("NOISE IS A WEAPON", "Crouch, walk and sprint emit different noise radii. Loud actions pull zombies."),
        ("THE CITY IS THE LEVEL", "360 x 240 m grid, 24 districts, 7 hordes, 7 traps, all driven by data."),
        ("BUILT WITH AI, PROVEN IN-ENGINE", "AI code, art, audio and automation, verified by a 20/20 scripted smoke."),
    ]
    card_h = 52
    gap = 6
    # Fixed stack geometry well above the footer rule (y = 34):
    # bottom card 78..130, middle 136..188, top 194..246.
    py = 78 + 2 * (card_h + gap)
    for head, body in props:
        top = py + card_h
        canvas.setFillColor(hexcolor(PANEL))
        canvas.rect(48, py, 380, card_h, stroke=0, fill=1)
        canvas.setFillColor(hexcolor(RED if "NOISE" in head else CYAN))
        canvas.rect(48, py, 4, card_h, stroke=0, fill=1)
        canvas.setFont(F_LABEL, 12)
        canvas.setFillColor(hexcolor(TEXT))
        canvas.drawString(62, top - 17, head)
        canvas.setFont(F_BODY, 9.5)
        canvas.setFillColor(hexcolor(MUTED))
        for j, line in enumerate(wrapped_lines(canvas, body, F_BODY, 9.5, 350)):
            canvas.drawString(62, top - 32 - j * 11, line)
        py -= card_h + gap

    # right: visual (concept art, labeled)
    img = assets.get("concept_city") or assets.get("visual_check")
    draw_image(canvas, img, 468, 96, 444, 330, border=CYAN,
               label="AI ART DIRECTION // CONCEPT", label_color=AMBER)
    # subtle caption
    canvas.setFont(F_BODY, 9)
    canvas.setFillColor(hexcolor(MUTED))
    canvas.drawString(468, 80, "Concept keyframe. Real gameplay captures appear on the following slides.")
    _footer(canvas, 2)


def slide_run(canvas, assets):
    draw_section_label(canvas, "02 // HOW A RUN PLAYS", color=CYAN)
    draw_headline(canvas, "One route out of the city", y=PAGE_H - 76, size=38)

    # objective chain timeline (6 steps) on the left
    steps = [
        ("REACH", "plaza west rim"),
        ("CLEAR", "stadium horde (10 kills)"),
        ("CROSS", "commercial canyon"),
        ("TRIGGER", "canyon breaker"),
        ("HOLD", "river cause-way (60s)"),
        ("EXFIL", "river gate"),
    ]
    x0 = 48
    y0 = 388
    step_w = 66
    for i, (verb, desc) in enumerate(steps):
        cx = x0 + i * (step_w + 8)
        # node
        canvas.setFillColor(hexcolor(CYAN if i % 2 == 0 else AMBER))
        canvas.circle(cx + 10, y0, 9, stroke=0, fill=1)
        canvas.setFont(F_LABEL, 11)
        canvas.setFillColor(hexcolor(BG))
        canvas.drawCentredString(cx + 10, y0 - 4, str(i + 1))
        # verb
        canvas.setFont(F_LABEL, 11)
        canvas.setFillColor(hexcolor(TEXT))
        canvas.drawString(cx - 2, y0 - 22, verb)
        # description wrapped
        canvas.setFont(F_BODY, 8.2)
        canvas.setFillColor(hexcolor(MUTED))
        for j, line in enumerate(wrapped_lines(canvas, desc, F_BODY, 8.2, step_w - 2)):
            canvas.drawString(cx - 2, y0 - 35 - j * 10, line)
        if i < len(steps) - 1:
            canvas.setStrokeColor(hexcolor(MUTED, 0.6))
            canvas.setLineWidth(0.8)
            canvas.line(cx + 20, y0, cx + step_w + 6, y0)

    # layout map visual (right)
    map_img = assets.get("layout_map")
    draw_image(canvas, map_img, 560, 210, 352, 300, border=CYAN,
               label="GENERATED LAYOUT // PROOF MAP", label_color=CYAN)

    # controls strip
    canvas.setFont(F_LABEL, 10)
    canvas.setFillColor(hexcolor(MUTED))
    canvas.drawString(48, 206, "CONTROLS")
    controls = [
        ("WASD", "move"), ("SHIFT", "sprint"), ("CTRL", "crouch"),
        ("SPACE", "jump"), ("LMB", "use"), ("RMB", "aim"),
        ("R", "reload"), ("F", "flashlight"), ("Q", "quick-swap"),
    ]
    cx = 48
    cy = 150
    for key, act in controls:
        kw = draw_pill(canvas, cx, cy, key, color=AMBER, size=9)
        canvas.setFont(F_BODY, 9)
        canvas.setFillColor(hexcolor(TEXT))
        canvas.drawString(cx + kw + 5, cy + 4, act)
        cx += kw + 5 + canvas.stringWidth(act, F_BODY, 9) + 16
        if cx > 520:
            cx = 48
            cy -= 28

    # objective note
    canvas.setFont(F_BODY, 9.5)
    canvas.setFillColor(hexcolor(MUTED))
    canvas.drawString(48, 70, "Objective chain loaded from Content/RuinedCity/Data/Objectives.csv. Solo survivor only.")
    _footer(canvas, 3)


def slide_combat(canvas, assets):
    draw_section_label(canvas, "03 // MOMENT-TO-MOMENT COMBAT", color=RED)
    draw_headline(canvas, "Three slots, one magazine, no mercy", y=PAGE_H - 76, size=34)

    # three slot cards
    slots = [
        ("1", "RIFLE", "Tracers + muzzle light; persistent bullet-hole decals.", CYAN),
        ("2", "KNIFE", "Auto-knife when dry; quick-swap on Q.", AMBER),
        ("3", "GRENADE", "Blast zombies into chunks; 10% drop chance.", RED),
    ]
    sx = 48
    for num, name, desc, col in slots:
        canvas.setFillColor(hexcolor(PANEL))
        canvas.rect(sx, 320, 150, 96, stroke=0, fill=1)
        draw_tactical_frame(canvas, sx, 320, 150, 96, color=col, alpha=0.6)
        canvas.setFont(F_LABEL, 34)
        canvas.setFillColor(hexcolor(col))
        canvas.drawString(sx + 12, 380, num)
        canvas.setFont(F_LABEL, 15)
        canvas.setFillColor(hexcolor(TEXT))
        canvas.drawString(sx + 52, 388, name)
        canvas.setFont(F_BODY, 8.5)
        canvas.setFillColor(hexcolor(MUTED))
        for j, line in enumerate(wrapped_lines(canvas, desc, F_BODY, 8.5, 128)):
            canvas.drawString(sx + 12, 356 - j * 11, line)
        sx += 162

    # pickups line
    canvas.setFont(F_LABEL, 11)
    canvas.setFillColor(hexcolor(AMBER))
    canvas.drawString(48, 300, "ONE PICKUP PER KILL")
    canvas.setFont(F_BODY, 11)
    canvas.setFillColor(hexcolor(TEXT))
    canvas.drawString(48, 282, "90% ammo magazine   |   10% grenade")
    draw_flare(canvas, 48, 268, 180, color=AMBER, alpha=0.6, width=1.2)

    # real captures (three in-engine shots; no flat-wall frames)
    cap1 = assets.get("tower_ground")
    cap2 = assets.get("tower_air")
    draw_image(canvas, cap1, 48, 64, 190, 180, border=CYAN,
               label="IN-GAME // TOWER VIEW", label_color=CYAN)
    draw_image(canvas, cap2, 246, 64, 190, 180, border=RED,
               label="IN-GAME // CITY AERIAL", label_color=RED)

    # weapon verification capture (knife) if available
    knife = assets.get("slot_knife")
    if knife:
        draw_image(canvas, knife, 436, 64, 150, 180, border=AMBER,
                   label="IN-GAME // KNIFE SLOT", label_color=AMBER)

    # right side: why it feels good
    canvas.setFillColor(hexcolor(PANEL_2))
    canvas.rect(600, 64, 312, 352, stroke=0, fill=1)
    draw_tactical_frame(canvas, 600, 64, 312, 352, color=CYAN, alpha=0.45)
    canvas.setFont(F_LABEL, 13)
    canvas.setFillColor(hexcolor(CYAN))
    canvas.drawString(616, 396, "FEEL + FEEDBACK")
    facts = [
        "Yellow traveling tracers so shots read at range.",
        "Warm muzzle-flash light sells every trigger pull.",
        "Rifle hits leave persistent bullet-hole decals.",
        "Grenades gib nearby zombies into chunks.",
        "Day/night + gun-mounted flashlight change readability.",
    ]
    fy = 368
    for f in facts:
        for j, line in enumerate(wrapped_lines(canvas, f, F_BODY, 10.5, 278)):
            canvas.setFillColor(hexcolor(CYAN))
            if j == 0:
                canvas.rect(616, fy + 3, 5, 5, stroke=0, fill=1)
            canvas.setFont(F_BODY, 10.5)
            canvas.setFillColor(hexcolor(TEXT))
            canvas.drawString(630, fy, line)
            fy -= 14
        fy -= 6
    _footer(canvas, 4)


def slide_city(canvas, assets):
    draw_section_label(canvas, "04 // A CITY BUILT AS A SYSTEM", color=CYAN)
    draw_headline(canvas, "360 x 240 m of generated ruin", y=452, size=32)

    # prominent layout map (starts clear of the headline band)
    map_img = assets.get("layout_map")
    draw_image(canvas, map_img, 48, 52, 460, 364, border=CYAN,
               label="GENERATED LAYOUT // PROOF MAP", label_color=CYAN)

    # metrics grid: right column, below the headline band (headline top ~492,
    # metrics top row numeral top ~442)
    metrics = [
        ("360x240", "M CITY GRID"),
        ("24", "DISTRICTS A1-F4"),
        ("61", "ROAD ROWS"),
        ("279", "WALL ROWS"),
        ("7", "HORDE ROWS"),
        ("7", "TRAP ROWS"),
    ]
    mx = 540
    my = 414
    for i, (num, label) in enumerate(metrics):
        stat_block(canvas, mx, my, num, label,
                   num_color=(CYAN if i % 2 == 0 else AMBER), size=32)
        mx += 130
        if mx > 840:
            mx = 540
            my -= 84

    # landmark tower inset (in-engine aerial) below the metric grid
    draw_image(canvas, assets.get("tower_air"), 540, 62, 372, 168,
               border=RED, label="IN-GAME // TOWER AERIAL", label_color=RED)
    _footer(canvas, 5)


def slide_enemies(canvas, assets):
    draw_section_label(canvas, "05 // ENEMIES THAT LISTEN", color=RED)
    draw_headline(canvas, "A finite brain that never stops hunting", y=PAGE_H - 76, size=34)

    # FSM diagram (left)
    states = ["WANDER", "INVESTIGATE", "CHASE", "ATTACK", "RETURN"]
    cx = 150
    cy = 300
    positions = []
    for i, st in enumerate(states):
        ang = -90 + i * 72
        import math
        rad = 96
        px = cx + math.cos(math.radians(ang)) * rad
        py = cy + math.sin(math.radians(ang)) * rad
        positions.append((px, py))
    # edges
    for i in range(len(states)):
        x1, y1 = positions[i]
        x2, y2 = positions[(i + 1) % len(states)]
        canvas.setStrokeColor(hexcolor(CYAN, 0.5))
        canvas.setLineWidth(1.1)
        canvas.line(x1, y1, x2, y2)
    # nodes
    for i, (px, py) in enumerate(positions):
        col = RED if states[i] == "CHASE" else (AMBER if states[i] == "ATTACK" else CYAN)
        canvas.setFillColor(hexcolor(PANEL_2))
        canvas.circle(px, py, 34, stroke=0, fill=1)
        canvas.setStrokeColor(hexcolor(col))
        canvas.setLineWidth(1.4)
        canvas.circle(px, py, 34, stroke=1, fill=0)
        canvas.setFont(F_LABEL, 10)
        canvas.setFillColor(hexcolor(TEXT))
        canvas.drawCentredString(px, py - 3, states[i])

    canvas.setFont(F_LABEL, 10)
    canvas.setFillColor(hexcolor(MUTED))
    canvas.drawCentredString(150, 150, "HEARING + SIGHT + NOISE PROPAGATION")
    canvas.setFont(F_BODY, 10)
    canvas.setFillColor(hexcolor(TEXT))
    canvas.drawCentredString(150, 134, "Chase is any-distance once triggered.")

    # roster (right)
    roster = [
        ("RUNNER", "fast", CYAN),
        ("WALKER", "steady", CYAN),
        ("BRUTE", "tank", AMBER),
        ("WOLF", "fast + frail, outruns sprint", RED),
    ]
    ry = 420
    for name, desc, col in roster:
        canvas.setFillColor(hexcolor(PANEL))
        canvas.rect(360, ry - 42, 240, 44, stroke=0, fill=1)
        canvas.setFillColor(hexcolor(col))
        canvas.rect(360, ry - 42, 4, 44, stroke=0, fill=1)
        canvas.setFont(F_LABEL, 14)
        canvas.setFillColor(hexcolor(TEXT))
        canvas.drawString(374, ry - 14, name)
        canvas.setFont(F_BODY, 9.5)
        canvas.setFillColor(hexcolor(MUTED))
        canvas.drawString(374, ry - 30, desc)
        ry -= 54

    # horde visual / concept
    draw_image(canvas, assets.get("concept_horde"), 620, 96, 292, 344,
               border=RED, label="AI ART DIRECTION // CONCEPT", label_color=AMBER)
    canvas.setFont(F_BODY, 9)
    canvas.setFillColor(hexcolor(MUTED))
    canvas.drawCentredString(150, 100, "5-state custom FSM + Behavior Tree hybrid")
    _footer(canvas, 6)


def slide_traps(canvas, assets):
    draw_section_label(canvas, "06 // TRAPS, STEALTH, PRESSURE", color=AMBER)
    draw_headline(canvas, "Seven ways the city kills you", y=458, size=32)

    # Trap grid: 4 cols x 2 rows directly under the headline.
    # Row 0 sits at 326..422, row 1 at 218..314, so the headline (baseline 458)
    # stays fully clear. Cell 8 (bottom-right) holds the concept visual.
    traps = [
        ("COLLAPSING FLOOR", "delay 0.35s"),
        ("BROKEN GLASS ALARM", "110 m ring"),
        ("GAS POCKET", "9.5 m trigger"),
        ("ELECTRIFIED CHANNEL", "2.5s pulse"),
        ("SNIPER EXPOSURE", "1.5s expose"),
        ("TRIPWIRE BOMB", "10 m blast"),
        ("FALLING CRANE", "4x2 lane drop"),
    ]
    cols = 4
    tw = 196
    th = 96
    gx = 48
    gy_top = 326  # bottom y of row 0
    for i, (name, counter) in enumerate(traps):
        col = i % cols
        row = i // cols
        x = gx + col * (tw + 12)
        y = gy_top - row * (th + 12)
        canvas.setFillColor(hexcolor(PANEL))
        canvas.rect(x, y, tw, th, stroke=0, fill=1)
        draw_tactical_frame(canvas, x, y, tw, th, color=AMBER, alpha=0.55)
        canvas.setFont(F_LABEL, 12.5)
        canvas.setFillColor(hexcolor(TEXT))
        for j, line in enumerate(wrapped_lines(canvas, name, F_LABEL, 12.5, tw - 24)):
            canvas.drawString(x + 12, y + th - 22 - j * 14, line)
        canvas.setFont(F_BODY, 10)
        canvas.setFillColor(hexcolor(AMBER))
        canvas.drawString(x + 12, y + 14, counter)

    # armory concept visual in the free 8th grid cell (row 1, col 3)
    armory_x = gx + 3 * (tw + 12)
    armory_y = gy_top - (th + 12)
    draw_image(canvas, assets.get("concept_armory"), armory_x, armory_y, tw, th,
               border=AMBER, label="AI ART DIRECTION // CONCEPT", label_color=AMBER)

    # Bottom strip (well clear of the grid): noise dial + day/night.
    canvas.setFillColor(hexcolor(PANEL_2))
    canvas.rect(48, 52, 820, 140, stroke=0, fill=1)
    draw_tactical_frame(canvas, 48, 52, 820, 140, color=CYAN, alpha=0.4)

    canvas.setFont(F_LABEL, 12)
    canvas.setFillColor(hexcolor(CYAN))
    canvas.drawString(66, 168, "NOISE IS A DIAL, NOT A SWITCH")
    loop = "CROUCH < WALK < SPRINT  ->  louder noise  ->  zombies investigate"
    canvas.setFont(F_BODY, 10.5)
    canvas.setFillColor(hexcolor(TEXT))
    canvas.drawString(66, 148, loop)
    draw_flare(canvas, 66, 134, 180, color=CYAN, alpha=0.6, width=1.2)

    canvas.setFont(F_LABEL, 12)
    canvas.setFillColor(hexcolor(AMBER))
    canvas.drawString(504, 168, "DAY / NIGHT + FLASHLIGHT")
    canvas.setFont(F_BODY, 10.5)
    canvas.setFillColor(hexcolor(TEXT))
    for j, line in enumerate(wrapped_lines(
            canvas,
            "The gun-mounted flashlight changes what you can read and who can read you.",
            F_BODY, 10.5, 340)):
        canvas.drawString(504, 148 - j * 14, line)
    _footer(canvas, 7)


def slide_ai(canvas, assets):
    draw_section_label(canvas, "07 // AI ACROSS THE WHOLE BUILD", color=CYAN)
    draw_headline(canvas, "AI wrote, modeled, voiced and verified it", y=PAGE_H - 76, size=32)

    rows = [
        ("DEVIN AI", "Lead implementer + verifier", "Devin coding agent drove implementation and verification passes.", CYAN),
        ("DEEPSEEK", "Implementation sub-agent", "deepseek-v4.1-flash-1214 via AIML API for important coding slices.", CYAN),
        ("TRIPO", "3D assets", "Generated + textured building shells and zombie meshes.", AMBER),
        ("ELEVENLABS", "Voice + SFX", "eleven_v4 TTS + text-to-sound-effects for 35 runtime WAVs.", AMBER),
        ("AI CONCEPT ART", "Art direction", "Concept sheets for city, horde and armory direction.", RED),
        ("BLENDER + PYTHON", "Pipeline automation", "First-person arms / grenade throw authoring + 38 editor scripts.", TEAL),
    ]
    y = 420
    for tool, role, desc, col in rows:
        canvas.setFillColor(hexcolor(PANEL))
        canvas.rect(48, y - 42, 400, 46, stroke=0, fill=1)
        canvas.setFillColor(hexcolor(col))
        canvas.rect(48, y - 42, 4, 46, stroke=0, fill=1)
        canvas.setFont(F_LABEL, 13)
        canvas.setFillColor(hexcolor(TEXT))
        canvas.drawString(62, y - 12, tool)
        canvas.setFont(F_LABEL, 9.5)
        canvas.setFillColor(hexcolor(col))
        canvas.drawString(62 + canvas.stringWidth(tool, F_LABEL, 13) + 10, y - 12, role.upper())
        canvas.setFont(F_BODY, 9)
        canvas.setFillColor(hexcolor(MUTED))
        canvas.drawString(62, y - 28, desc)
        y -= 54

    # pipeline diagram (right)
    canvas.setFillColor(hexcolor(PANEL_2))
    canvas.rect(470, 96, 442, 344, stroke=0, fill=1)
    draw_tactical_frame(canvas, 470, 96, 442, 344, color=CYAN, alpha=0.45)
    canvas.setFont(F_LABEL, 12)
    canvas.setFillColor(hexcolor(CYAN))
    canvas.drawString(488, 416, "RESEARCH -> DELEGATE -> BUILD -> VERIFY")

    stages = [
        ("RESEARCH", "Web + engine research", CYAN, 488),
        ("DELEGATE", "Devin + DeepSeek slices", CYAN, 592),
        ("BUILD", "UE 5.9 C++ + assets", AMBER, 696),
        ("VERIFY", "Smoke 20/20 + probes", TEAL, 800),
    ]
    sy = 330
    box_w = 92
    box_h = 62
    for i, (title, sub, col, sx) in enumerate(stages):
        canvas.setFillColor(hexcolor(col))
        canvas.rect(sx, sy, box_w, box_h, stroke=0, fill=1)
        canvas.setFont(F_LABEL, 11)
        canvas.setFillColor(hexcolor(BG))
        canvas.drawCentredString(sx + box_w / 2.0, sy + box_h - 18, title)
        canvas.setFont(F_BODY, 7.5)
        canvas.setFillColor(hexcolor(BG))
        for j, line in enumerate(wrapped_lines(canvas, sub, F_BODY, 7.5, box_w - 12)):
            canvas.drawCentredString(sx + box_w / 2.0, sy + box_h - 32 - j * 10, line)
        if i < len(stages) - 1:
            canvas.setStrokeColor(hexcolor(MUTED, 0.7))
            canvas.setLineWidth(1.0)
            canvas.line(sx + box_w, sy + box_h / 2.0, sx + box_w + 11, sy + box_h / 2.0)

    canvas.setFont(F_BODY, 10)
    canvas.setFillColor(hexcolor(MUTED))
    canvas.drawString(488, 294, "Every tool's role is disclosed explicitly:")
    canvas.setFont(F_BODY, 9.5)
    canvas.setFillColor(hexcolor(TEXT))
    for j, line in enumerate([
        "- Devin AI + DeepSeek wrote and verified code.",
        "- Tripo generated building and zombie meshes.",
        "- ElevenLabs produced voice lines and SFX.",
        "- AI concept sheets set art direction.",
        "- Blender + Python automated the pipeline.",
    ]):
        canvas.drawString(488, 274 - j * 17, line)

    # lower-right callout: honest scope of AI use
    canvas.setFillColor(hexcolor(PANEL))
    canvas.rect(488, 104, 406, 62, stroke=0, fill=1)
    draw_tactical_frame(canvas, 488, 104, 406, 62, color=AMBER, alpha=0.5)
    canvas.setFont(F_LABEL, 10)
    canvas.setFillColor(hexcolor(AMBER))
    canvas.drawString(502, 146, "SCOPE NOTE")
    canvas.setFont(F_BODY, 8.8)
    canvas.setFillColor(hexcolor(MUTED))
    for j, line in enumerate(wrapped_lines(
            canvas,
            "Runtime enemy AI is a deterministic FSM/Behavior Tree hybrid; "
            "generative AI was used for code, assets, audio and automation, not gameplay runtime.",
            F_BODY, 8.8, 378)):
        canvas.drawString(502, 130 - j * 11, line)
    _footer(canvas, 8)


def slide_engineering(canvas, assets):
    draw_section_label(canvas, "08 // HOW IT IS ENGINEERED", color=CYAN)
    draw_headline(canvas, "Data-driven systems, AI-built in engine", y=PAGE_H - 76, size=34)

    # architecture boxes
    boxes = [
        ("INPUT + PLAYER + WEAPON", "Enhanced Input, weapon slots, noise, flashlight", CYAN, 48, 330),
        ("AI + PERCEPTION + NOISE", "BT/custom FSM, AIPerception, noise rings", RED, 360, 330),
        ("WORLD + TRAPS + DAYNIGHT", "Objectives, spawn director, traps, day/night", AMBER, 672, 330),
    ]
    for title, sub, col, bx, by in boxes:
        canvas.setFillColor(hexcolor(PANEL))
        canvas.rect(bx, by, 250, 74, stroke=0, fill=1)
        draw_tactical_frame(canvas, bx, by, 250, 74, color=col, alpha=0.6)
        canvas.setFont(F_LABEL, 11)
        canvas.setFillColor(hexcolor(col))
        canvas.drawString(bx + 12, by + 50, title)
        canvas.setFont(F_BODY, 8.5)
        canvas.setFillColor(hexcolor(MUTED))
        for j, line in enumerate(wrapped_lines(canvas, sub, F_BODY, 8.5, 226)):
            canvas.drawString(bx + 12, by + 32 - j * 11, line)

    # bottom layer: data
    canvas.setFillColor(hexcolor(PANEL_2))
    canvas.rect(48, 186, 874, 112, stroke=0, fill=1)
    draw_tactical_frame(canvas, 48, 186, 874, 112, color=CYAN, alpha=0.45)
    canvas.setFont(F_LABEL, 12)
    canvas.setFillColor(hexcolor(CYAN))
    canvas.drawString(64, 270, "DATA + GENERATION + VALIDATION")
    cols = [
        ("CSV DATA", "Objectives, balance, layout rows", CYAN),
        ("PYTHON LEVEL GEN", "gen_ruined_city.py", AMBER),
        ("ASSET IMPORT", "Tripo models, audio, textures", TEAL),
        ("VALIDATORS", "validate_layout + wall solidity", RED),
    ]
    cx = 64
    for title, sub, col in cols:
        canvas.setFont(F_LABEL, 10)
        canvas.setFillColor(hexcolor(col))
        canvas.drawString(cx, 244, title)
        canvas.setFont(F_BODY, 9)
        canvas.setFillColor(hexcolor(TEXT))
        for j, line in enumerate(wrapped_lines(canvas, sub, F_BODY, 9, 190)):
            canvas.drawString(cx, 228 - j * 12, line)
        cx += 214

    # code metrics strip
    metrics = [
        ("98", "C++ FILES"),
        ("21K", "LINES IN SOURCE"),
        ("38", "PYTHON SCRIPTS"),
        ("35", "WAV FILES"),
    ]
    mx = 64
    for i, (num, label) in enumerate(metrics):
        stat_block(canvas, mx, 128, num, label,
                   num_color=(CYAN if i % 2 == 0 else AMBER), size=30)
        mx += 220

    # build system tags
    canvas.setFont(F_LABEL, 9.5)
    canvas.setFillColor(hexcolor(MUTED))
    canvas.drawString(48, 60, "UE 5.9 C++  //  Enhanced Input  //  Behavior Tree + custom FSM  //  AIPerception  //  UMG HUD-in-code  //  save subsystem")
    _footer(canvas, 9)


def slide_proof(canvas, assets):
    draw_section_label(canvas, "09 // PROOF + CLOSE", color=CYAN)
    draw_headline(canvas, "Proven in-engine, not just pitched", y=PAGE_H - 76, size=36)

    # evidence metrics
    ev = [
        ("20/20", "SCRIPTED SMOKE", CYAN),
        ("914+", "FRAME AI SOAK, 0 RC ERRORS", TEAL),
        ("38", "EDITOR AUTOMATION SCRIPTS", AMBER),
        ("35", "RUNTIME WAV FILES", RED),
    ]
    mx = 48
    for i, (num, label, col) in enumerate(ev):
        stat_block(canvas, mx, 404, num, label, num_color=col, size=38)
        mx += 220

    # validation evidence list
    canvas.setFillColor(hexcolor(PANEL))
    canvas.rect(48, 150, 400, 200, stroke=0, fill=1)
    draw_tactical_frame(canvas, 48, 150, 400, 200, color=CYAN, alpha=0.5)
    canvas.setFont(F_LABEL, 12)
    canvas.setFillColor(hexcolor(CYAN))
    canvas.drawString(64, 326, "VALIDATION EVIDENCE")
    lines = [
        "Scripted playthrough 20/20 on the final Stage 5 build.",
        "Zero RC errors/warnings in a 914+ frame live AI soak.",
        "Layout + wall-solidity validators in Content/Python.",
        "Screenshot probes verify weapon slots in-engine.",
        "98 C++ files, ~21,214 lines, 38 Python automation scripts.",
    ]
    ly = 300
    for line in lines:
        for j, wline in enumerate(wrapped_lines(canvas, line, F_BODY, 9.5, 360)):
            if j == 0:
                canvas.setFillColor(hexcolor(TEAL))
                canvas.rect(64, ly + 3, 5, 5, stroke=0, fill=1)
            canvas.setFont(F_BODY, 9.5)
            canvas.setFillColor(hexcolor(TEXT))
            canvas.drawString(78, ly, wline)
            ly -= 12
        ly -= 6

    # judging criteria mapping (right)
    criteria = [
        ("GAMEPLAY", "Noise stealth, weapon slots, objective chain, 7 traps."),
        ("USE OF AI", "Devin + DeepSeek code, Tripo assets, ElevenLabs audio."),
        ("TECHNICAL", "Data-driven city, AIPerception, FSM/BT hybrid."),
        ("ARCHITECTURE", "C++ systems + Python generation + validators."),
    ]
    cy = 402
    for head, desc in criteria:
        canvas.setFillColor(hexcolor(PANEL_2))
        canvas.rect(470, cy - 34, 442, 38, stroke=0, fill=1)
        canvas.setFillColor(hexcolor(CYAN))
        canvas.rect(470, cy - 34, 4, 38, stroke=0, fill=1)
        canvas.setFont(F_LABEL, 11)
        canvas.setFillColor(hexcolor(TEXT))
        canvas.drawString(484, cy - 15, head)
        canvas.setFont(F_BODY, 8.5)
        canvas.setFillColor(hexcolor(MUTED))
        canvas.drawString(484 + 100, cy - 15, desc)
        cy -= 46

    # closing line
    draw_flare(canvas, 48, 98, 260, color=RED, alpha=0.7, width=1.6)
    canvas.setFont(F_DISPLAY, 20)
    canvas.setFillColor(hexcolor(TEXT))
    canvas.drawString(48, 66, "One city. One route out. Every sound matters.")
    _footer(canvas, 10)


# ---------------------------------------------------------------------------
# Build
# ---------------------------------------------------------------------------

def build_pdf(assets):
    from reportlab.pdfgen import canvas as pdfcanvas
    from reportlab.lib.units import inch  # noqa: F401  (kept for parity)

    PRES_DIR.mkdir(parents=True, exist_ok=True)
    register_fonts()
    c = pdfcanvas.Canvas(str(PDF_PATH), pagesize=(PAGE_W, PAGE_H))
    c.setTitle("RUINED CITY - AI Game Hackathon Presentation")
    c.setAuthor("RUINED CITY")
    c.setSubject("Hackathon submission deck")

    slides = [
        slide_cover,
        slide_pitch,
        slide_run,
        slide_combat,
        slide_city,
        slide_enemies,
        slide_traps,
        slide_ai,
        slide_engineering,
        slide_proof,
    ]
    for fn in slides:
        c.saveState()
        draw_background(c)
        fn(c, assets)
        c.restoreState()
        c.showPage()
    c.save()
    return PDF_PATH


# ---------------------------------------------------------------------------
# Verification
# ---------------------------------------------------------------------------

EXPECTED_TITLES = [
    "RUINED CITY",
    "A CITY THAT HEARS YOU",
    "ONE ROUTE OUT OF THE CITY",
    "THREE SLOTS",
    "360 X 240 M OF GENERATED RUIN",
    "A FINITE BRAIN",
    "SEVEN WAYS THE CITY KILLS YOU",
    "AI WROTE, MODELED",
    "DATA-DRIVEN SYSTEMS",
    "PROVEN IN-ENGINE",
]


def verify_pdf():
    import fitz  # PyMuPDF
    from PIL import Image as PILImage

    VERIFY_DIR.mkdir(parents=True, exist_ok=True)
    doc = fitz.open(str(PDF_PATH))
    n = doc.page_count
    size_bytes = PDF_PATH.stat().st_size
    mb = size_bytes / (1024 * 1024)
    print(f"[verify] pages: {n}")
    print(f"[verify] size: {size_bytes} bytes ({mb:.2f} MB)")
    print(f"[verify] under 50 MB: {'YES' if mb < 50 else 'NO'}")

    page_imgs = []
    for i, page in enumerate(doc):
        pix = page.get_pixmap(dpi=110)
        out = VERIFY_DIR / f"page_{i + 1:02d}.png"
        pix.save(str(out))
        page_imgs.append(out)
        text = page.get_text().upper()
        expected = EXPECTED_TITLES[i] if i < len(EXPECTED_TITLES) else ""
        present = all(tok in text for tok in expected.split()[:2]) if expected else False
        print(f"[verify] page {i + 1:02d} title present: {'YES' if present else 'NO'} ({expected!r})")

    # contact sheet
    thumbs = []
    for p in page_imgs:
        im = PILImage.open(p).convert("RGB")
        im.thumbnail((480, 270))
        thumbs.append(im)
    if thumbs:
        cols = 2
        rows = (len(thumbs) + cols - 1) // cols
        tw, th = 480, 270
        sheet = PILImage.new("RGB", (cols * tw + (cols + 1) * 12, rows * th + (rows + 1) * 12), BG)
        for idx, im in enumerate(thumbs):
            r, col = divmod(idx, cols)
            x = 12 + col * (tw + 12)
            y = 12 + r * (th + 12)
            sheet.paste(im, (x, y))
        sheet.save(str(VERIFY_DIR / "contact_sheet.png"))
        print(f"[verify] contact sheet: {VERIFY_DIR / 'contact_sheet.png'}")
    doc.close()


def main(argv=None):
    parser = argparse.ArgumentParser(description="Build the RUINED CITY hackathon PDF deck")
    parser.add_argument("--verify", action="store_true",
                        help="Rasterize pages + contact sheet and print checks")
    args = parser.parse_args(argv)

    assets = prepare_assets()
    pdf = build_pdf(assets)
    print(f"[build] wrote {pdf}")
    if args.verify:
        verify_pdf()
    return 0


if __name__ == "__main__":
    sys.exit(main())
