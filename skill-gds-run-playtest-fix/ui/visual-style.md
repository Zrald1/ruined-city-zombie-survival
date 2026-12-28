# Visual style: a UI that belongs to this game
## Derive the style from the game

- **References first.** When a reference image shows a HUD, title or menu, it sets the target: match its placement,
  shapes, lettering and weight ahead of anything else in this file.

- Study the reference images and a screenshot of the game before settling on anything. Name in UI_BRIEF.md the
  world's **material** (carved stone, brass and rivets, holo glass, paper and ink, painted wood, neon tube, pixel
  bevel, chalk, cloth, bone), its **shape language** (chamfered and angular, round and soft, ornate, hard pixel
  steps, thin minimal lines) and its **mood and era**.
- Render the UI with the world's hand: the same outline weight, fill style (flat, painted, pixel), light or dark value
  and corner shape as the sprites. A paper-and-ink game gets cream cards with ink outlines; a neon game gets glowing
  tubes; a carved-stone game gets stone plaques. Never fall back on dark plates.
- Take shapes from objects in this world: a ticket, a stamp, a price tag, a scoreboard, a dial, a wooden rail,
  a ribbon, a sign. Shapes like these give a panel a distinct silhouette where a plain rectangle stays flat.
- Colours draw from the art (`palette.py`): ONE accent for focus, selection, the call to action and the rank-1
  value, red and green only where they carry meaning (damage and healing, danger and safe), plus the game's own semantic colours
  (teams, elements, rarity). Text always contrasts strongly with what sits behind it.

## Button and selection states

- Treat each state as a fill/label pair chosen together: normal, hover, focused, pressed, disabled. In each pair
  the label stands in strong contrast with the fill (dark on light or light on dark), never two light or two dark values.
- The focused or hovered item stands apart by shape or weight as well as colour: a thick accent outline, a marker
  placed beside it, an outlined button turning filled, a small scale-up. A slightly lighter fill alone stays invisible
  in a capture frame.
- A selected card, slot or tile obeys the same rule. Disabled looks muted, yet its label still reads.

## Hierarchy at a glance

- Order the information from the brief. Rank 1 is the largest, highest-contrast element (health in an action game,
  score in an arcade game, the clock in a race against time); rank 2 runs smaller; rank 3 runs smaller again but
  never faint. When everything is bold, nothing is.
- Group with proximity and a shared frame; separate groups with space rather than lines throughout.
- Use a symbol plus a number rather than a word plus a number. Symbols come from one family: same outline weight, same
  size, same palette, rendered in the game's style (code-drawn shapes or the game's own sprites). Never type them as
  Unicode symbols or emoji: the shipped font lacks them (typography.md, Glyphs).
- Pair the widget with the quantity: a bar for a value against a maximum (health, XP, boost), a number for counts,
  pips or icons for tiny counts (lives, bombs), a dial or tape for speed and rates, a strip or mini map for
  movement through a level or track.

## Ways to show information (choose case by case)

1. **In the world:** a health bar above a unit, a counter on the object it counts, a glow on the active item, a
   prompt above a door, an arrow at the screen edge toward an offscreen threat.
2. **Bare symbol and numeral:** an outlined symbol and number directly over the scene, no box.
3. **A world-shaped element:** a stamp, ticket, dial or sign rendered in the game's style that holds the value.
4. **A plate:** only where the scene behind grows overly busy for bare text, and drawn in the world's style.

Mix them: a HUD with one framed rank-1 element and bare secondary numbers reads clearer than a row of identical
boxes. Build bare first (skill.md rule 6): every value starts as a rendered symbol plus a number with an outline or
shadow and no box; a plate joins a single label only after a capture frame shows that label failing
legibility. A plate added before the capture counts as a bug, not a style choice.

## Feedback stays visible

Feedback forms the part of the HUD the player acts on: timers, progress, hit and judgement flashes, state changes,
contextual prompts, score pops, low-HP pulse (skill.md rule 8). Economy — trimming values, shifting values to the
pause screen — never touches feedback. When a frame displays a state change with no visible feedback, that counts as a
missing-feature bug: supply the flash, pop, bar movement or prompt. Rate a HUD by whether the core loop reads in
the capture: a hit lands, a score changes, a timer runs, a state flips — each one on view.

## HUD and screens are styled differently

- **HUD is light.** Light visual weight, at the edges, mostly symbols and numbers. It rests over the art without
  covering it.
- **Screens are rich.** A framed panel or an arranged layout, the wordmark, the world's motif in the frame and
  ornaments, the live game dimmed behind. Here the material shows most.
- Both share the same faces, corner shape, edge colours and icon family, so the game reads as one product.
## The title wordmark

The game's name stands as the hero of the title screen: the display face, large, with a treatment from the world: outline
with drop shadow, two-tone fill or gradient, bevel, inner line, glow for neon, hard offset shadow for pixel art,
open tracking for engraved capitals. An emblem, ornament or subtitle line can surround it. Direct and legible unless
the references letter it otherwise. Built from real fonts, so it holds sharp at every size.

## Signs of a generic UI (fix every one)

- stock theme buttons, flat grey or white boxes, rounded web cards, a bootstrap-like centered column of identical
  buttons over a flat colour;
- that same dark translucent rectangle with a thin accent line behind every value;
- boxes far wider than their text, chips of one kind in different sizes, a two-row banner holding one word;
- a word label (TIME, SCORE, LIVES) attached to every value where a symbol would do;
- the engine stock font at one size and weight everywhere (unstyled), or one neutral sans at one size everywhere;
- a highlighted button whose label vanishes into its fill, or a focus state you can't see;
- empty boxes where a symbol was meant (a glyph the font lacks);
- an end screen holding a bare label on black; a title that is plain text;
- numbers with neither icon nor label; labels in code-case; values no one can act on;
- every panel in a different style, or a style from another world (sci-fi glass on a storybook game);
- one full-width solid bar across the top carrying everything.

## Genre-authentic, not genre-cliche

Take the family's signature elements from genre-hud.md and dress them in this game's world: a SHMUP side column in a
pirate game turns into a ship's ledger with powder-keg bombs; in a synthwave game it turns into a neon grid with chrome numerals.
