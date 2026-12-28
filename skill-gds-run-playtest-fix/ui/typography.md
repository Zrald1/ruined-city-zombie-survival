# Typography: a chosen typeface in every environment

Games that skip this step ship with the engine's default font, and plenty display empty boxes in place of symbols.
Choose your route from the tools at hand (skill.md, "First: know which tools you have"), and never claim a font
the build fails to ship.

## Route A: you have a shell (install from the font pack)

The skill carries 130 installable faces plus 2 symbol fallbacks (fantasy, blackletter, horror, sci-fi, DIN, pixel, sports, comic,
handwritten, western, art deco, stencil, neon, plus body and mono faces) as compressed text that `fonts.py`
decodes. They run offline.

```bash
# 1. Words drawn from the GDD: setting, era, material, mood, genre (never the game's name)
python3 skill/tools/ui/fonts.py suggest --brief "gothic crypt, iron and candle wax, dread, dark fantasy" --title "ASHEN CRYPT"
# 2. Render the candidates it printed, using the real title, then LOOK at the PNG (skip when it fails: no engine binary)
python3 skill/tools/ui/fonts.py specimen --fonts cinzel-bold,grenze,alegreya-sans --title "ASHEN CRYPT" --out /tmp/fonts_spec.png
# 3. Install ONE display + ONE body (+ a numbers face if neither carries tabular digits; alegreya-sans already carries them, so this example lists two faces)
python3 skill/tools/ui/fonts.py install cinzel-bold alegreya-sans --dest project/fonts
# 4. After wiring them in, and once more before you finish
python3 skill/tools/ui/fonts.py check --project project
```

- Faces that fit equally well appear in a different order for each title, so similar briefs do not all end up
  looking alike: judge the specimen, never take the first line.
- `install` writes the font files under `<dest>/files/` as ordinary project resources (the web export packs them),
  the licences, and `<dest>/font_loader.gd`, and prints the GDScript lines to use. Use them as printed. Never set a
  project-wide custom theme or font in project settings (it wrecks a fresh import); apply the theme at runtime.
- Never place font files in a folder holding a `.gdignore`, and never leave any hidden file (a name starting with a
  dot) in the project: the engine skips such a folder, so the web export ships without the font and every label
  falls back to the default font. `check` reports
  both as ERRORs.
- `check` prints `FONTS_CHECK errors=N`; fix every ERROR. It also lists characters in your strings that no shipped
  font handles.
- No suitable face in the pack? A shell environment can also draw on system fonts (`/usr/share/fonts`). Check its licence allows shipping it in a game first, then copy one `.ttf`/`.otf` into `project/fonts/` (no `.gdignore`) with its licence, then load it as a resource.

## Route B: no shell, but a tool copies font files into the project

Some workspaces provide plain font files you can copy. Then:

- Pick from the list by the world's material and mood (see "Choosing from the world" below): one display face, one
  body face, and a symbol fallback when the library holds one.
- Copy them into `project/fonts/` (an ordinary folder, never one with a `.gdignore`) and load them at runtime with
  `load("res://fonts/<file>")` as a `FontFile`; attach the symbol font as a fallback of the others.
- The skill's own font pack (`skill/tools/ui/fontpack/*.txt`) is compressed text needing `fonts.py`: it cannot be copied
  as a font file. Without a library or a plain font file to copy, use Route C.

## Route C: no font files (write/read files, build and capture only) — style the default font

Adding a font file is impossible here, so make the default font look chosen. Build a small set of styles from it, one per
role, and apply them everywhere (the adapter names the engine calls):

- **Weight:** a heavier synthetic weight for the wordmark and big numbers, the regular weight for body text.
  Secondary text stays smaller or plainer, never fainter: it keeps the same strong contrast as everything else.
  Weight conveys more character than colour.
- **Spacing and case:** open letter-spacing on short uppercase labels and on the wordmark; normal spacing and mixed
  case for sentences. A slight slant or a horizontal squeeze/stretch is a valid display treatment when it fits the
  world (speed, wind, engraving); leave body text upright.
- **Outline and shadow from the world:** a thick dark outline for a cartoon world, a hard offset shadow for
  pixel or arcade worlds, a soft wide shadow for painted ones, an inner/outer two-tone (two layered labels) for a
  sign or a stamp. Every HUD and banner string gets an outline or shadow strong enough to read over the busiest
  backdrop.
