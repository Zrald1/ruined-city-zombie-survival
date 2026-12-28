# Input: a single layer for keyboard and mouse

## Actions, rather than keys

- Set up named actions (move_left/right/up/down, primary, secondary, pause, confirm, back, restart). Gameplay and UI
  read actions alone; keys and mouse buttons serve as bindings of those actions.
- Bind just the keys the request names, with its meanings. Where keys are open: WASD and arrows move, Space or
  Enter serves as the main action, a nearby key (Shift, X, K) the second one, Esc or P pauses, R restarts from the pause
  or end screen. Mouse-driven games (aim, point, drag) bind the mouse buttons as actions too.
- Discrete actions trigger on the press; continuous ones are read every frame. Release held actions when a screen
  opens or the game pauses, so nothing continues firing.

## Screens and focusing

- At the title, Enter, Space and a click all start. Each menu works with keys (arrows, Enter, Esc for back) and
  the mouse (hover and click) together; switching between them never strands the player.
- Every screen focuses its main button on open and displays focus clearly, not by colour alone, with the label still
  legible on the focused fill (visual-style.md, states).
- While a screen is open, gameplay disregards input; when it closes, a held key does not leak into play.

## The control cue

- The opening screen (the title, or the opening seconds of play when there is no title) presents how to play in one to
  three items: move, the main action, plus pause when the game has one. Show key caps and a mouse button drawn in the UI style (a drawn
  box holding the key's letter or short name inside; arrow keys as drawn arrows, never arrow characters), not a wall
  of wording.
- It vanishes once the player has used each action (or after the opening seconds of play); it is not a
  lasting HUD element. The full list lives in the pause screen. Context prompts are the exception: a small
  "E Open" beside a door or a "Hold to charge" at the moment it matters.
- Inspect it on a play frame at least 10 s in: the hint is absent from that frame. A hint still visible there is
  a bug, even when the code claims it fades.
- Prompts name the actual bindings ("Space", "Left click"), never "the jump key".

## The mouse

- Buttons carry hover, pressed, focus and disabled looks from the theme. Decorative full-screen layers let clicks
  flow through to the buttons and the game.
- When the game aims with the mouse, draw a cursor or crosshair in the UI style.
