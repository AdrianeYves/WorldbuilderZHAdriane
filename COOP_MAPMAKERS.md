# Making Coop Maps

This guide is for map makers who want 2 to 8 players to play a mission together in Zero Hour. It covers the map
itself, the two settings files, computer players, scripts and the coop tools of WorldBuilder.

You need a game build with the coop campaign feature. The coop tools described here also need the matching
WorldBuilder build.

- [Quick start](#quick-start)
- [Files and folders](#files-and-folders)
- [Players](#players)
- [Starting bases](#starting-bases)
- [Computer players](#computer-players)
- [Settings](#settings)
- [The campaign file](#the-campaign-file)
- [Scripts](#scripts)
- [WorldBuilder tools](#worldbuilder-tools)
- [Testing with the debug panel](#testing-with-the-debug-panel)
- [Hosting a game](#hosting-a-game)
- [Problems and solutions](#problems-and-solutions)
- [Before you release](#before-you-release)

## Quick start

1. Open your mission map in WorldBuilder and save it as a new map.
2. Open the Script Editor and press **Coop Scripts**.
3. Choose the number of players and press **Set Up Slots**. If the map has no `CoopPlayer1` yet, it asks which player
   of the mission becomes `CoopPlayer1`, and then adds the others.
4. Go through the list of scripts that only know `CoopPlayer1`. **Wing It** edits the ticked ones for you.
5. Give every coop player something to play with: units and buildings on the map, or a
   [starting base](#starting-bases).
6. Press **Map Settings** and choose the [settings](#settings) of the map. Turn on `DebugMode` while you test.
7. Save the map and host it in a LAN game. It is listed under **Unofficial: Coop**.

## Files and folders

A single map works in its own folder, like any other custom map:

```
Maps\
  MyCoopMap\
    MyCoopMap.map
    map.ini          optional
    map.str          optional
    coopmap.ini      optional, coop settings of this map
```

The maps of a campaign share one folder that has the campaign file:

```
Maps\
  MyCampaign\
    campaigncoop.ini
    Mission01_Coop\
      Mission01_Coop.map
      coopmap.ini
    Mission02_Coop\
      Mission02_Coop.map
```

- `Maps` is the folder in `Documents\Command and Conquer Generals Zero Hour Data`.
- The map file must have the same name as its folder.
- Do not use spaces in the names of folders and maps. They cause problems in the campaign file.
- `campaigncoop.ini` must be exactly one folder above the folder of the map.

## Players

The game recognizes a coop map by its players in the Player List:

- Name them `CoopPlayer1`, `CoopPlayer2` and so on, up to `CoopPlayer8`. Do not leave out a number.
- The map needs at least `CoopPlayer1` and `CoopPlayer2`. The lobby shows one slot for each coop player.
- The host is always `CoopPlayer1`. Slot 2 plays `CoopPlayer2`, and so on.
- Faction, color and alliances come from the map. The lobby does not let players change color, team or start position.
- Make the coop players allies of each other, and give them the same enemies.
- A map can have 16 players at most. This includes the enemies, civilians, the neutral player and an observer that the
  game adds. Big missions may not have room for 8 coop players.

You do not need the `Player_1_Start` waypoints of multiplayer maps.

Coop maps decide victory and defeat only with their own scripts. The multiplayer rule that a player without buildings
is defeated does not apply.

## Starting bases

A coop player can start in two ways:

| What the map has | What the player gets |
| --- | --- |
| No waypoint | Only the units and buildings that you placed for that player |
| Waypoint `Coop_Player_N` | The command center and starting units of the faction, like in skirmish, plus what you placed |

`N` is the number of the coop player, for example `Coop_Player_2`.

- The command center is built at `Coop_Player_N`. Leave enough flat ground around it.
- The optional waypoint `Coop_Player_N_Rally` is where the starting units go.
- Human players with this waypoint can also **choose their faction** in the lobby. Without it they play the faction of
  the map.
- Computer players use the same waypoint, but always play the faction of the map.

If your scripts expect a certain faction, do not add the waypoint for that player.

## Computer players

By default the lobby offers no computer players on a coop map. You allow them for each slot with
`AllowCoopPlayer2AI` to `AllowCoopPlayer8AI`:

| Value | What it does |
| --- | --- |
| `No` | The host can not select a computer player for the slot. This is the default. |
| `Skirmish` | The host can select one, and it plays with the skirmish AI of its faction. |
| `Map` | The host can select one, and only the scripts of your map play it. |

There is no setting for `CoopPlayer1`, because that is always the host.

### Skirmish

The computer player builds a base, trains armies and attacks on its own. The game finds paths and areas for it, so you
do not have to add any. Human players can give it orders with the buttons above the radar: **Attack**, **Guard**,
**Defend** (the base of the player who gave the order) and **Free** (back to its own plan).

- Add the waypoint `Coop_Player_N`, or place a command center and a dozer (a worker for the GLA) for the player.
  Without them it can not build a base.
- Give it room to build and supplies in reach.
- The scripts that your map has for this player **still run**. If they also build bases or move units, they get in the
  way of the skirmish AI. Remove them, or use `Map`.

#### Your own attack paths

The game makes three attack paths for each computer player. You can replace any of them with a waypoint path of your
own. Draw linked waypoints and give the path one of these labels under **Waypoint Path Labels**, not as the name of
the waypoints:

| Path label | Meant for |
| --- | --- |
| `Coop_Player_N_Center` | The direct way to the enemy |
| `Coop_Player_N_Flank` | The way around one side |
| `Coop_Player_N_Backdoor` | The way around the other side |

For example, `Coop_Player_2_Flank` is the flank path of `CoopPlayer2`.

- Paths that you leave out are still made by the game, and keep away from yours.
- Start the path just outside the base of the computer player and end it at the enemy base.
- Use one line without branches or loops, with 2 to 16 waypoints. With more, the game leaves out those that change the
  path the least.
- Your path never moves. The ones of the game move when the computer player attacks another enemy base, so your own
  paths fit best on maps with one main enemy base.
- The base defenses of the computer player also face these paths.
- The skirmish AI still decides when it attacks and which path a team takes.

### Map

The computer player does only what your scripts tell it. Use it if you made scripts, teams or a build list for the
player. If the player has none of these, its units stand around and do nothing.

## Settings

Settings can be in two places:

- `coopmap.ini`, next to the map, for one map
- `campaigncoop.ini`, one folder above the map, for all maps of the campaign

If a setting is in both, `coopmap.ini` wins. If it is in neither, the default applies. The host's settings are used
for everybody in the game.

You can edit both files in WorldBuilder with **Coop Scripts > Map Settings** and **Coop Scripts > Campaign**, or with
any text editor. A `coopmap.ini` looks like this:

```ini
CoopMap
  ShareMoney = Yes
  ScaleEnemies = Yes
  EnemyUnitsPerExtraPlayer = 75
  RemoveCoopPlayer3IfEmpty = Yes
  AllowCoopPlayer2AI = Skirmish
End
```

Write only the settings that you want to change. A `;` starts a comment.

| Setting | Values | Default | What it does |
| --- | --- | --- | --- |
| `DisableMoneySelector` | Yes, No | No | Yes hides the starting cash in the lobby. Use it if your scripts hand out the money. |
| `ShareMoney` | Yes, No | No | Yes lets all human players spend from one pool. Computer players keep their own money. |
| `ShareTechBonuses` | Yes, No | Yes | All human players get the bonuses of the tech buildings that one of them owns. |
| `OnHostLeave` | Defeat, Continue | Defeat | Whether the mission is lost or goes on if the host leaves. |
| `ScaleEnemies` | Yes, No | No | Turns on the four `Enemy...PerExtraPlayer` settings. |
| `EnemyUnitsPerExtraPlayer` | 0 to 500 | 50 | More units in enemy teams, in percent. |
| `EnemyMoneyPerExtraPlayer` | 0 to 500 | 50 | More cash for enemies, in percent. |
| `EnemyBuildSpeedPerExtraPlayer` | 0 to 500 | 25 | Faster enemy production and construction, in percent. |
| `EnemyBuildingHealthPerExtraPlayer` | 0 to 500 | 0 | More health for enemy buildings, in percent. |
| `RemoveCoopPlayer2IfEmpty` ... `8` | Yes, No | No | Yes removes what the map places for the player if nobody plays the slot. |
| `AllowCoopPlayer2AI` ... `8` | No, Skirmish, Map | No | See [Computer players](#computer-players). |
| `DebugMode` | Yes, No | No | Shows a panel with cheats. See [Testing](#testing-with-the-debug-panel). |

> **Check your spelling.** The game ignores a setting with a wrong name without telling you, for example
> `SharedTechBonuses` instead of `ShareTechBonuses`. A wrong value, such as `ShareMoney = True` instead of `Yes`, is
> worse: the game ignores the rest of `coopmap.ini`, or all of `campaigncoop.ini`. WorldBuilder lists both kinds of
> mistakes when it opens the file.

### Stronger enemies with more players

The percentages count for each player after the first. With `EnemyUnitsPerExtraPlayer = 50`, enemy teams have 50% more
units with 2 players and 100% more with 3 players.

- Only enemies of the coop players change. Civilians do not.
- Units that you placed on the map, or that scripts create one by one, keep their number.
- Teams with `cine` or `cutscene` in their name do not change, so cutscenes keep working.

### When a player leaves

The units, buildings and money of a player who leaves go to `CoopPlayer1`. If the host leaves, the mission is lost.
With `OnHostLeave = Continue`, the next human player gets everything from the host instead. Use it only if your scripts
do not depend on `CoopPlayer1`.

## The campaign file

`campaigncoop.ini` links your maps to a campaign with intros and a next mission. The easiest way to make it is **Coop
Scripts > Campaign** in WorldBuilder.

```ini
Campaign MyCampaign
  FirstMission = Mission01
  ShareMoney = Yes

  Mission Mission01
    Map = Mission01_Coop\Mission01_Coop.map
    NextMission = Mission02
    IntroMovie = MyIntroMovie
    ObjectiveLine0 = MAP:Objective1
    LocationNameLabel = MAP:Location
  End

  Mission Mission02
    Map = Mission02_Coop\Mission02_Coop.map
  End
End
```

All settings from the table above can also be used here, directly in the `Campaign` block.

| Mission field | What it is |
| --- | --- |
| `Map` | The map, relative to the folder of the campaign file |
| `NextMission` | The mission that follows. Leave it out for the last one |
| `IntroMovie` | The movie before the mission |
| `ObjectiveLine0` to `ObjectiveLine4` | Text labels of the objectives, shown over the movie |
| `UnitNames0` to `UnitNames2` | Text labels of the units, shown over the movie |
| `LocationNameLabel` | Text label of the location, shown over the movie |
| `BriefingVoice` | The voice that plays with the movie |
| `VoiceLength` | The length of the voice in seconds |

- The intro only plays if the mission has an `IntroMovie`. Every player can skip it with Esc.
- The labels can be in the `map.str` of the map.
- After a victory, the score screen has a button for the next mission. The host opens the lobby for it and the others
  join.

## Scripts

### Do not use the local player

`<Local Player>` is a different player on each computer. A script that uses it can cause a mismatch, which ends the
game for everybody. Use `CoopPlayer1`, `CoopPlayer2` and so on. **Coop Scripts** lists these scripts at the top.

### Conditions and actions for all players

A mission script only knows its one original player. For a coop map you usually want:

- **Conditions:** any coop player, not only `CoopPlayer1`. For example: "`CoopPlayer1` has units in the area OR
  `CoopPlayer2` has units in the area".
- **Actions:** the same for every coop player, such as giving money or science.
- **Reinforcements:** choose who gets them, or give each player a copy of the team.

### Empty slots

If nobody plays a slot, you have two choices:

- **Remove everything:** set `RemoveCoopPlayerNIfEmpty = Yes`. What you placed for the player is not created.
- **Give it to somebody:** let a script transfer it. **Set Up Slots** adds these scripts for you. They give everything
  to `CoopPlayer1`.

Your own scripts can check for an empty slot with the condition that the player's starting position is `0`.

### Difficulty

The host chooses Easy, Normal or Hard in the lobby. Scripts are active on the difficulties that you ticked for them,
like in single player.

To place enemies that are only there on some difficulties, press **Difficulty Teams** in **Coop Scripts** and choose
the enemy player:

| Team | Easy | Normal | Hard |
| --- | --- | --- | --- |
| Default team of the player | yes | yes | yes |
| `team<Player>_Normal` | - | yes | yes |
| `team<Player>_Hard` | - | - | yes |

Keep these buildings out of the build list of the enemy, or the computer may build them again.

### Votes

Scripts can ask all human players a Yes/No question, for example whether to start the final attack.

The action **Coop_ > Call a vote to set a flag** has these parameters:

| Parameter | Meaning |
| --- | --- |
| Flag and value | What is set if everybody votes yes |
| Question | The text, or a label from `map.str` |
| Seconds | The time limit. 0 means no limit |
| Pause the game | Units and scripts wait until the vote ends |
| Block other input | Players can only use the dialog |
| Hide the background | The screen behind the dialog is black. This also blocks other input |

- The flag is only set if **everybody** votes yes. One no ends the vote.
- If the vote fails or the time runs out, the flag keeps its old value.
- Computer players do not vote.
- The condition **Coop_ > Vote on a flag is finished** is true after the vote ended, whatever the result.

A typical set of scripts:

1. Set the flag `StartAttack` to false, then call a vote to set `StartAttack` to true.
2. If the vote on `StartAttack` is finished and `StartAttack` is true, start the attack.
3. If the vote on `StartAttack` is finished and `StartAttack` is false, do something else.

Maps with these two only work in game builds that have the coop feature.

## WorldBuilder tools

All of them are in **Script Editor > Coop Scripts**:

| Button | What it does |
| --- | --- |
| Set Up Slots | Adds the missing coop players, their alliances, and the scripts for empty slots |
| Wing It | Edits all ticked scripts so that they work for every coop player. Can be undone |
| Edit Script | Opens the selected script |
| Mark as Checked | Marks a script that you checked or fixed by hand. It is saved with the map |
| Difficulty Teams | Adds the difficulty teams of an enemy |
| Map Settings | Edits `coopmap.ini` |
| Campaign | Edits `campaigncoop.ini` |

- Changes to scripts and players are only kept if you also close the Script Editor with OK and save the map.
- `coopmap.ini` and `campaigncoop.ini` are saved right away with the OK button of their dialog.
- **View > Show Difficulty Teams** puts a colored ring around objects of the difficulty teams: amber for Normal and
  Hard, red for Hard only. **View > Preview Difficulty** hides what is not there on a difficulty.

## Testing with the debug panel

Set `DebugMode = Yes`. The game then shows a small bar that opens a panel. Ctrl+D hides and shows it. It has:

- Cheats: reveal the map, instant build, invincible, money, rank, generals points, kill, win and lose
- A list of the enemy teams and what they do, for example if they are being built, waiting or destroyed
- The coop settings of the running game, so you can see if your files were read

Every player in the game can use the cheats.

## Hosting a game

- Coop maps only work in LAN games. They are not in the skirmish menu.
- Every player must have the same map files before the game. Coop maps are **not** sent to other players.
- Every player must use the same game build.
- Send the whole folder of the campaign, not only the `.map` files.

## Problems and solutions

| Problem | Check |
| --- | --- |
| The map is not under **Unofficial: Coop** | Are there at least `CoopPlayer1` and `CoopPlayer2`? Does the map have the name of its folder? |
| The lobby offers no computer players | Is `AllowCoopPlayerNAI` set to `Skirmish` or `Map` for this slot? |
| The computer player does nothing | With `Skirmish`: does it have `Coop_Player_N`, or a command center and a dozer? With `Map`: do your scripts control it? |
| The computer player ignores your attack path | Is it set to `Skirmish`? Is the label a path label, spelled exactly like above? Is the path one line without branches or loops? |
| The computer player behaves strangely | With `Skirmish`: do scripts of the map also control this player? |
| A player has no command center | Is the waypoint named exactly `Coop_Player_N`? |
| A player can not choose a faction | Only possible with the waypoint `Coop_Player_N`. |
| A setting has no effect | Is the name right? Are the values `Yes` and `No`? For the enemy percentages: is `ScaleEnemies = Yes`? |
| No intro or next mission | Is `campaigncoop.ini` one folder above the map? Does `Map` match the folder and file name? |
| "needs the same map files as the host" | That player has no copy of the map, or a different one. |
| Mismatch | Do scripts use `<Local Player>`? Does everybody have the same files and game build? |

## Before you release

- [ ] `DebugMode` is `No` or not set, in both files
- [ ] **Coop Scripts** has no open items
- [ ] Played with all slots filled, and with empty slots
- [ ] Played with a computer player in every slot that allows one
- [ ] Played on Easy, Normal and Hard
- [ ] A player left during the game, and the mission could still be won
- [ ] The next mission opens after a victory
- [ ] The download has the whole folder, with all `.ini` and `.str` files
- [ ] The download says which game build is needed
