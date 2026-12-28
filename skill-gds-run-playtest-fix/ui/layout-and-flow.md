# Layout, scaling and screens

The owner's recurring grievances centre on layout faults: wording laid over HUD boxes, HUD panels colliding
with one another or spilling into the play space, narrow pinched widgets, ragged spacing, clipped headings
and world labels tucked beneath the HUD. Every one traces back to positioning items one at a time
with pixel offsets. Construct a framework where such faults cannot arise. The framework stays unseen:
it fixes positions, not appearance. Most slots carry bare glyphs and figures in the game's manner (visual-style.md); a plate shows up only where the backdrop behind stays busy.

## The skeleton: containers and anchors, before any widget

- **One UI root per layer.** HUD, banners/pop-ups and screens each occupy a separate layer above the game, in that
  sequence. Every layer owns a root that spans the screen.
- **A safe margin.** Within the HUD root, a single margin container holds every cluster away from the screen rim. Every edge
  cluster shares this single margin.
- **Few places, chosen from the HUD budget.** Divide the budget into FEEDBACK (never trimmed, never shifted to pause)
  and VALUES (always / on change / pause only / dropped) first (skill.md rule 8). Then gather the values into clusters
  and hand each cluster one place: a corner, the centre of an edge, or one strip running along an edge. No more than 3 places
  on the play screen plus one transient place for banners and toasts. Frequently one strip or two corners carry
  everything. Leave the remaining places vacant; a vacant corner lets the game show through.
- **Places that cannot collide.** When an edge carries more than one cluster, turn that edge into one row container with
  start, centre and end positions (equal shares for start and end, so the centre stays truly centred) and settle each
  cluster in one position. A container arranges its children one after another, so a cluster that expands pushes or
  wraps inside its position instead of sliding across its neighbour. Panels anchored on their own know nothing of
  each other: the "SUN 0" panel covering the "Timber" chip shows this fault. When a cluster threatens to outgrow its share, settle
  now: fewer items, a second line, smaller text down to a floor, or shift secondary values to the pause screen.
- **Clusters hug the edge.** A cluster fastens to its edge or corner and extends along that edge. A tall, thin
  cluster dangling down from the top into the play space counts as a layout fault, not a style; spread its items out along the
  edge instead.
- **Inside a cluster:** a row or column container of items; each item pairs an icon with a value in a row container,
  vertically centred on one line, framed or bare as the look decides. Text is never set by pixel offsets.
- **Composed with the play area.** When the play area fails to fill the screen (a portrait column in 16:9, a
  square board), set it and the side panels so together they fill the screen, and dress any remainder with frame
  art drawn from the world. No vacant bands of background.

## Measure text before placing it

- Ask the engine to report a text's size in its actual font and size (the adapter names the call) before settling on a box,
  a font size or a position. Work from the longest string and the largest value the game can produce, not the
  first one.
- Give every text one strategy:
  - **Grow with it:** the box hugs the text and expands as the text expands. Numbers use fixed-width digits so a
    counter stays steady; reserve digit room only for values this game can actually reach.
  - **Wrap:** multi-line text wraps at a genuine width (a minimum width or a width the container supplies) with a
    maximum line count, inside a panel that expands with it. A wrapping label given no width collapses to a
    column one character wide: that is the pinched vertical widget.
  - **Fit:** one-line titles and labels shrink to fit their box down to a floor; beyond the floor, shorten the text.
- Never allow a container to squeeze text below its natural size, never clip text to conceal overflow, and size buttons from
  their label plus padding. Lists that can expand (inventory, cards, upgrades, high scores) wrap, scroll or show fewer
  items plus a count; they never shrink the text.

## Spacing, alignment, size

- Choose a single base spacing unit for the game and apply its multiples to screen margins, panel padding and gaps. Gaps
  between groups run larger than gaps inside a group. Nothing touches the screen edge, and a label rests inside its
  frame, never on the frame's edge.
- **Even padding:** the padding is the box's own content margin, matched on all sides (or matched left/right and matched
  top/bottom). The container centres content in the box, with no hand nudging. A box hugs its content; it never
  holds empty space for text that is absent. Give panels, chips or banners no fixed widths.
