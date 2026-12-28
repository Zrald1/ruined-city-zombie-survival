# Skill: UI, HUD and input

Scope: the player-facing layer of a game: a HUD linked to live state, title, pause and game-over screens, an arrangement
inside the game's 16:9 frame where nothing crosses, clear fonts and button states, keyboard and mouse through one
input layer, and a control hint on the opening screen. Other skills own game-state flow and UI motion/juice. When
the project already contains a working game, your task covers its UI, HUD and input alone: retain its gameplay, world art
and functionality.

Replaces: `type-ui.md` (the game pack's type and UI module, excluded from packs carrying this skill).

Paths: the game sits in `project/` (swap in your project's folder name wherever this skill says `project/`). This skill's files sit under `skill/ui/`, its tools under `skill/tools/ui/`.

**This file is complete on its own.** Every required rule, the brief template, the symbol kit and the
self-check list are held in this file. The remaining files in `skill/ui/` add depth for the same rules: open
`layout-and-flow.md` and `visual-style.md` (a single read each) only when they sit in your workspace and the HUD is
still unbuilt. Never wait for a file that is absent.

## First: know which tools you have

Check the tools this task handed you. They settle how fonts arrive, how layout gets checked and whether you can view
your game. Record that answer as the first line of `UI_BRIEF.md`.

| You have | Fonts | Layout check | Seeing the game |
|---|---|---|---|
| a shell (a `run` tool, or a terminal of your own) | pull from the skill's font pack using `fonts.py` (typography.md) | `ui_probe.py` and `fonts.py check` | read the capture's screenshot files |
| no shell, but plain font files you can copy into the project | place one display and one body face in `project/fonts/` (typography.md, Route B) | the self-check list below, in code | screenshots, when the capture hands them back |
| only write/read/list files, build and capture | shape the engine's default font with intent (typography.md, Route C) | the self-check list below, in code | frames you record and open yourself |

The third row stands as a complete route, not a fallback: a default font styled with intent, with glyphs verified and
legibility verified, beats a named font the build fails to ship.

`skill/tools/ui/fontpack/*.txt` contains compressed font data that only `fonts.py` can decode. Never read those files with
a read tool: lacking a shell they do nothing, and each one would swallow a large part of your context.

## Must-follow rules: the look (these come first)

1. **The game comes first.** The HUD answers the player's next decision with the smallest element that works; most of the
frame remains the game. Fewer containers than values: related values share a single cluster or strip. Whatever the player
does not need each second appears when it changes (a score pop, a wave banner) or lives in the pause screen.
Nothing hides the player, the action, or what the player aims at.
2. **The references set the look.** Before settling anything, study the reference images and the game's own art.
When a reference shows a HUD, title or menu, copy its placement, shapes, lettering and weight. Otherwise build
the UI out of the world: its material, outline weight, light or dark value, and the objects whose shapes the UI can
borrow. Nothing here is a stock look.
3. **Symbols before words.** A value takes its name from a symbol or from its shape: a row of hearts, a coin with a count, a
clock face, a fuel gauge, pips for bombs. Use a word only where no symbol reads at a glance (text-led genres
like visual novels and word games keep their words). Every HUD value draws on live game state through one
update path. No dummy numbers, debug text, design-phase names, IDs, code-case words or FPS counters.
The play screen carries at most 12 stat-HUD words in total, numbers and single-letter key names excluded; at most 2
word labels sit beside numbers. A word label names a quantity (TIME, SCORE, LIVES). Units
(m, km/h, BPM), identifiers (CAM 01A), state words (LOCKED, SEALED) and button labels fall outside the word-label count.
The text-led exemption covers dialogue, narration and choice text alone; HUD labels, counters and prompts
in a text-led game hold the caps — write 'Text-led: dialogue only' in `UI_BRIEF.md`. Words that form the choices
themselves in a selector list (feed names, menu items, card names) are not stat-HUD words; tally them separately
under `## Counts`.
Tally the words and record the tally in `UI_BRIEF.md` under `## Counts`.
4. **Boxes hug what they hold.** A panel, chip or pop-up runs exactly as big as its current content plus even padding. No
empty halves, no rows held for absent text. Room for growth sits in the number itself (fixed-width
digits sized to values this game can reach), never in a wide box. A banner shrinks down to its message. Tally
boxes against values: boxes < values. Count boxes as framed panels/chips on the play HUD; sub-parts of one
value (digits, pips, bar segments, gauge segments) are not boxes, and chips nested inside another panel
are not counted again. Count values as distinct live HUD values; duplicate encodings of a single value count once.
Record both tallies under `## Counts`.
5. **One family, one size.** Elements of one kind (stat chips, counters, buttons, cards) share a single height, a single
internal order (symbol, then value), a single type size and a single style. They change only to mark the rank-1 value.
6. **Drawn in this game's hand.** The UI draws on the world's own outline weight, fill style (flat, painted, pixel),
light or dark value and shapes, so it reads as drawn by the game's artist. Build in the following order:
  - **Bare first.** Render each HUD value bare: a drawn symbol plus a number, with an outline or shadow, no box.
  - **Capture.** View the frame. Test each bare label against the busiest background it crosses.
  - **Plate only the labels that fail.** Give that label alone a plate, drawn in the world's style. A plate
    added ahead of the capture is a bug.
  - The fallback order for any value runs: show it in the world (on the character, the object, the scenery); bare
    outlined numerals with a symbol; a shape borrowed from the world (a ticket, a stamp, a dial, a sign, a banner);
    a plate only where the scene behind stays busy. Never a stock dark rectangle with a thin border behind any
    value. A plate earns its place only for a label that failed the bare-first capture check; name that label and that
    frame in `UI_BRIEF.md`. Run the bare-first check inside workflow step 4: capture, check, plate the failing
    labels, capture again.
  - **Symbols are drawn, not typed.** Build each symbol from 3–7 primitives (circles, polygons, arcs, lines) in
    a single outline weight — the world's outline weight — with one fill and one accent. Every symbol reaches at least 24 px
    in height at 960x540. A single symbol family covers the whole UI. When a symbol fails to read at a glance at 960x540, use
    the number alone, large, with rank. Never switch back to a word label, never type a symbol as a Unicode
    character or emoji, never let a letter stand in for a picture.

| Value | Symbol | How it is drawn |
|---|---|---|
| Health / lives | heart row, or a bar | heart: 2 circles + triangle, one outline; bar: filled stretch against a maximum |
| Currency / score | coin + count; score alone as a large number | coin: circle + inner mark; score needs no word by its side |
| Time | clock face + numbers | circle + 2 hands set to the current time; never the word TIME |
| Ammo / bombs / small counts | pips | a small shape repeated, one per unit, same size and spacing |
| Progress / charge | bar, dial, or strip | filled length, needle, or a marker sliding along a track |
| Speed | dial | arc + needle + number |
| Key prompt | drawn key cap | drawn box around the key's letter or short name ("Space", "Esc"); arrow keys are drawn arrows, never arrow characters |
| Direction / offscreen threat | edge arrow | drawn triangle pointing offscreen, positioned at the screen edge |

## Must-follow rules: guard rails (they apply to whatever look you chose)

7. **Places, not boxes.** Settle where each cluster lives before building: at most 3 places along the screen edges
(a corner, the middle of an edge, one strip), plus a single transient place for banners and toasts. A place is a
position, not a box: it carries bare symbols and numbers, a world-shaped element or, where the scene is busy, a
plate. Related values share a single place. Most places stay empty; an empty corner lets the game show through.
Set up the places with containers and anchors so clusters cannot slide over each other however their text
changes, and keep each cluster on its edge, growing along it, never into the play area. Nothing floats in the
middle of the play area except world labels and brief pop-ups. Count places as distinct edge positions
in actual use, tallied from the capture frame, not from code slots: two corners on a single edge are two places.
The transient place holds only elements that vanish on their own within seconds; it is not a 4th permanent
place. A 4th place needs, in `UI_BRIEF.md`, the mechanic, the place it would collide with if merged, and why
a merge fails.
8. **Feedback stays visible; economy applies to values, never to feedback.** Divide every HUD item into two lists
in `UI_BRIEF.md` before building:
  - **FEEDBACK — never cut, never shifted to the pause screen:** timers, progress (bar or number), hit and
    judgement flashes, state changes (charged, stunned, weak, early), contextual prompts ("E Open"), score pops,
    low-HP pulse. Economy leaves this list alone. Every HUD item lands in FEEDBACK or VALUES — an item in neither
    list blocks finishing. When the game has a timer, progress, hit/judgement flash, state change, contextual
    prompt, score pop, or low-HP pulse, that item sits in FEEDBACK; that placement is not a judgement call. A
    feedback item is proved by a capture frame showing it, or by the source location + trigger for on-change items
    your recording didn't reach (write the frame or the source location under `## Feedback check`).
  - **VALUES — the economy list:** everything else. Each value appears always (with its symbol), on change, on the pause
    screen only, or is cut. Cutting means removing from VALUES.
  A HUD that cut its feedback for a clean look fails; it is not a clean HUD.
9. **Text fits and reads.** Measure text in its actual font and size before placing it. Every text grows with its
box, wraps inside a real width, or shrinks to a floor and is shortened past that: never clipped, never ended
with "..." to fit, never squeezed to one word or one character per line. Test with the longest string and the
biggest number. Every label, hint and prompt reads in a glance in the 960x540 capture at full strength, never
faint or small. Secondary text runs smaller than body text, never dimmer: it keeps the same strong contrast.
Greyed-out colour belongs to disabled items only. HUD numbers run larger than body text. Every bare label gets an
outline or shadow strong enough to read over the busiest background it crosses — checked on the capture frame,
not taken on trust. Test a bare label on a light background and on a dark background, not on one frame. A bare label
that fails that check gets a plate (rule 6) or a stronger outline or shadow, never a smaller size.
10. **Nothing overlaps.** No text over other text, a HUD element or an icon in its cluster; no cluster above
another; no world label under the HUD (hide it or shift it when it would enter a cluster's area). Short-lived
text has its own place too (banners and toasts, the dialogue or clue panel, the context prompt), and two
messages never occupy a place at the same moment. A screen (title, pause, end) covers or darkens everything behind
it, world labels included. Cards and lists: measure total height with maximum rows and longest strings
before placing, and re-measure whenever the card or list can grow during play; shrink the wordmark first, then
shorten the text; fitting by shrinking stops at the body-text floor — text smaller than that is clipped, not
fitted; a card or list never slips off the bottom edge.
11. **Even padding where there is a frame.** Whatever you frame (a plate, chip, button, panel) carries a real inner
margin, equal on all sides, with content centred, so no text or icon touches its edge. Even padding is
a single base spacing unit (layout-and-flow.md: pick one unit) on every side of framed content, not merely a gap
above zero.
12. **Readable states.** Every button has normal, hover, focused and pressed looks, and in each one the label
stands out strongly against the fill. The focused or hovered button stands out in a glance by more than a small
colour shift (an outline, a marker, a filled-versus-outlined swap). Set each state's label colour alongside
its fill.
13. **Only glyphs the shipped font has.** Icons are drawn as shapes or pulled from the game's sprites, never typed as
Unicode symbols or emoji. With the engine's default font, hold on-screen text to letters (accents included),
digits and plain punctuation. A missing glyph appears as an empty box. Check every hint string for a glyph
before finishing: a missing glyph in a lasting hint is a flaw. Verify the strings as built at runtime,
including key names and characters inserted by code, not just the literal strings in scripts and scenes.
14. **A chosen typeface, honestly.** With a shell, fetch real fonts from the pack; without one, shape the default
font with intent: build one FontVariation per role from ThemeDB.fallback_font (weight, spacing, slant) and one
LabelSettings per role (size, outline, shadow) — weight, spacing, case, outline, shadow and size steps per role
(typography.md, Route C; the adapter names the calls). Never name, comment or summarise a font the build
fails to truly ship and load.
15. **Keep the world's dimension.** When the references or the GDD show a 3D world, the game remains a 3D scene and the
UI is a 2D layer over it. Never flatten the game to 2D to simplify the UI.
16. **Real screens that fit.** The title carries the game's name as a designed wordmark plus a call to action; pause
darkens the frozen game and offers resume and restart; the end screen says won or lost, the run's key result and
how to play again. Every screen's content sits inside the frame with room to spare.
17. **One input layer.** Gameplay and UI read named actions alone. The keyboard alone can start, run the core action,
pause and restart; every menu also answers mouse clicks. The first screen shows how to play with the real
keys; that hint drops away once each action has been used and never remains as a permanent bar (input.md). A
control hint, tutorial card, objective line, or contextual prompt that remains on screen after its action has been
used counts as the permanent hint, whatever it is called. Check the hint on two play frames at least 10 s apart: it
stays missing from both.
18. **Look before you finish.** When you can view captured frames, run the self-check list on them and repair what
fails before you call done. When you cannot, run the same list against the scene and the code.
19. **Keep it running.** The game still starts without errors and runs from start to end. Load themes and fonts at runtime
as `skill/ui/adapters/godot.md` directs. The project holds no hidden files or folders (names starting with a dot, such as
`.gdignore`): exports skip them, so resources there go missing.

Rules 7–19 serve as guard rails, not a look. Once your frames pass them, direct the rest of your effort to rules 1–6
and to rule 8's feedback: economy plus this game's style, not more boxes.

## Workflow (do these in order)

1. **Take stock.** The tools (table above); the screens; each HUD value with the state variable it shows,
split into FEEDBACK and VALUES (rule 8); the input actions; what the reference images show (their HUD, if any,
and whether the world is 2D or 3D). In edit mode, capture the bare game first and hold onto that frame: it is what
the HUD must never hide. With a shell, execute `python3 skill/tools/ui/ui_probe.py --project project --out /tmp/ui_probe0`.
2. **Write `UI_BRIEF.md`** (decisions alone, under 40 lines):
  - the tools and the font route;
  - genre family and the signature HUD element to build (genre-hud.md);
  - the HUD budget, divided into two lists: FEEDBACK (each item with how it appears and the frame that will prove it)
    and VALUES (each value with its state variable and how it shows: always with its symbol, on change, pause
    screen only, or cut). List the clusters (at most 3 on the play screen) and assign each cluster one place; a 4th
    place, when one is required, with the mechanic, the place it would collide with if merged, and why a merge
    fails; cards/lists with their largest total height;
  - the look: what the references reveal, the world's material, shape language, outline weight, light or dark value,
    and the objects of this world the UI can take shapes from; colour roles (with a shell:
    `python3 skill/tools/ui/palette.py <reference images or a screenshot>`);
  - the symbol for each value, drawn from the table in rule 6;
  - the font plan for your environment (which faces, or how the default font gets shaped per role);
  - the button-state colours as fill/label pairs;
  - the input actions, the first-screen hint and when it falls away;
  - `## Counts` (boxes, values, HUD words, word labels, places, cards with largest total height),
    `## Feedback check` (each feedback item and the frame or source location that backs that item) and
    `## Probe exceptions` (blank at the start).
3. **Build in the following order:** the UI layers and the places for your clusters, then the theme (fonts, colours, button
states), the HUD clusters (bare first, rule 6), title, pause and end screens, input and the control hint. Craft
the widgets yourself, shaped by this game.
4. **Check after every UI change.** With a shell: run `ui_probe.py` (repair every ERROR) and
`python3 skill/tools/ui/fonts.py check --project project` (repair every ERROR). Each WARN gets a repair or a
one-line justification under `## Probe exceptions` in `UI_BRIEF.md`; no unjustified WARN at finish. In every
environment: capture, then work through the self-check list on the frames you can view, or on your code when you
cannot. Record the counts under `## Counts` from the latest capture, not from recall. Repair, rebuild, capture.
5. **Finish** only after the self-check list passes on the latest capture with its counts noted down, the probe's
WARN list is pasted word for word under `## Probe exceptions` with one line per WARN, the probe shows errors=0 with
no unjustified WARNs, the keyboard alone can start, run, pause, resume and restart, every menu button answers
a click, and the game still completes start to end.

## Self-check list (the visual pass)

Work through every item on each frame you can view (title, play at its busiest, a late play frame, a pop-up, pause,
end). Without frames, judge each item from the scene tree and the code. Any "no" is a bug to fix at once. Check the look first:

1. **Room for the game:** is most of the frame still the game, and does the HUD cover nothing the bare game showed?
2. **Economy:** is every box no bigger than its contents? Could two boxes merge into one cluster, or a box turn into bare symbols
and numbers? Is there a word a symbol could stand in for? Boxes < values — note both counts.
3. **This game's hand:** does the UI read like the references and the world (their shapes, outline and lettering),
or like any stock dark panel? Is the rank-1 value the clearest thing in view?
4. **Hint:** is the control hint removed once each action has been used, and does nothing permanent float mid-frame?
Check two play frames at least 10 s apart: the hint remains absent from both.
5. **Feedback:** is every item on the FEEDBACK list shown in a capture frame, or proved by its source location +
trigger? State the frame or the source location for each item.

Next, the guard rails:

6. **Places and collisions:** is every cluster on its edge or corner, with an open play area? Does any text touch
or overlap other text, an icon, another cluster or a world label? Places: at most 3 plus a single transient place. A
4th place is allowed only with the mechanic, the collision, and why a merge fails recorded in `UI_BRIEF.md`.
7. **Fit:** is any text clipped, truncated, ended with "...", wrapped one character per line or compressed? Does every
screen and every card stay in the frame with margin, including at the bottom edge?
8. **Legibility and states:** does every label, hint and prompt come through in a glance at full strength, including each
bare label over the busiest background it crosses? Is the focused or hovered button clear and its label
readable, and is every framed thing padded evenly? HUD words: at most 12 stat-HUD words; word labels beside
numbers: at most 2. Text-led exemption: dialogue only; HUD labels, counters and prompts respect the caps.
9. **Glyphs and type:** is there any empty box where a symbol or letter should sit? Does the text use the chosen
faces, or the default font styled with intent, with clear size steps? Did every hint string clear the glyph check?
10. **Dimension:** when the references are 3D, is the game a 3D scene with the UI placed over it?
