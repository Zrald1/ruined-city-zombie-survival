# Checking: UI self-review cycle

Run this check after each UI pass and ahead of finishing. Which checks you can run depends on your toolset (skill.md, "First: know
which tools you have"); the self-check list in skill.md holds in all setups.

## 1. Inspect captured frames (whenever possible)

- **Where the frames come from.** Record a fresh build yourself and pull frames spread across the run, then open them. If no image ever shows up, you cannot see the game: do the code pass (section 3).
- **What to do with them.** Walk the self-check list in skill.md across every frame, item by item, and note the
  failures (in `UI_BRIEF.md` under `## Visual pass`) ahead of fixing anything: "top-right objective box hangs
  down into the play area", "RESUME label invisible when focused", "empty box before the coin count". Fix all of
  them, rebuild, capture again and repeat the pass over the new frames. Two passes is typical; halt when a pass
  uncovers nothing.
- **Screens a play recording skips.** Ordinary play seldom shows the title, pause and end screens for long. If you have the iterations, inspect them once: briefly set the
  game to open on that screen and disregard start input, capture, look, then undo. Otherwise examine them in code
  (section 3) with added care: they are where clipped titles and unreadable focused buttons hide.
- Compare play frames against the bare-game frame from the start: the HUD should conceal nothing the bare game showed.

## 2. Using a shell: the probe and the font check

```
python3 skill/tools/ui/ui_probe.py --out /tmp/ui_probe --project project
python3 skill/tools/ui/ui_probe.py --keys "1.5:enter,4:p,6:escape" --project project --out /tmp/ui_probe
python3 skill/tools/ui/fonts.py check --project project
```

The probe runs the game in a scratch copy at 960x540 (your project stays untouched) and measures each visible
Control: rects, text size in its true font, anchors. It runs headless in roughly 10-20 s; the `mode:` line states
whether genuine screenshots were possible. Default moments: `title` at 1.5 s, `play` 3 s after the start key, `pause`.
If `moments:` lists no `play` or `pause`, your start or pause input failed for a player as well.

1. Read the opening line: `UI_PROBE errors=N warnings=M (...)` — at the default ratios the (...) reports the 16x9
   outcome alone; add `--ratios 16x9,9x16,4x3` for all three.
2. Resolve every ERROR. Each WARN gets a fix or a one-line justification under `## Probe exceptions` in
   `UI_BRIEF.md` naming the mechanic that requires that layout. Paste the WARN list verbatim under
   `## Probe exceptions`. Rerun until `errors=0` and no WARN is unjustified. The style WARNs (`hud_heavy`,
   `word_labels`, `box_too_big`, `family_size`) are the checks for skill.md rules 1–6: a clean ERROR count with
   unjustified style WARNs is not a pass.
3. `fonts.py check` has to output `FONTS_CHECK errors=0`: fonts placed outside a `.gdignore` folder, preloaded,
   and no character lacking a glyph.

| finding | indicates | repair in Godot |
|---|---|---|
| `text_cut` (E) | text extends beyond the screen edge at some aspect | anchor it to its own edge inside the full-rect margin container; never use absolute x/y tuned to one resolution |
| `text_overflow` (E) | text broader/taller than its panel or button, hidden lines, clip/ellipsis swallowing words | let the box expand (PanelContainer + box containers); or wrap at a real width; or shrink to fit |
| `text_overlap` (E) | two texts stacked on each other: banner over HUD, label over an icon, world label beneath the HUD | a separate container per group so items stay apart; hide HUD and world labels while a screen is up |
| `tiny_text` (W/E) | type too small for the frame | increase `font_size` (sizes relative to the frame height) |
| `off_center` (W) | anchored at the centre yet offsets lack symmetry | `CenterContainer`, or the midpoint of an equal-share row |
| `text_touches_border` (W) | missing inner padding | give the stylebox `content_margin_*` on every side |
| `default_font` (W) | the engine's built-in font | add a font (shell), or style the default font per role (typography.md Route C) |
| `hud_on_title` (W) | HUD visible behind the title | keep the HUD layer hidden until play starts |
| `uneven_menu` (W) | buttons in one menu at different sizes | a single width for the column (widest label + padding) |
| `title_not_dominant` (W) | the title is not clearly larger than the buttons | make the wordmark the biggest text on screen |
| `debug_text` (W) | TODO, fps:, code-case names, null/NaN, GDD phase names on screen | player wording, or delete |
| `hud_covers_play` (W) | HUD panels or a leftover overlay at the screen middle | shift clusters to edge spots; hide tutorial cards after a few seconds |
| `low_contrast` (W, screenshots only) | text colour near what lies behind it | outline/shadow or a backing plate; verify button states too |
| `box_too_big` (W) | a panel far larger than its content | drop minimum sizes and EXPAND flags on HUD boxes; hide empty rows |
| `family_size` (W) | sibling chips of one kind at different sizes | a single font size, padding and height for the family |
| `hud_heavy` (W) | the HUD takes a large share of the frame or uses many boxes | combine clusters, show secondary values on change, bare symbols + numbers |
| `word_labels` (W) | word labels (TIME, SCORE, LIVES) beside numbers | one drawn symbol per value |

Complete detail lives in `/tmp/ui_probe/ui_probe.json`. Text drawn with `draw_string()` stays invisible to the probe.

## 3. Without frames: the code review

Work through the self-check list using the scene tree and scripts:

- **Economy and look:** count the boxes: fewer than the values they display, none wider than its content, and bare
  symbols and numbers wherever the scene allows; the styling follows the references and the world. Record the
  counts (boxes, values, HUD words, word labels, places) in `UI_BRIEF.md` under `## Counts`. Inspect the late play
  frame (at least 10 s in): the control hint is absent. Test every bare label against the busiest background it
  crosses: outline or shadow strong enough to read, or a plate on that label alone.
- **Places and collisions:** every cluster sits in one spot on an edge inside the margin container; no Control
  under a container sets `position`; no two clusters share a spot; world labels have an overlap rule against the HUD.
- **Fit:** for each label, the longest string it can display, measured with its real font and size
  (`get_string_size`), fits its spot; each wrapping label has a real width; the title column's total height fits
  the frame with margin.
- **Padding:** each panel's stylebox carries equal content margins and its child sits centred.
- **States:** for each button style, each state's label colour against that state's fill differs clearly in
  lightness (dark on light or light on dark); the focus style is an outline or a different strong change.
- **Glyphs:** scan each string in scripts and scenes for characters outside letters, digits and ordinary
  punctuation; swap each for a drawn icon or a word.
- **Fonts:** each font a script names exists as a file in the project outside any `.gdignore` folder, or the UI
  uses the styled default font and states so.