- Items of a single kind (stat chips, counters, cards, buttons) share a single height, a single padding, a single internal order and
  a single type size. Only the rank-1 value runs larger.
- Centring is literal: screens, titles, menus and banners use centring containers or anchors, never a hand-tuned
  x. Mirrored groups (left and right) carry equal margins and matching heights.
- Text alignment tracks the place: left-aligned on the left, right-aligned on the right, centred in the middle.
  An icon and its number share one centre line and every icon rests in the same box size.
- Size by role, not per label: a handful of text sizes with clear steps (title, heading, body, small). The capture shows
  the frame at 960x540; the smallest text stays readable there.

## One frame

- Build for the game's 16:9 frame. Other window sizes letterbox: the entire frame scales evenly with bars at the
  sides or top. Nothing stretches, nothing gets cut, and no layout relies on the window running larger than the frame.

## World labels and the HUD

- World labels (names over characters, building names, prices, prompts over doors) track their object, so they
  can drift into a HUD group's area. Give them a rule: hide them, or push them back inside the play area, whenever
  their rectangle would overlap a HUD group's rectangle. They draw below the HUD layer, never on top of it.
- Two world labels never overlap each other or the art they name: set them beside or above the object with a
  gap, in a small plate when the art behind stays busy, or show only the nearest or selected one. In 3D, a world label comes from its object's projected screen position and hides when the
  object sits behind the camera or off screen.
- On screens (title, pause, end) world labels hide with the HUD; a name drawn twice in the corner of the
  title is a stray world label.

## Layering and short-lived text

- Stacking runs: game, then world labels, then HUD, then banners and pop-ups, then screens.
- Assign every kind of short-lived text its own place before writing any: banners and toasts (top centre,
  below the top row), the dialogue, clue or choice panel (bottom centre, above the bottom row), the context
  prompt (beside the object, or a fixed spot just above the bottom row), the control hint (a corner or inside the
  bottom strip, gone once each action has been used; never a permanent bar or a panel floating mid-frame). One
  message per place at
  a time: a fresh message replaces or waits for the old one, never draws on top of it. A banner never covers a
  dialogue panel, the hint row or the middle of the play area.
- A banner or pop-up is sized to its message and leaves the action visible; a choice panel covers as little of the
  play area as its choices need.
- A screen covers or dims the HUD; HUD text never shows through a screen's wording.
- Text over the game always carries a legibility treatment: an outline or shadow for short bare text, a mostly opaque
  plate behind longer text.
## Screens

Screens sit over the live game: the title over a gently moving scene, pause over the frozen frame, dimmed, the end
screen over the final state. Title and end screens conceal the HUD and world labels (the end screen shows the final
numbers itself); pause dims them. Every screen gives focus to its main button and makes that focus clear.

- **Fit the frame.** A screen's content forms one centred column inside the safe margin: wordmark, short text,
  buttons, control hint. Measure the column's total height. When it fails to fit with margin to spare, shrink the
  wordmark first (it takes two lines only when both lines fit), then shorten the text; never let the bottom lines
  run off the screen. Cards and lists follow that same rule (a squad card, an inventory, a shop list): measure the
  total height of every row plus padding before placement; shrink or shorten; never run off the bottom edge.
- Buttons in a single menu share one width (the widest label plus padding) and one height, stay clearly smaller than the
  title, and centre as a group.

| Screen | Must have |
|---|---|
| Title | the wordmark, by far the largest element on screen; a call to action naming the input ("Press Space or click"); the control hint; best score when the game keeps one; a short menu with Play first and focused, or no menu at all; no HUD, no world labels |
| Pause | a panel over the dimmed game: Resume (focused), Restart, and the controls as short rows of key caps with one word apiece (not a wall of text); the pause key or button resumes |
| End | a headline (won, lost, time's up), the run's key numbers in the genre's terms, the input for playing again |

Screens stack: pause opens over play and closing it brings play back exactly as it was. Restart resets the HUD with
the game state. No Options or Quit buttons: Quit does nothing in a web build, and a settings screen gets built only
when the request asks for one. Every on-screen button works.
