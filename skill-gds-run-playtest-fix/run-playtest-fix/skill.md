# Skill: Run, playtest and fix

Scope: every game needs this, whatever its genre, engine or art style, so always use it and never skip it;
the design never has to name it. Read it before the first build. It covers running the game, playing it with
scripted real input through the GDD's core loop, win, loss and restart, capturing frames, state and logs as
evidence, and fixing until every check passes, at any point from the first runnable version to the finished game.

## Read first

For a Godot project, read `./skill/run-playtest-fix/adapters/godot.md` before running anything. This file
holds what to check and when to stop; the adapter holds how to run, observe and drive that engine.

## Must-follow rules

1. **Real input only.** Drive the game through the same input actions a player uses. Never teleport the
   player or set score, health, lives, stage or state directly to reach a check.
2. **No test-only gameplay.** Read-only observation hooks are fine, but the game must behave the same with
   or without them. Never add a shortcut, auto-play route or test-only branch that changes play.
3. **No evidence, no pass.** Every passed check points to a frame, clip, log line or state reading you
   actually opened. A clean run, a compiled script or a tool's success flag is not evidence by itself.
4. **Rerun everything.** After any fix, rerun the whole checklist, not just the failed line. A fix that
   passes its own check and breaks an earlier one is still a failure.
5. **Report honestly.** List failures you could not fix and never claim a check you did not run. Mark how
   each line was verified; a line checked only by reading code is not a played line.

## Workflow

Enter at any step that matches the current state of the game project; do not assume gameplay exists yet.

0. **Orient.** Find the game project, the spec (GDD, request, reference images) and which play tools this
   session has (see the adapter's ladder). If `PLAYTEST.md` already exists, continue from it.
1. **Define working: write `PLAYTEST.md`** (under 40 lines). One line per check, in the form "player action
   → observable result → evidence". Every check must be falsifiable and observable. Use two groups:
   - **Core loop:** the GDD's core loop played as a player, step by step (for example "move to a coin →
     coin count rises by 1 → frame plus state reading"; "clear wave 1 → wave 2 starts").
   - **Always-on checks:** boots with zero errors; the idle opening (start the game, press nothing for
     about 5 s, the player is still alive and the game still running); the main verb responds; win
     reachable by playing; loss reachable by playing; restart from win and from loss fully resets state;
     pause, if the game has it.
2. **Make it observable.** Every check needs a readable signal: named state on one node (state, score,
   lives, wave and similar) and input through named actions. Add read-only hooks only.
3. **Run.** Launch cleanly on a copy (see the adapter). The error log is the compiler: fix every error
   before playing. Do not play a build whose log you have not read.
4. **Play.** Execute the checklist with real input. For each step, capture a frame and read the state.
   Prefer short focused runs per check group over one giant run.
5. **Judge.** Open every frame and result yourself. Classify each failure: crash or error; wrong behavior
   (the result does not match the GDD); not visible or readable on screen; stuck or soft-lock. A blank or
   black frame is a failed capture, not a pass.
6. **Fix and replay.** Fix the root cause in game code, never in the check or the plan. Go back to step 3
   and rerun the full checklist.
7. **Prove.** Update `PLAYTEST.md` with pass or fail and the evidence path on each line, plus the date or
   run id of the final run. You are done only when every line passes on a fresh run after the last code
   change. If time runs out, leave the failing lines marked as failing, with what you tried.

Keep test files, plans, drivers and reports outside the game project (for example in `playtest/` beside
it), so nothing test-only ships in the game. Remove scratch copies when finished.
