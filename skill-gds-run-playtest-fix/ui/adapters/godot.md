# UI adapter: Godot 4 (web export, Compatibility renderer)
## Project settings

- `[display]`: `window/stretch/mode="canvas_items"`, `window/stretch/aspect="keep"` (letterbox), base size is the
  game's 16:9 design size. Pixel-art games drawn at a low base resolution stay in `viewport` mode with integer
  scaling. In edit mode leave the working stretch settings untouched.
- Never set `gui/theme/custom` or `gui/theme/custom_font` in project.godot: build the theme in code and attach it to
  the UI root while running.

## 3D games keep their 3D scene

The Compatibility renderer draws 3D in the web export. A 3D game is a `Node3D` world holding a `Camera3D`, lights
(`DirectionalLight3D`, a `WorldEnvironment` with ambient light) and meshes; the UI is `Control` nodes on
`CanvasLayer`s above it, exactly as in 2D. World labels follow 3D objects through
`camera.unproject_position(world_pos)`, hidden while `camera.is_position_behind(world_pos)` holds true or the point is
off screen. `Label3D` is fine for labels that belong to the scene (signs), never for HUD values.

## The skeleton

- One `CanvasLayer` per layer (world labels, HUD, pop-ups, screens) with rising `layer`. Under each, a root
  `Control` using `set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)` and
  `mouse_filter = MOUSE_FILTER_IGNORE`.
- HUD root → `MarginContainer` (theme constants `margin_left/top/right/bottom`, one value) → `VBoxContainer` carrying
  the top row, an expanding spacer (`size_flags_vertical = SIZE_EXPAND_FILL`) and the lower row.
- An edge that holds more than one cluster: an `HBoxContainer` whose three children are the start, centre and end
  positions, each `size_flags_horizontal = SIZE_EXPAND_FILL` with the same `size_flags_stretch_ratio`, so they share
  the width equally and the centre stays centred. Each position is itself a box container with `alignment` BEGIN,
  CENTER or END. Clusters inside it use `SIZE_SHRINK_*` so they hug their content and stay against the edge
  (`size_flags_vertical = SIZE_SHRINK_BEGIN` on the top row, `SIZE_SHRINK_END` on the bottom row). A single cluster
  in a corner can simply be anchored there (`set_anchors_and_offsets_preset`, `grow_*` toward the centre of the screen).
- A side column follows the same pattern with a `VBoxContainer`.
- A bare value (no box): an icon `Control` and a `Label` with `LabelSettings` outline or shadow in an
  `HBoxContainer`, placed straight in its position. Use a `PanelContainer` only where the look demands a frame.
- Container children get position and size from the container: steer them with `size_flags_*`,
  `custom_minimum_size` and theme constants (`separation`). Never assign `position` on a container child.

## Measuring and fitting text

- Size of a string before placing it: `font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size)`, using
  the label's actual font (`label.get_theme_font("font")`, or its `label_settings.font`) and size; a built label
  yields `label.get_minimum_size()`.
- Shrink to fit: lower the font size step by step until the measured width fits its place, down to a floor; past
  the floor, trim the text.
- Wrapping: `autowrap_mode = TextServer.AUTOWRAP_WORD_SMART` only together with a real width
  (`custom_minimum_size.x`, or a parent that gives it width with `SIZE_EXPAND_FILL`). A wrapping `Label` inside a
  shrinking container gets almost no width and stacks its text a single character per line.
- Keep `clip_text = false` and `text_overrun_behavior` off for game text; ellipsis solely for player-typed names.
- Text is `Label`, `Button` or `RichTextLabel`, never `draw_string()`, so it can be measured and arranged.

## Boxes and padding

- `PanelContainer` hugs its child; its stylebox `content_margin_*` supplies the padding: one value on all sides
  (`StyleBoxFlat.set_content_margin_all()`), and the child centred with `SIZE_SHRINK_CENTER` both ways. A new
  `StyleBoxFlat` leaves its content margin unset, which pads only by the border width, so text sits nearly flush
  against the plate's edge until you set one on every stylebox you create (panels, chips, buttons in every state). Do not set
  `custom_minimum_size` on HUD panels, chips or banners, and do not let them expand unless they are built to span.
  Hide a row that has nothing to show (`visible = false`) so its panel contracts.
- An icon and its value: an `HBoxContainer` with `alignment = CENTER` and both children
  `size_flags_vertical = SIZE_SHRINK_CENTER`; the icon is a fixed-size `Control` that renders itself.
- `StyleBoxFlat` gives fill, border widths, corner radius or chamfer (low `corner_detail`), shadow and
  `anti_aliasing` (off for pixel art); `StyleBoxTexture` with `texture_margin_*` supplies 9-slice art.

