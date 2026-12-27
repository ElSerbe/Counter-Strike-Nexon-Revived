# Making maps for Counter-Strike Nexon: Revived

How to make your own maps with J.A.C.K. or Hammer and play them in the game, in any mode. It starts from zero, and ends with what isn't written anywhere else: how Human Scenario and Zombie Scenario maps work.

The game runs on GoldSrc, the engine of Half-Life 1 and Counter-Strike 1.6. Anything you know about mapping for Counter-Strike 1.6 works here, and so do its tutorials. This guide is about what's different.

**What's been tried.** The tables and entities below were read from the game's own code and its 214 maps. Where something is a guess, or hasn't been tried with a map of our own yet, it says so. If you find out more, tell us and it goes in here.

## 1. What you need

1. **A map editor for GoldSrc**: J.A.C.K. (the one we recommend), Valve Hammer Editor 3.5 or TrenchBroom. The Hammer of Source games (Garry's Mod, Counter-Strike: Source) makes another kind of map, which this game can't open.
2. **Compile tools for GoldSrc**: VHLT or SDHLT. They are four programs: `hlcsg`, `hlbsp`, `hlvis` and `hlrad`.
3. **The launcher's Map Editor window**: the button next to Mods.

In the Map Editor window:

1. Press **Get the game's files...** and choose what you want.
2. Copy the compile tools into `MapEditor\tools`.

The first button takes copies out of your own game and puts them in the folder `MapEditor`, inside the game's folder:

| Where | What it is |
| --- | --- |
| `csnz.fgd` | The game's own entities |
| `wads` | All the textures of the game's maps: 182 `.wad` files |
| `game\models` | Models: zombies, soldiers, bosses, players, furniture, cars, plants... |
| `game\sprites`, `game\gfx\env` | Sprites, and the skies |
| `game\sound` | The sounds the game's maps play |
| `game\maps` | The game's maps (`.bsp`), to see how they're made. Off at first |

## 2. Setting the editor up

**J.A.C.K.**: make a new game profile for Half-Life / GoldSrc (Counter-Strike). **Hammer 3.5**: Tools > Options.

- **Game data files (.fgd)**: add the editor's Counter-Strike 1.6 `.fgd` first, then `csnz.fgd`. Ours only has what Counter-Strike Nexon adds.
- **Textures (.wad)**: add the ones you want from `MapEditor\wads`. Start with `halflife.wad` and `cs_dust.wad`, which the launcher's new maps use. All of them at once make the editor slow.
- **The game's folder**: `MapEditor\game`. In J.A.C.K. it's the profile's Directories tab: **Base Game Directory**; leave Mod Directory empty. In Hammer 3.5, the game directory and the mod directory. That's where the editor looks for models and sprites: without it, the entities that have one are only boxes.
- You don't need to set the compile tools up in the editor: the launcher runs them.

## 3. Your first map

1. Map Editor > **New map...**: a name, and what it's for. You get a small arena that already has everything a map of that kind needs: walls, sky, light, spawns and buy zones.
2. Open the `.map` in your editor (File > Open, `.map` files). Change it as you like.
3. Save it as `.map`. J.A.C.K. and Hammer save in their own format (`.jmf`, `.rmf`) unless you choose `.map`, or export it.
4. Map Editor > **Compile a map...**. It goes into the mod you chose, and the launcher tells you what it still lacks.
5. Make its **navigation mesh** (next section).
6. Press Play. The map is in the room window, under the modes it's made for.

**Fast compile** is for trying things. Untick it for the version you share: better light and a smoother game, but it takes longer.

### Rules every map follows

- **Closed.** No holes to the outside, or you get the error `LEAK`. Check every wall, and that no entity is outside.
- **Size.** Stay between -4096 and 4096 on each axis. A player is 32 units wide and 72 tall (54 crouched). They jump 45 units, 63 crouching, and walk up steps of 18.
- **Detail.** Turn decoration into `func_wall` or `func_illusionary` (Tie to entity), so it doesn't cut the rest of the map into pieces.
- **Light.** Outside: a `light_environment` and the texture `sky` on the ceiling. Inside: `light` entities, or textures that give light.
- **Names.** Small letters, digits and `_`, up to 40. Not the name of one of the game's maps.

### The navigation mesh

Bots, and the enemies of the scenario modes, walk on a mesh. **Without one they stand still.**

1. Map Editor > **Navigation mesh editor**, choose your map, **Generate**, look it over, **Save**.
2. To share the map, copy `Bin\botassist_nav\<map>.nav` into the mod, next to the `.bsp`.

Make it again when you change the map's shape.

### Models: furniture, zombies, people

`cycler_mdl` puts any of the game's models in the map: a car, a tree, a zombie, a soldier. Press the `...` button of its `model` key and choose one in `game\models`. It only stands there.

- `monster_generic` and the other monsters of Half-Life don't exist in this game. `cycler_mdl` does that job.
- Zombies and soldiers that fight aren't placed one by one. They come out of `zombiespawn`, and the tables of section 6 say which.
- Zombies and players are in `models\player\<name>\<name>.mdl`. Scenario soldiers and bosses are in `models\monster` and `models\boss`.
- Some of the game's models are ciphered, the zombies among them, and no editor opens those as they are. The ones the launcher takes out are already plain.
- The editor shows a zombie on `zombiespawn`, a soldier on `csnz_attackpoint` and a player on `playerspawn`. It's only so you can see them: what comes out in the game may look different.
- The models are already in everyone's game. Don't copy them into your mod.

## 4. Your map inside a mod

```
Mods\
  My mod\
    mod.json
    textures.wad            textures of your own, if you use any
    maps\
      hs_mymap.bsp          the map
      hs_mymap.nav          its navigation mesh
      hs_mymap.png          its picture in the room window (optional)
      hs_mymap.txt          the text shown on joining (optional)
      zbs_hs_mymap.csv      the waves, only for scenario maps (optional)
    models\  sound\  sprites\  gfx\env\
```

In `mod.json` you can give it a title, a text, its players and its modes:

```
"maps": {
  "hs_mymap": { "name": "My Map", "description": "Take the bridge.", "players": 10, "modes": [17] }
}
```

Everybody in a room needs the same mod. Only share textures, models and sounds you may share. The game's own don't have to be in the mod, everyone has them.

## 5. What each mode needs

The launcher works out the modes from what's in the map. `"modes"` in `mod.json` overrides it.

| Mode (number) | What the map needs |
| --- | --- |
| Deathmatch (1, with bots 4) | `info_player_start` or `info_player_deathmatch` |
| Original, Team Deathmatch (0, 2, with bots 3, 5) | `info_player_start` (Counter-Terrorists) and `info_player_deathmatch` (Terrorists), as many as players; `func_buyzone` |
| ...to plant the bomb | `func_bomb_target` (a brush) or `info_bomb_target` |
| ...to rescue hostages | `hostage_entity` and `func_hostage_rescue` |
| Zombie modes (8, 9, 14, 45, 54, 58) | The spawns of both teams. Places to hold out, with more than one way in |
| Gun Deathmatch (22), Super Soldier (57) | The spawns of both teams |
| Fight Yard (31) | The above and guns on the floor: `armoury_entity` |
| **Human Scenario (17)** | A name that starts with `hs_`. Section 6 |
| **Zombie Scenario (15)** | A name that starts with `zs_`. Section 7 |
| Zombie Escape (20) | Section 8 |
| Challenge (12) | Section 8 |
| Soccer (16) | Section 8 |
| Hide and Seek (37) | Section 8 |

Maps for the last four haven't been tried yet with a map of our own: the entities are the ones the game's maps have.

## 6. Human Scenario

The players against soldiers the computer controls. **You can have one running without writing a single table**: place the entities, compile, make the mesh and play. The launcher writes the rounds for you. Then you change what you want.

### 6.1 The short way

1. Map Editor > New map... > **Human Scenario**. It's called `hs_` something: that's how the launcher knows.
2. Place these:

| Entity | What it is |
| --- | --- |
| `playerspawn` | Where a player starts: put 10. `id`: a number for the whole group, 1 |
| `info_player_start` | One, next to them. The game's maps all have it |
| `zombiespawn` | Where soldiers come from (the name is from Zombie Scenario, it's the same entity). `id`: a different number for each place |
| `csnz_attackpoint` | Where soldiers go to and shoot from. `id`: the route. Put three to five with the same id along each route. `stand`: 1 standing, 0 crouched |
| `func_buyzone` | A brush with the texture `AAATRIGGER`. Nobody can buy without it |

3. On each `zombiespawn`, `path` is the route its soldiers take. 0: the nearest.
4. Compile, make the navigation mesh, play.

`csnz_attackpoint` and `path` are ours: the launcher turns them into the table the game reads. Without any, the soldiers go to where the players start.

You get 5 rounds of elimination: riflemen, then snipers, rockets, heavies, and a boss in the last one.

### 6.2 Your own waves: the tables

The game doesn't keep the waves in the map, but in tables with the map's name. Map Editor > **Write the wave tables** puts the ones the launcher was using in your mod, next to the map, as `.csv` files. Change them with a spreadsheet or Notepad, save as CSV, press Play. A table that's there is used, one that isn't is made by the launcher.

| File | What it has |
| --- | --- |
| `zbs_<map>.csv` | The rounds |
| `zbs_wave_<map>.csv` | The waves: who comes out, where and when |
| `zbs_zt_<map>.csv` | The enemies: health, damage, speed... |
| `zbs_ap_<map>.csv` | The attack points |
| `zbs_move_<map>.csv` | The routes: lists of attack points |
| `zbs_trg_<map>.csv` | What happens when someone touches a `zbstrigger` (optional) |
| `zbs_evt_<map>.csv` | Things of the map that fire at a given second (optional) |

Things to know:

- The order of the columns counts, not their names. Don't move them, and leave the first line.
- Several numbers in one cell go with a space between them: `1 2 3`.
- Empty lines, and lines that start with `//`, are left out. A CSV with `;` instead of `,` is fine.
- The rounds and the waves go together: write both, or neither.
- **Check the maps** tells you about numbers that don't match between tables.

### 6.3 The rounds: zbs_&lt;map&gt;.csv

```
gametype,2
roundTime,180
wall,0
wall,0
RewardRound,0
round,waveTypes,limit time,damageAdd,attackRangeAdd,healthAdd,armorAdd,speedAdd,IntervalAdd,moneyAdd,BGM,PlayerSpawn
1,1,300,0,0,0,0,0,0,0,5,1
2,2 3,300,3,0,8,5,4,0,10,5,1
```

The first six lines have to be there, in that order. Each line after them is a round, and the match is won with the last one. **Zombie Scenario has seven**: a `wallexp` line before `RewardRound`. With six, the game takes the first round for the names of the columns and skips it.

**`gametype` is how a round is won:**

| gametype | A round is won by | Map of the game that does it |
| --- | --- | --- |
| 5 | Holding out `roundTime` seconds | hs_mosque |
| 2 | Killing until the bar reaches 100%, before `limit time` seconds. Each enemy is worth its `clearpoint`. Out of time: lost | hs_desertstorm, hs_sidewinder |
| 1 | Moving forward: no clock. The round ends when the bar reaches 100% (a boss with `clearpoint` 100), or when players reach a trigger of type `g` | hs_hellfire, hs_blaze |

In all of them the round is lost when every player is dead.

| Column | What it is |
| --- | --- |
| round | 1, 2, 3... |
| waveTypes | The waves that start with the round (waveID) |
| limit time | Seconds, for gametype 2 |
| damageAdd, attackRangeAdd, healthAdd, armorAdd, speedAdd | Added to every enemy of that round |
| IntervalAdd | Added to the seconds between attacks: negative, they attack faster |
| moneyAdd | Added to the money for each kill |
| BGM | Music. The game's maps use 5 in Human Scenario and 6 when there's a boss; 2 and 3 in Zombie Scenario. 0: none |
| PlayerSpawn | `id` of the `playerspawn` the players start from: another number each round moves them along the map |

### 6.4 The waves: zbs_wave_&lt;map&gt;.csv

```
waveID,spawnPoint,startTime,endTime,intervalTime,zombi,zombiRatio,eventmessage,MovePath
1,1,5,290,6,1 2,5 1,,1
1,2,5,290,6,1,1,,2
1,2,30,30,0,5,1,,2
```

A wave is all the lines with its number: usually one for each place enemies come from.

| Column | What it is |
| --- | --- |
| waveID | The wave |
| spawnPoint | `id` of the `zombiespawn` |
| startTime, endTime | From which second to which second. End 0: until the round is over |
| intervalTime | Seconds between one enemy and the next. Start and end the same and 0 here: only one comes out, such as a boss |
| zombi | The enemies (id in `zbs_zt`), picked at random |
| zombiRatio | How often each: `1 2` with `5 1` is five riflemen for each sniper |
| eventmessage | A message of the game, by number. Leave it empty |
| MovePath | The route (id in `zbs_move`). Aircraft don't need one |

The game has a limit of enemies at once: more lines don't always mean more enemies.

### 6.5 The enemies: zbs_zt_&lt;map&gt;.csv

| Column | What it is |
| --- | --- |
| id | The number the waves use |
| appearance | What it is, see below |
| attackDamage, attackRange, attackInterval | Damage, how far it attacks from, seconds between attacks |
| health, armor, speed | A player with a knife runs at 250 |
| bonusMoney | Money for the kill |
| priority | 1 for heavies and bosses |
| color | `255 255 255`: its own colours |
| EventClass | 1 rifleman, 2 heavy, 3 sniper, 4 rocket |
| clearpoint | How much of the 100% it's worth, in gametypes 1 and 2. 2.5 means 40 kills |
| dropItem | What it drops: 10 soldiers, 11 heavies. 0: nothing |
| specialty | `L`, `H`, `S` or `R`: rifle, heavy, sniper, rocket |
| searchInterval, attackSpread | How often it looks for someone, and how badly it aims |
| bombDamage, bombCoolTime | Grenades: damage (0: none) and seconds between them |
| flinchAvoidRatio | What the game's maps use: 25 riflemen, 10 snipers and rockets, 5 heavies |

`skill` and `Killtype` are 0 for soldiers. `propensity` is 0 in the game's maps; with 1, a soldier whose route is over goes after a player.

**appearance** can also be an enemy of your own, by its id: write it under `enemies` in the mod's `mod.json`, with its model, what it fires and how it ends ([how](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/blob/main/mod/tools/botassist/mods/README.md#enemies)). The numbers of this table are the ones it has. A name that's neither the game's nor yours would close the game while the map loads, so the launcher warns about it.

**appearance** for soldiers: `bot_light`, `bot_sniper`, `bot_rocket`, `bot_heavy`, `bot_heavy_boss`. The game's maps also have `comanche` (helicopter), `goliath`, `airbot_drone` and `airbot_osprey`. Those need more tables (`zbs_heli`, `zbs_path_d`, `zbs_abot`), which aren't explained here yet: start without them.

### 6.6 The routes: zbs_ap and zbs_move

`zbs_ap_<map>.csv` has the attack points: `id,x,y,z,standAttack`. Several lines with the same id are one group.

`zbs_move_<map>.csv` has the routes: `id,path0,path1,path2`. They're steps, one after another: the enemy walks to `path0`, and from there to `path1` and `path2` if they're filled in. Each one is an attack point id, or several separated by spaces: then it picks one that nobody is using. A soldier who stops to shoot on the way only walks again if its route has another step, so give soldiers two or three if you want them to keep coming.

It's easier to place `csnz_attackpoint` in the editor and leave these two to the launcher. To do that after writing the tables out, delete both files.

### 6.7 Moving forward: triggers

In a map you walk through (gametype 1), waves start when the players get somewhere.

1. Draw a box with the texture `AAATRIGGER`, make it a `zbstrigger` and give it an `id`.
2. Say what it does in `zbs_trg_<map>.csv`:

```
id,type,map trigger id,wave id,cool time,dest ratio,end wave
1,w,1,2 3,0,,
1,w,2,4,0,,2 3
1,g,3,,,50,
```

| Column | What it is |
| --- | --- |
| id | The **round** it works in |
| type | `w`: starts and stops waves. `g`: wins the round. `k`: stops waves and removes their enemies |
| map trigger id | `id` of the `zbstrigger` |
| wave id | The waves it starts |
| cool time | Seconds until it works again. 0: only once |
| dest ratio | For `g`: how many of the players have to get there, in per cent |
| end wave | The waves it stops |

The example: the first box starts waves 2 and 3; the second stops them and starts 4; the round is won when half the players reach the third. `k` is what the code seems to do, and hasn't been tried.

**Stop the waves you leave behind** with `end wave`, or the enemies keep coming from them.

### 6.8 Doors, explosions and the rest

- `zbs_evt_<map>.csv` fires something in the map at a given second: `round,startTime,triggerName`. The name is the `targetname` of a `multi_manager`, a door, an explosion...
- `zbsbreak` is a `func_breakable` with two more keys: `hmdmgratio` (damage from people, times) and `zbdmgratio` (damage from enemies, times). 0: they can't break it.
- `trigger_clearpoint`: with one in the map, reaching 100% fires its `target` instead of winning the round.
- `zs_destination`: arrows on the screen to the next place.
- `ze_counter`: a countdown on the screen. `label`: your own text.
- `trigger_bgm`: plays one of the game's MP3s. `filename`: without `.mp3`.

## 7. Zombie Scenario

The same as Human Scenario, with zombies. The name starts with `zs_`. Place `playerspawn`, one `info_player_start`, `zombiespawn` and `func_buyzone`: the launcher makes 10 rounds, with a boss in the fifth and the last. Zombies need no routes, so there's no `zbs_ap` or `zbs_move`.

In the rounds, the file starts with seven lines instead of six:

```
gametype,0
roundTime,180
wall,0
wall,0
wallexp,0
RewardRound,0
round,waveTypes,GoalKillCount,damageAdd,attackRangeAdd,healthAdd,armorAdd,speedAdd,IntervalAdd,moneyAdd,BGM,PlayerSpawn
```

The two `wall` lines and `wallexp` are about the barricades: the game's story maps have 125, 200 and 160, the ones where you hold out 0. The third column is `GoalKillCount` (0 in the game's maps we looked at) and the gametypes are:

| gametype | A round is won by |
| --- | --- |
| 0 | Holding out `roundTime` seconds (zs_lostcity, zs_2gate, zs_trap) |
| 1 | Moving forward, as in 6.7 (most of the story maps) |
| 3 | Protecting a `zbstarget` (zs_defense). Not looked into yet |

**appearance** for zombies: `zombi_host`, `zombi_origin`, `speed_zombi_host`, `speed_zombi_origin`, `heavy_zombi_host`, `heavy_zombi_origin`, `pc_zombi_host`, `pc_zombi_origin`, `heal_zombi_host`, `heal_zombi_origin`, `resident_zombi_host`, `resident_zombi_origin`, `boomer_zombi_host`, `boomer_zombi_origin`, `deimos_zombi_host`, `deimos_zombi_origin`, `zombiedog`. The ones that end in `origin` are the strong ones. Bosses: `zbs_bossS_jun00`, `zbs_bossS_jun01`. The big ones (`zbs_bossL_...`) need a room of their own and more entities (`boss_action`, `boss_room`).

The columns `skill`, `Killtype` and `EventClass` go with the kind of zombie: copy them from the table the launcher writes.

Barricades: `zbsbreak`. If the map has any that enemies can break, the game also puts its wall upgrade machine in the map. `zbsbreak_dontupgrade`, anywhere, takes that away.

## 8. Other modes with entities of their own

These are the entities the game's own maps have. They're all in `csnz.fgd`.

**Zombie Escape (20)**: `ze_exit` (a brush, the way out; the launcher goes by it), `ze_breakable` (its health grows with the players: `health_modifier`), `ze_button`, `ze_counter`, `ze_status` (how far they've got: ids in order), `ze_item` (id 1 to 3). Both teams' spawns. Lifts and gates are ordinary `func_train` and `func_door`.

**Challenge (12)**: `chall_start` and `chall_finish` (brushes; the launcher goes by the first), `chall_check0`, `1`, `2` (checkpoints), `chall_return` (a floor that takes you back). Spawns: `chall_spawnct0` and `chall_spawntr0` at the start, and 1 and 2 for each checkpoint.

**Soccer (16)**: `ctgoal` and `trgoal` (brushes; the launcher goes by the first), `ctgoalpoint` and `trgoalpoint`, `ballspawn1` (with `minX`, `maxX`... the limits of the pitch), `ballspawn2`, `ballspawn3`, `ctsafezone` and `trsafezone`, `ctkeeperzone` and `trkeeperzone`, `ctattackspawn` and `trattackspawn`.

**Hide and Seek (37)**: `func_escapezone`, a brush.

**Useful in any map**: `trigger_jumppad` (throws you towards its target), `func_gauge_button` (hold it down; `holdtime`, `label`), `trigger_dynamicfog`, `env_visioncolor`.

Entities that say "not worked out yet" in the editor are in the game's maps, but nobody has looked at what their keys do. The best way to learn one is to see how the game's maps use it: take the maps out with **Get the game's files...** and open the `.bsp` with a viewer, or turn it into a `.map` with a decompiler for GoldSrc.

## 9. When something goes wrong

| What happens | Why |
| --- | --- |
| The map isn't in the room window | Look at the launcher's Activity tab after Play: it says which maps were left out and why. Is the mod on? Look under the right mode |
| `LEAK` when compiling | There's a hole to the outside, or an entity outside the map |
| `hlcsg` can't find a texture | Its `.wad` isn't in the editor's list, or was moved |
| Everything is fully bright | There's no light in the map, or `hlrad` didn't run |
| Entities are only boxes in the editor | The game's folder isn't set to `MapEditor\game` (section 2), or the models haven't been taken out |
| Pink and black squares, or no texture | The `.wad` isn't one of the game's: put it in the mod's folder |
| Bots or soldiers don't move | There's no navigation mesh, or it doesn't reach where they come out |
| No enemies come out | Map Editor > Check the maps. Is there a `zombiespawn` for each `spawnPoint`? |
| Enemies get stuck coming out | The `zombiespawn` is in the floor or too near a wall: 40 units above the floor, 48 from the walls |
| The round never ends | gametype 1 with no boss worth 100 and no trigger of type `g` |
| You can't buy | There's no `func_buyzone` where you start |
| Other players can't join | They need the same mod, with the same map |

Stuck? Ask on our Discord, with the launcher's log and your `.map`.
