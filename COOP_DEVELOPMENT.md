# Coop Campaign Development

How the coop campaign feature works in the code, and the rules for changing it. It is for programmers, and for AI
assistants that work on this code.

To make maps, read [COOP_MAPMAKERS.md](COOP_MAPMAKERS.md) instead.

## Rules

1. **Keep the diff to the original code small.** New code goes into `Coop*` files. The original code only gets short
   hooks that call them, so that upstream changes still merge.
2. **Wrap every hook** in `#if ENABLE_COOP_CAMPAIGN` (`GameDefines.h`). If a line is replaced, keep the original in
   `#else`. With the define set to 0, the game must behave like retail.
3. **Tag every hook** with `// TheSuperHackers @feature AdrianeYves dd/mm/yyyy Description`.
4. **Do not change AI behavior or balance** of the original game. Single player, skirmish and normal multiplayer must
   stay the same.
5. **Never commit EA files**, maps or assets. Code only.
6. **Say which files and functions will change, and why,** before editing.
7. **Small commits** with clear messages, only after the changes were reviewed.
8. **Push only when asked,** to the `adriane-fork` remote. Never push to `origin`, which is upstream.

Additional rules for AI assistants:

- Build, but do not run the game or WorldBuilder. The maintainer tests. Say plainly what was not tested.
- Do not commit before the maintainer has checked the change and said to commit. Approval for one commit does not count
  for the next.
- Do not create extra worktrees or folders. Switch branches in the main folder.
- Only stop processes that you started. The game or WorldBuilder may be in use.

[CONTRIBUTING.md](CONTRIBUTING.md) and [AI_POLICY.md](AI_POLICY.md) also apply.

## How a coop game works

1. **Map cache.** `CoopMapInfo` reads the sides and waypoints of each map while it is cached. A map with at least
   `CoopPlayer1` and `CoopPlayer2` is flagged as a multiplayer map with one slot per coop side.
2. **Lobby.** The host's `CoopLobby::enforceSlots()` closes slots without a side, removes computer players that are not
   allowed, and sets faction and color. It also reads the settings with `CoopCampaignFile::loadOptions()`.
3. **Options to all players.** The settings are in `CoopOptions`, which is a part of `GameInfo`. `toString()` adds them to
   the options string of the LAN game, and `fromString()` reads them on the other computers.
4. **Game start** (`GameLogic::startNewGame`), in this order:
   - `CoopIntro::play()` before the load screen
   - `CoopCampaign::assignSlotToSide()` for each slot, instead of making a `player<N>` side
   - `CoopCampaign::markEmptySides()` gives unused sides start position 0 for scripts
   - `CoopCampaign::applyOptions()` prepares the skirmish AI, difficulty, cash and enemy scaling
   - The players are created, then `shareMoney()` and `shareTechBonuses()`
   - Map objects are created, unless `shouldCreateMapObjects()` says no
   - Players with the waypoint `Coop_Player_N` get their starting base
5. **During the game.** Victory and defeat only come from the scripts of the map. `onPlayerLeft()` handles players who
   leave.
6. **After the game.** `CoopNextMission` offers the next map on the score screen.

### Keeping all computers in sync

Every computer runs the same simulation, so game logic must only depend on data that is the same everywhere:

- Use `CoopOptions` from `GameInfo`. Do not read ini files in game logic, because players can have different ones.
- Do not use the local player in logic code.
- Everything a player does must travel as a network message. See `MSG_COOP_VOTE` and how `CoopVote`, `CoopDebug` and
  `CoopAllyOrders` send and receive theirs.
- Drawing and input code must not change the game state directly.

## Files

Headers are in the matching `Include` folder.

### Core/GameEngine

| File | Purpose |
| --- | --- |
| `GameClient/CoopMapInfo` | Finds coop maps, their sides and start waypoints |
| `GameNetwork/CoopOptions` | The settings that the host sends to everybody |
| `GameNetwork/CoopLobby` | Slot rules, lobby display, check for missing maps |
| `GameNetwork/CoopDifficultySelector` | Difficulty control in the lobby |

### GeneralsMD/Code/GameEngine, GameClient

| File | Purpose |
| --- | --- |
| `CoopCampaignFile` | Reads `campaigncoop.ini` and `coopmap.ini` |
| `CoopMapCategory` | "Unofficial: Coop" in the map selection |
| `CoopIntro` | Mission intro before the load screen |
| `CoopNextMission` | Next mission from the score screen |
| `CoopPopup` | Large text for important events |
| `CoopVoteDialog` | Yes/No dialog of votes |
| `CoopDebugPanel` | Panel of the debug mode |
| `CoopAllyOrderBar` | Order buttons above the radar |

### GeneralsMD/Code/GameEngine, GameLogic

| File | Purpose |
| --- | --- |
| `CoopCampaign` | Gives slots to sides, empty slots, shared money and tech, players who leave |
| `CoopEnemyScaling` | Stronger enemies with more players |
| `CoopVote` | Votes that scripts start |
| `CoopDebug` | Cheats and team reports |
| `CoopAllyAI` | Gives a coop side the skirmish AI |
| `CoopBattlefield` | Areas and paths that the skirmish AI needs |
| `CoopAllyBuild` | Finds room for the buildings of the skirmish AI |
| `CoopAllyOrders` | Orders of human players to the skirmish AI |

