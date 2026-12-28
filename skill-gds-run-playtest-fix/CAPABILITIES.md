# Composed capabilities

Each capability below is a subskill composed into this pack, in its own folder
with its own adapter; its helpers are in `tools/<name>/`. A capability that
replaces a topic module takes over that module's job everywhere the master
`skill.md` names it, and the pack leaves that module out.

Use the capabilities this game needs and skip the rest. Before you write
anything, compare each Scope line below with the original seed prompt and the
GDD, and open the `skill.md` of each capability this game needs. A capability
marked "(replaces ...)", or listed by a Skill router section, is always needed.
Then record the choice under `## Capabilities` at the top of `NOTES.md`, one
line per capability: `- <name>: use; "<the words that call for it>"`,
`- <name>: use; default: <reason>`, or `- <name>: skip; "<the words that rule
it out>"`. Follow each capability you use; read the other files it lists when
you start that part. With a team, also put its `skill.md` in the brief of the
role its scope covers, after that role's module. A capability that replaces a
module goes in the brief of the role that read that module, first and instead
of it.

- `run-playtest-fix/skill.md`: Scope: every game needs this, whatever its genre, engine or art style, so always use it and never skip it; the design never has to name it. Read it before the first build. It covers running the game, playing it with scripted real input through the GDD's core loop, win, loss and restart, capturing frames, state and logs as evidence, and fixing until every check passes, at any point from the first runnable version to the finished game.
- `ui/skill.md` (replaces `type-ui.md`): Scope: the player-facing layer of a game: a HUD linked to live state, title, pause and game-over screens, an arrangement inside the game's 16:9 frame where nothing crosses, clear fonts and button states, keyboard and mouse through one input layer, and a control hint on the opening screen. Other skills own game-state flow and UI motion/juice. When the project already contains a working game, your task covers its UI, HUD and input alone: retain its gameplay, world art and functionality.