- **Size steps:** three or four sizes with clear jumps (wordmark, heading, body, small). The wordmark is by far the
  largest text on that screen.
- **Colour roles:** ink and accent from the game's palette, each strongly contrasting with what sits behind it; one
  accent for the focused item and the rank-1 value. Greyed-out colour serves disabled items alone.
- The wordmark carries the theme: heavy weight, open tracking, a world-derived outline and shadow, a
  two-tone fill or a gradient, an emblem or ornament drawn with shapes alongside it.

In `UI_BRIEF.md` and in your final summary, call it what it is ("the engine's default font, styled: heavy tracked
caps with an ink outline for titles"), never the name of a font absent from the project.

## Roles (all routes)

- **Display**: title, game-over and wave banners. A few words, large. This is where the theme resides.
- **Heading**: menu items, panel titles. The display face reduced, or the body face in bold caps.
- **Body**: hints, dialogue, descriptions. Legibility before flavour.
- **Numerals**: score, timer, ammo, HP. Fixed-width digits so a counter never jitters.

## Choosing from the world (Route A)

Ask what the game's letters would be built from and who would have made them: chiselled stone, a monk's pen, a stencil
on a crate, a neon tube, a cockpit display, chalk, a comic letterer's brush, an 8-bit ROM. Pick the face whose
construction matches. Pick by mood and material first, era second, genre last. If two candidates fit, take the
plainer one. Cap it at two families plus a numerals face when the counters need one; contrast on one axis only (ornate display with a
plain body, serif with sans). Decorative and caps-only faces serve short titles alone, never sentences.

## Hierarchy and legibility

Signal importance with size first, then weight, then case and letter-spacing. Colour separates text by role, not by
importance. Never signal low importance by making text faint or tiny: small grey hint text over the scene is the
most common legibility failure in capture frames. HUD text sits on a moving scene: outline or shadow first, a plate only where the scene remains too busy.
Thin faces need larger sizes. Small word labels (TIME, SCORE) are where tiny text comes from: replace them with
symbols. Verify sizes at 960x540, the capture size.

## Glyphs: only characters the shipped font has

- **Default font (Route C):** letters (accents included), digits plus ordinary punctuation (. , : ; ! ? ' " - ( )
  / + % & #, dashes and ellipsis) are safe. Arrows, stars, hearts, check marks, crosses, card suits, box / block
  characters, geometric shapes, weather, gears and every emoji are absent: they render as empty boxes. Draw those as
  shapes or use the game's sprites.
- Check every hint string for a glyph before finishing: run the glyph check over the hint text itself and over
  strings assembled at runtime, not just the HUD numbers. A missing glyph in a hint the player sees for the first seconds is a defect, and it hides
  behind a probe run that only checks labels. HUD numbers are larger than body text; thin faces take larger sizes.
- **Pack fonts (Route A):** faces cover Latin-1 plus common punctuation; the loader attaches bundled symbol
  fallbacks for simple marks, and `check` flags anything with no glyph at all. Icons stay drawn, not typed.
- Key caps in hints are drawn boxes holding a letter or a short key name inside ("Space", "Esc"), not arrow
  characters. Arrow keys become drawn arrows.
- Before finishing, search your scripts and scenes for any character beyond the safe set above, and replace it.

## No overflow, ever

Every string fits its box in the game's 16:9 frame. Measure with the font before placing; wrap body text within a
real width, shrink titles to a floor, or shorten. Centred means centred on the measured span.

## Pixel fonts (Route A)

The loader switches antialiasing, hinting and subpixel positioning off. Use only whole multiples of the native size
(`Fonts.size_for(id, n)` rounds to one) and leave the UI unscaled or integer-scaled.

Reference alone, never copy: the shape of the wiring that `install` prints.
```gdscript
const Fonts := preload("res://fonts/font_loader.gd")
Fonts.apply_theme($UI, "alegreya-sans", 22)
$UI/Wordmark.add_theme_font_override("font", Fonts.get_font("cinzel-bold"))
$UI/Counter.label_settings = Fonts.label_settings("alegreya-sans-bold", 32, Color.WHITE, 6, Color(0, 0, 0, 0.85))
```