The header of each file explains its details. To list all hooks in the original code:

```
git grep -n "ENABLE_COOP_CAMPAIGN" -- Core GeneralsMD
```

## Computer players

A computer player plays the side `CoopPlayerN` itself. It has no side of its own, because big missions are already close
to the limit of 16 players.

`AllowCoopPlayerNAI` is stored in two masks of `CoopOptions`, where bit N-1 is `CoopPlayerN`:

| Value | `allowAIMask` | `mapAIMask` | Result |
| --- | --- | --- | --- |
| `No` | 0 | 0 | `CoopLobby` offers no computer player |
| `Skirmish` | 1 | 0 | `CoopAllyAI` adds the skirmish AI |
| `Map` | 1 | 1 | `CoopAllyAI` skips the side, so only the map's scripts play it |

`Yes` means the same as `Skirmish`.

The skirmish AI is the original one. `CoopAllyAI` reads `Data\Scripts\SkirmishScripts.scb` of the installed game and makes
a copy in memory for the player. Coop changes only go into that copy, so normal skirmish games are not affected. The
scripts of the map for this side also keep running.

`CoopBattlefield` makes the attack paths of the skirmish AI. A map can replace each of them with a waypoint path that has
the label `Coop_Player_N_Center`, `Coop_Player_N_Flank` or `Coop_Player_N_Backdoor`. `findMapRoute()` reads it, and its
points are copied to the waypoints that the AI scripts use.

These no longer exist, so do not bring them back:

- `UseNewAI`: replaced by `AllowCoopPlayerNAI`
- `Coop_Player_AI_N`: computer players use `Coop_Player_N`, like human players
- `AllowCoopPlayerNFactionChoice`: the waypoint `Coop_Player_N` decides it

## Adding a setting

1. `CampaignManager.h` and `.cpp`: add the member to `Campaign`, its default, and the key to the parse table.
2. `CoopCampaignFile.cpp`: add the key to the table of `coopmap.ini`, and copy the value in `loadOptions()`.
3. `CoopOptions.h` and `.cpp`: add the member, its default, `isDefault()`, `toString()` and `fromString()`, with a range
   check. This changes what is sent in the lobby, so all players need the new build.
4. Use it in the matching `Coop*` file.
5. `CoopDebugPanel.cpp`: show the value.
6. WorldBuilder branch, `CoopFiles.cpp`: add it to `s_settings`, with the same name and default.
7. Update `COOP_MAPMAKERS.md` and the comment in `CoopCampaignFile.h`.

Note how mistakes in the files behave in Release builds: unknown keys are skipped silently, but an invalid value stops
reading. The rest of a `coopmap.ini` is then ignored, and a `campaigncoop.ini` is ignored completely.

## Branches

| Branch | Content |
| --- | --- |
| `campaigncoop/NN-name` | The game. Each branch is based on the one before, so the highest number has everything |
| `adriane-branch-coop-wb` | WorldBuilder with the coop tools |
| `adriane-branch` | WorldBuilder without the coop tools |

The game and WorldBuilder are on separate branches. A setting, script action or script condition that both need must be
added to both. The coop script action and condition are also defined in `Scripts.h` and `ScriptEngine.cpp` of the
WorldBuilder branch.

Commit messages:

- **Game:** `feat(coop): Let each coop map allow or forbid computer players per slot`
- **WorldBuilder:** changelog style. Add the same text to `GeneralsMD/ChangeLog - Adriane.txt`.

  ```
  12/26/2026 -- Title
  ======================================================
  == Section ==
  - Item
      > Detail
  ```

## Building

**Game** (Visual Studio 2022, from PowerShell, because Git Bash changes `/m`):

```
cmake --build build-vs2022 --config Release --target z_generals -- /m /v:m
```

Output: `build-vs2022\GeneralsMD\Release\generalszh.exe`

**WorldBuilder** (Visual C++ 6, after calling `VCVARS32.BAT`):

```
cmake --build build\wbcoop --target z_worldbuilder
```

Output: `build\wbcoop\GeneralsMD\WorldBuilderZH.exe`

Both commands expect build folders that are already configured. `CMakePresets.json` has the general presets.

Switching between a game branch and a WorldBuilder branch changes the time of many files, so the next build compiles
nearly everything.

### Installing a test build

Copy the files to the game folder:

| Built file | Name in the game folder |
| --- | --- |
| `generalszh.exe` | `generalszh_coop_test.exe`, so that the original game stays |
| `WorldBuilderZH.exe` | `WorldBuilderZH.exe` |

If the copy fails, the program is probably still open, or the folder needs more permissions.

## What to test

- A LAN game with two computers: no mismatch, and both see the same settings in the debug panel
- `No`, `Skirmish` and `Map` in the lobby and in the game
- Empty slots, and a player who leaves
- A normal skirmish game, a single player mission and a normal LAN map: nothing changed
- A build with `ENABLE_COOP_CAMPAIGN` set to 0
