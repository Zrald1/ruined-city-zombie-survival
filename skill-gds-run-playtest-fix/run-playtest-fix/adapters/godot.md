# Playtest adapter: Godot 4.7

## Run on a copy

- **Never run Godot on the game project itself:** it creates `.godot/` there. Copy the game project to `/tmp`, import and run there, and grep the log. Wrap every engine
  call in `timeout`.
- **The grep is the compiler.** Godot exits 0 on script errors, so grep the log for `SCRIPT ERROR`,
  `Parse Error`, `ERROR:` and `Cannot infer`, ignoring `xkbcommon`. Treat any match as a build failure;
  fix it before playing.

## Headless renders nothing

- `godot --headless` uses a dummy renderer, so screenshots taken in headless mode are blank. Use headless only
  for import, compile and logic checks. Get frames from the capture or playtest tooling below.

## Expose state

- **Keep game state in one autoload** (for example `/root/Game`) with typed properties: `state` as a string
  or enum (title, playing, paused, won, lost), `score`, `lives`, the current stage or wave, and the player
  position if useful. Restart must reset every property.
- **Read input only through InputMap actions** (`Input.is_action_just_pressed`, `Input.get_vector`), so
  injected events behave exactly like a player's. Never read raw keys for gameplay.

## Play tools

Write a JSON plan with timed key, action or mouse events, property checks (`node`, `property`, `equals` or `changed_since`, `tolerance`) and frame windows. Write one plan per check group; use `changed_since` for "it went up" checks. A playtest passes only if every check passed and the log is clean.
   Reference only — one short example plan:
   ```json
   {"seconds":4,"events":[{"at":1,"key":"Space","pressed":true},{"at":1.1,"key":"Space","pressed":false}],
    "checks":[{"at":2,"name":"score","node":"/root/Game","property":"score","equals":1}],"windows":[1]}
   ```
Then run it from the shell: write a small driver autoload in a copy of the project (outside the shipped game)
   that, when given a user arg such as `--playtest=plan.json`, injects `InputEventAction` or `InputEventKey`
   with `Input.parse_input_event`, logs the state properties as one JSON line at set times, and saves
   viewport images (`get_viewport().get_texture().get_image().save_png`) at set times. Run it non-headless
   (under a virtual display if there is no screen; `xvfb-run` if available). Read the JSON lines, and
   then open the saved PNGs. Never commit this driver into the game.

## Godot traps that fake a pass

- Enemies or timers running on the title screen; the idle-opening check catches this.
- `process_mode` making pause or restart dead while the tree is paused.
- Restart that reloads the scene but leaves autoload state from the previous run.
- Input read with `Input.is_key_pressed` directly, so injected actions miss it.
- A Win or Game Over label that exists but is hidden or off-screen.

## Finish

- `rm -rf` the `.godot/` folder in the game project if one appeared, remove scratch copies, and make sure
  nothing from `playtest/` is referenced by the game.
