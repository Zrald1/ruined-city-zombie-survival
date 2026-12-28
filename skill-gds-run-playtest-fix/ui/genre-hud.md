# Genre HUD and screen conventions

Your theme sets the appearance; this file sets what appears and its position. Conventions shape the look of what the game
already contains; never bolt on systems (character select, initials entry, save slots) the game does not have.

## 1. Pick the family
Declare ONE primary family (the core verb and the loss condition settle it, not the setting). For a blend, keep its HUD and borrow
at most ONE signature element from another (platformer + Isaac room-grid minimap). Picture the exemplars'
screens and steer your layout toward theirs.

## 2. Hierarchy: as much as the genre needs, not more
- **Primary**: the value that ends the run (HP, lives, time). Biggest, anchored in one corner, readable at a glance.
- **Secondary**: score, currency, ammo, wave, lap. Reduced size, gathered into a single cluster.
- **On demand**: build, map, stats, log, inventory: tucked behind pause or a held key.
- **Only if needed**: anything absent from the Essential column; include it solely when a mechanic uses it (graze solely when it scores).
- **Never**: values the player cannot act on, raw floats, IDs, GDD phase names, debug text, plus anything the scene
  already displays (a map while the whole track or arena stays on screen; two widgets tracking one value).
- Show it in the world: HP bars above enemies, prompts above doors, edge arrows toward offscreen threats. A low-HP
  vignette backs up a number, never stands in for it.
## 3. Families
| Family | Essential | Signature (placement) | Picture |
|---|---|---|---|
| SHMUP | score, hi-score, lives, bombs | vertical: tall play column inside 16:9, framed side column holding HiScore, Score, lives/bombs as icon rows, power, graze; field and column(s) span the width jointly (field left of centre, or centred between two columns), frame art in any remainder; boss bar across the field top. Horizontal: full-width field, one strip holding a beam meter | Touhou, DoDonPachi, R-Type |
| Survivorlike | HP, XP/level, timer, weapons | XP bar across the top edge, timer centred beneath it, kills/gold top-right, weapon icons top-left, HP bar beneath the player, edge arrows toward offscreen boss/chests, level-up pause holding 3-4 cards | Vampire Survivors, Brotato |
| Platformer | health, collectibles | hearts + counter top-left; precision games display ~nothing; metroidvania map on pause | Celeste, Hollow Knight |
| Action roguelike | HP, keys/bombs/coins | counters stacked top-left, room-grid minimap top-right, room reward displayed on doors | Isaac, Hades, Gungeon |
| ARPG | HP, resource, skills, XP | HP orb bottom-left, resource orb bottom-right, cooldown hotbar centred between them | Diablo, Path of Exile |
| JRPG battle | party HP/MP, commands | party panel along the bottom, command menu, turn-order strip, weakness icons | Persona 5, Octopath |
| Tactics | unit HP pips, turn | move/attack tile highlights, enemy intent displayed before it acts, hit % forecast | Into the Breach, XCOM |
| Racing | position, lap, time (+speed in sims) | large "3rd" in a lower corner, lap 2/3, ONE of: track-progress strip, or a small track outline with rival dots (only while the camera hides the course), checkpoint +/- split | Mario Kart, Trackmania, GT |
| Ball and field games | score, clock | broadcast-style score strip across the top; golf: power meter, wind, distance to pin | FIFA, Mario Golf |
| Fighting | both HP, timer, rounds, meter | mirrored HP bars across the top, timer between them, super meters in the bottom corners | Street Fighter, Tekken |
| FPS / arena | HP, ammo | crosshair + hitmarker alone in the centre, HP bottom-left, ammo bottom-right, damage arcs | Doom, Apex |
| Souls-like | HP, stamina, items | stacked HP/mana/stamina bars top-left, item slots bottom-left, boss bar along the bottom | Dark Souls, Elden Ring |
| Survival / craft | health, needs, hotbar | hotbar bottom-centre, needs icons above it, day clock | Minecraft, Don't Starve |
| Tower defense | lives, gold, wave x/y | those top-left, next-wave button at the path entry, radial build ring | Kingdom Rush, Bloons |
| RTS | resources, selection | lower panel: minimap, unit portrait, command-card grid | StarCraft, Age of Empires |
| City / tycoon | money+trend, date | top bar holding speed buttons, bottom build toolbar; farm sims: clock dial | Cities: Skylines, Stardew Valley |
| Idle / clicker | total, per-second | one huge abbreviated number (12.4M) + rate, buy list greyed while unaffordable | Cookie Clicker |
| Puzzle | score, level; moves, goals | block: Next + Hold beside the well; match-3: large moves-left + goal icons; rules: ~no HUD, undo hint | Tetris, Candy Crush, Baba |
| Deckbuilder | HP, energy, piles | fanned hand along the bottom, energy orb, pile counts, intent icons over enemies | Slay the Spire, Balatro |
| Rhythm | judgement, combo, accuracy | judgement line, Perfect/Miss pops on it, central combo, song progress bar | osu!, Guitar Hero |
| Horror | HP, ammo (hidden) | no HUD during exploration; state on body, weapon or tracker | Dead Space, Alien: Isolation |
| Stealth | detection | suspicion meter filling above each enemy, light/visibility meter | Hitman, Thief |
| Endless runner | distance, coins | large distance top-right, coins beneath, power-up timer | Subway Surfers |
| Visual novel | speaker, text | full-width bottom textbox, namebox tab on its top edge, advance arrow, centred choices | Ace Attorney |
| Educational | prompt, progress | prompt at the top, progress x/10 + streak, large answer buttons | Duolingo |
| 4X / board | yields, turn | top yields bar, large Next Turn button bottom-right | Civilization |
| Flight / space | speed, altitude, target | speed/altitude tapes, target box + lead mark, radar in a corner | Ace Combat, Star Fox |
| Open world | health, objective | minimap with enemy dots + POI icons, or compass bar top-centre | Zelda BotW, Skyrim |

## 4. Placement
- Default zones: vitals top-left; score, currency, minimap top-right; timer, boss, objective top-centre; hotbar bottom-centre. Keep the centre and the player's path clear. These zones are defaults to pick among, not permission for 4 places: the places cap (skill.md rule 7) still applies.

## 5. Title / pause / end screens
Pause = Resume / Restart / the controls as key-cap glyph rows, plus the current build (roguelikes), party and items (RPG), move list (fighting), save slots and backlog (VN). Tetris-likes hide the board during pause.

| Family | Title | End |
|---|---|---|
| Arcade (SHMUP, runner, block) | wordmark, flashing PRESS START, hi-score table | GAME OVER, continue countdown, initials entry |
| Roguelike, survivorlike | character selection, unlocks | run summary (time, depth, kills, damage per weapon), unlocks, New Run |
| Racing | car/track selection | results grid: pos, name, time, best lap |
| Puzzle, TD | level map holding stars | score, best, stars, Retry/Next |
| Fighting | character selection, VS splash | K.O. banner, winner, Rematch |
| JRPG, tactics | New/Continue | spoils or debrief: XP, gold, level gains |
| Rhythm | song + difficulty, best grade | grade letter, accuracy, peak combo, judgement counts |
| VN | Start/Load/Gallery | closing card |

Genre-authentic, not genre-cliche: hold on to the family's information and layout, yet draw every panel, icon and word
in your game's own theme (a pirate SHMUP's side column becomes a ship's ledger).
