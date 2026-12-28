# art-source.md: concept mockups first, then build the UI in code

Use this file only when this task gave you an image-generation tool. Without one, skip it: build from the reference
images in `inputs/` and the guidance in visual-style.md.

Code-first UI tends to resemble a plain website. Fix: generate concept mockups of the real screens in the
game's art direction, pick one, then rebuild it in code with real fonts and layout. The mockup is a target picture
only: it never goes into the game. Run unattended: call your image-generation tool yourself, no asking, budget **4 calls**
(~20 s each). Scratch folder: a work folder outside the game project (never inside `project/`), unless your tools can only write
inside the project; then use `project/ui_mock/` and remove it before you finish.

## 1. Brief (2 min)
In `UI_BRIEF.md` under `## UI mockup brief` record:
- `world style:` what the UI is drawn with in this world: outline weight, fill style (flat, painted, pixel), light or
  dark, and 2-3 objects of this world it can borrow shapes from (a ticket, a stamp, a sign, a dial), with the
  GDD/reference detail that supports it.
- `palette:` run `python3 skill/tools/ui/palette.py inputs/*.png` and take base/surface/ink/accent hexes.
- `HUD content:` only the always-visible values from your HUD budget, each as its symbol (`heart row for lives,
  coin + count, clock dial for the timer`). No control hints (they live in the first seconds), no GDD phase names,
  no debug text.
- `screens:` title, pause and end, each carrying its real content.

## 2. Calls (fixed order)
`image_paths`: a current screenshot of the build when you hold one (edit mode: always), plus 1-2 reference images.
Copy each saved image to a stable name at once, e.g. `cp <saved file> work/ui_mock/hud_A.png`.
1. **Directions, 1 call:** "ONE image with THREE different concept mockups of the {HUD over gameplay | title}
   side by side, thin gaps, each a 16:9 screen" + world style + palette words + content list. Ask for three
   genuinely different approaches, one of them with no boxes at all (values drawn into the scene or as bare
   symbols and numbers). Panels come out narrower than 16:9: judge approach and style, never proportions.
2. **Chosen direction, full 16:9, 1 call per screen** (HUD, title, game-over/pause = 3 calls max), each with the
   picked direction image added to `image_paths` so all screens share a single style.

Prompt pattern (fill `{}`; keep the wording concrete):
```text
The first attached image shows a screenshot of the current build of this game. Keep the game world, camera and
colours exactly as they are; rework ONLY the UI overlay, drawn in the same style as the game's art ({world
style}), palette {hexes}. Show exactly: {HUD content as symbols, with positions}. Most of the frame remains the game:
a small HUD along the edges, symbols instead of word labels, boxes only where the scene is busy and each box hugging
what it holds. One dominant element, nothing meeting the screen edges. 16:9 screenshot, no device frame, no
watermark.
```
"Keep the world, change only the UI" matters: with concept art alone the model repaints the whole world, and you
end up comparing your build to scenery you cannot match.

## 3. Pick one (write the scores in UI_BRIEF.md)
Rate each candidate 0-2 on: **style** (UI clearly drawn in the game's own style and shapes, not stock plates),
**economy** (small HUD, symbols over words, no oversized boxes, most of the frame is the game), **readability**
(values readable at 960x540 over the scene), **buildable** (can be made with StyleBoxes, `_draw()` shapes, gradients,
the bundled fonts in the time you have), **fit** (shows only the content list; no invented mechanics). Best total
wins; tie -> the more economical one.

## 4. Extract a spec from the winner (not pixels)
- Layout: where each cluster sits (corner, edge, centre) and how large the HUD is overall. Take placement and
  approach from the mockup, never box sizes: the image model draws boxes around invented text, so its boxes are
  the wrong size for the content.
- Type: name the letterform (carved serif caps, condensed sans, rounded, pixel) and find the closest faces with
  `python3 skill/tools/ui/fonts.py suggest --brief "<those words>"` +
  `specimen --fonts <display-id,body-id> --title "<title>" --out /tmp/fonts_spec.png`; title face + one body face.
- Styling per element: fill, outline, corner or silhouette, shadow, ornament, symbol style.
- Colours: `python3 skill/tools/ui/palette.py work/ui_mock/<winner>.png` yields accent/ink/surface.
- Text in the mockup is a hint; use GDD-true wording and live values, never copy invented figures.

## 5. Build it in code (Godot)
- Shapes: draw world-shaped elements in `_draw()` (a ticket with notched corners, a stamp, a dial) or use the
  game's own sprites; plates as StyleBoxes only where the scene is busy. Each box hugs what it holds.
- Symbols: drawn in the game's outline weight and palette (polygons with an outline in `_draw()`, or the game's own
  sprites scaled down), a single family across the whole UI.
- Title: real font + outline + shadow copy + accent fill or gradient, bordered by the world's motif.
- Never place the mockup (or crops of it) as a texture, background or overlay.

## 6. Close the gaps (2 rounds)
Grab a preview capture of the same screen, then
`python3 skill/tools/ui/mockup_compare.py work/ui_mock/<winner>.png <shot.png> -o work/ui_mock/cmp_<screen>.png`
and open the image (if the tool fails, open the mockup and your frame side by side yourself). In UI_BRIEF.md note
the 3 biggest gaps (`HUD bigger than the mockup's`, `score chip is a plain box, mockup has a ticket`, `title has no
frame`). Fix them, re-shoot, compare again. Stop after 2 rounds; layout and readability beat ornament detail.
Run `ui_probe` again after the changes.

## Avoid
- No mockup = no comparison; no comparison = the old website look. Run the compare.
- Photoreal or a different art medium than the game: name the game's medium; never "realistic", "render", "4k".
- More than 4 calls: a retry has to change the prompt (same prompt + images gives nearly the same picture).