## Button states

- Define every state as a pair: styleboxes `normal`, `hover`, `pressed`, `focus`, `disabled` and the matching label
  colours `font_color`, `font_hover_color`, `font_focus_color`, `font_pressed_color`, `font_hover_pressed_color`,
  `font_disabled_color` (and `icon_*_color` for icons). A state left unset keeps the engine default, which is
  how light text on a light highlight arises.
- The `focus` stylebox is drawn on top of the button: make it an outline (`draw_center = false`, a thick border in
  the accent colour), never a filled box that could wash out the label.
- `focus_mode = FOCUS_ALL` on buttons, `grab_focus()` on the main one when a screen opens. The focused button is
  what the player, and the capture, notices first.

## The default font, styled (no font files)

- The default font is `ThemeDB.fallback_font`. This route is complete in itself: build one `FontVariation` per role from it: `base_font =
  ThemeDB.fallback_font`, then `variation_embolden` (synthetic weight; negative is lighter), `spacing_glyph` and
  `spacing_space` (tracking), `variation_transform` (a `Transform2D` that slants or squeezes the outlines).
- One `LabelSettings` per role: `font`, `font_size`, `font_color`, `outline_size` + `outline_color`, `shadow_size` +
  `shadow_color` + `shadow_offset` (zero size with an offset = a hard offset shadow), `line_spacing`.
  `Label.uppercase = true` for tracked capitals.
- Put the body variation in the UI root's `Theme` (`default_font`, `default_font_size`) and the display and
  numeral styles on the labels that need them. A two-tone wordmark is two stacked labels or a shader on a single label.
- Glyph check: `font.has_char(text.unicode_at(i))` reports whether a character exists in the font that will draw it.

## Fonts from files (shell route)

`fonts.py install` writes `res://fonts/font_loader.gd`; preload it and apply the lines it prints
(`Fonts.get_font(id)`, `Fonts.label_settings(...)`, `Fonts.apply_theme(root, id, size)`). Font files live in
`res://fonts/files/` as normal imported resources. A folder holding a `.gdignore` is invisible to the export (fonts
there never reach the web build), and hidden files break exports: keep the project free of names
beginning with a dot.

## Widgets drawn for this game

Build the HUD widgets yourself, shaped by this game's world and genre; there is no stock component set, and two
games should not share one component look.

- **Bars, gauges, dials, icons, key caps:** a small `Control` that renders itself in `_draw()` (`draw_rect`,
  `draw_colored_polygon`, `draw_arc`, `draw_polyline`, `draw_circle`) and calls `queue_redraw()` when its value
  changes; or the game's own sprites (`AtlasTexture` regions). A single icon family for the whole UI. Give it a
  `custom_minimum_size` so containers can lay it out.
- **Drawn symbols (skill.md rule 6):** one `Control` per symbol, 3–7 primitives, one outline weight (the world's
  outline weight), one fill, one accent, at least 24 px tall at 960x540. Heart: two circles + triangle.
  Coin: circle + inner mark. Clock: circle + 2 hands. Pip: one small shape repeated. Key cap: drawn box + a letter.
  Arrow: drawn triangle. Outline first, then fill, then the accent mark. Never a typed character. Where a symbol cannot be drawn, show its number alone, never a word.
- **Maps:** a scaled outline of what matters with markers; only when the screen does not already display it.
- **Screens:** a `CanvasLayer` with a dim `ColorRect` (`mouse_filter = MOUSE_FILTER_IGNORE`) and a
  `CenterContainer` holding one `VBoxContainer` column: wordmark, text, buttons (a single width), hint.

## World labels

- 2D: a `Label` child of the world object is drawn in the world canvas, beneath every `CanvasLayer`, so the HUD always
  covers it; still hide it when its screen rect (`get_global_transform_with_canvas()` and its size) overlaps one HUD
  group's `get_global_rect()`.
- 3D: a `Label` on the world-label `CanvasLayer`, moved each frame to `unproject_position()`, with the same
  overlap rule.
- Screens conceal the world-label layer.

## Pause, input, clicks

- Pause: `get_tree().paused = true`; the pause screen and the node reading the pause key both use
  `process_mode = PROCESS_MODE_ALWAYS`.
- Actions live in `project.godot` `[input]` or are added at startup through `InputMap.add_action()` and
  `InputMap.action_add_event()`; read them with `Input.is_action_just_pressed()` and `Input.get_vector()`. Mouse
  buttons used in play are actions like the keys. Release held actions as a screen opens.
- Decorative full-rect controls (backgrounds, dim layers, vignettes, the HUD root and its layout containers) set
  `mouse_filter = MOUSE_FILTER_IGNORE`, or they swallow the clicks meant for the buttons and the game.
