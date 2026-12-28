"""One-shot repair of 1252-misread UTF-8 in S1 integrated files. ASCII-only source.

Usage: python Content/Python/fix_mojibake.py (exit 0; idempotent).
Targets: Source/*.{h,cpp,cs}, Content/Python/*.py, Content/RuinedCity/*.{csv,md}.
All non-ASCII chars below are built with chr() so the source stays pure ASCII.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

E2 = chr(0xE2)    # a-circumflex: first byte of E2 80 xx read as 1252
EU = chr(0x20AC)  # euro: byte 0x80 read as 1252
DG = chr(0x2020)  # dagger: byte 0x86 read as 1252
C2 = chr(0xC2)    # A-circumflex: first byte of C2 xx read as 1252
A7 = chr(0xA7)    # section: second byte of C2 A7
RDW = chr(0x201D)  # right double quote (1252 byte 0x94)
LDW = chr(0x201C)  # left double quote (1252 byte 0x93)
TM = chr(0x2122)   # trademark (1252 byte 0x99)
RSQ = chr(0x2019)  # right single quote (1252 byte 0x92)
EM = chr(0x2014)   # proper em-dash (authored, not mojibake)
EN = chr(0x2013)   # proper en-dash
LSQ = chr(0x2018)  # proper left single quote
BOM = chr(0xFEFF)

RULES = [
    (E2 + EU + '"', "--"),       # em-dash triplet, straightened tail
    (E2 + EU + RDW, "--"),       # em-dash triplet, original tail
    (E2 + EU + LDW, "-"),        # en-dash triplet
    (E2 + EU + TM, "'"),         # right single quote triplet
    (E2 + DG + "'", "->"),       # rightwards arrow triplet, straight tail
    (E2 + DG + RSQ, "->"),       # arrow triplet, original tail
    (C2 + A7, "section "),       # section-sign pair
    ("Interac" + C2 + "tPrompt", "InteractPrompt"),  # soft hyphen victim
    (EM, "--"),                  # proper em-dash
    (EN, "-"),                   # proper en-dash
    (LSQ, "'"),                  # proper smart singles
    (RSQ, "'"),
    (LDW, '"'),                  # proper smart doubles
    (RDW, '"'),
    (A7, "section "),            # lone section sign (after pair rule)
]

TARGETS = []
for base, exts in (("Source", (".h", ".cpp", ".cs")),
                   (os.path.join("Content", "Python"), (".py",)),
                   (os.path.join("Content", "RuinedCity"), (".csv", ".md"))):
    root = os.path.join(ROOT, base)
    for dirpath, _, files in os.walk(root):
        for f in files:
            if f.endswith(exts):
                TARGETS.append(os.path.join(dirpath, f))

fixed_files = 0
for path in sorted(TARGETS):
    with open(path, "r", encoding="utf-8") as fh:
        text = fh.read()
    text = text.lstrip(BOM)
    n = 0
    for old, new in RULES:
        k = text.count(old)
        if k:
            text = text.replace(old, new)
            n += k
    if n:
        with open(path, "w", encoding="utf-8", newline="") as fh:
            fh.write(text)
        fixed_files += 1
        print("FIXED %s n=%d" % (os.path.relpath(path, ROOT), n))
    left = re.findall(r"[^\x00-\x7F]", text)
    if left:
        uniq = sorted(set("U+%04X" % ord(c) for c in left))
        print("LEFTOVER %s n=%d (%s)" % (os.path.relpath(path, ROOT), len(left), ",".join(uniq)))
print("MOJIBAKE-FILES=%d" % fixed_files)
sys.exit(0)
