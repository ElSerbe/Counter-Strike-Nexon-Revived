# Metamod and AMX Mod X for Counter-Strike Nexon

Server plugins, as in Counter-Strike 1.6, in the rooms you host. The players who join don't need anything.

There are two ways to use them, and the files are in `Bin\cstrike\addons` for both:

- **The modes of the "Other" section.** In *Create Room*, the last tile of the mode list, *Other*, opens a page with the modes made with plugins. Nothing has to be turned on: Metamod, AMX Mod X and the mode's plugin are loaded when that match starts.
- **Plugins in any match you host.** Launcher > More > **Server plugins (AMX Mod X)**, from the next Play. Off, nothing of this is loaded until a match of the *Other* section.

It's new: a plugin made for Counter-Strike 1.6 may work as it is, may need changes, or may not be possible. Ask for the ones you'd like in [the suggestions thread](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues/314).

## Add a plugin

1. Copy its `.amxx` to `Bin\cstrike\addons\amxmodx\plugins` (launcher > More > **Open the plugins folder**).
2. Add a line with its file name to `Bin\cstrike\addons\amxmodx\configs\plugins.ini`.
3. Start the game from the launcher.

A plugin is a program: only add the ones you trust. If something fails, the reason is in `addons\amxmodx\logs`. In the console, `amxx plugins` lists the ones that run and `meta list` shows that Metamod is there.

The files of `configs` that you change are kept when the mod is updated.

You're the admin of the rooms you host: `amxmodmenu` opens the menu.

## Add a mode to the "Other" section

1. Copy its `.amxx` to the `plugins` folder. Don't write it in `plugins.ini`: it would run in every match.
2. In `configs`, make a file called `modes-<any name>.txt` with a line like this one:

```
my_mode | 2 | My Mode | What it is, in a sentence. | 57
```

That is: the plugin without `.amxx`, the number of the game's mode it's played over (0 Original, 1 Deathmatch, 2 Team Deathmatch), its name, a sentence about it, and the mode whose picture it shows (this last one can be left out).

The host's plugin does everything, so the players who join don't need it. The room says which mode it plays, and in *Extra Settings* you can choose another one of the same base mode, or none.

The ones that come with the mod are in `plugins`, and they are good examples:

| Mode | Over | What it is |
| --- | --- | --- |
| One in the Chamber | Deathmatch | A pistol with one round, and a hit kills. Each kill gives you another round. |
| Juggernaut | Deathmatch | One player has far more health. Kill the Juggernaut and you become the next one. |
| Weapon Roulette | Deathmatch | Everyone has the same gun, and it changes every 30 seconds. |
| Scouts & Knives | Team Deathmatch | Only Scouts and knives, with low gravity. |
| Headhunter | Team Deathmatch | A hit in the head kills. Anywhere else it does little. |
| Vampire | Team Deathmatch | Half of the damage you do heals you. |
| Explosive Finish | Team Deathmatch | Everyone who dies blows up a second later. Keep your distance! |
| King of the Hill | Team Deathmatch | Take the circle and hold it: a point a second for your side. |
| Battle Royale | Deathmatch | One life, crates with weapons, and a zone that closes. Be the last one alive. |
| Warcraft | Team Deathmatch | Choose a race. Kills give you levels, and levels give you skills. |
| Superpowers | Team Deathmatch | Everybody has a power, and another one in the next life. |
| Paintball | Team Deathmatch | Balls of paint you can see coming. Two hits and out. |
| Grenade War | Team Deathmatch | Only grenades, and a new one right after each throw. |
| Deagles | Team Deathmatch | Only the Desert Eagle, with all the ammunition you want. |

Warcraft's levels are kept in `data/vault`, and `csnz_warcraft_level 6` in the host's console is the least level everybody has.

What they share is in `plugins/include/csnz_modes.inc`:

- `own_weapons()` in `plugin_init`: the mode hands out the weapons. The AI players don't buy theirs, the window of weapon sets doesn't open and there is no money. `keep_weapons(id, names, count)` leaves a player with those and nothing else.
- `set_team_scores(t, ct)`, `team_score(team)`, `score_limit()` and `add_frags(id, n)`: the match's own score, so the game ends it by itself at the limit of the room. Half way there, Team Deathmatch changes everybody's side and swaps the two scores: a mode that counts by itself has to swap its own (`put_scores` in `other_king_of_the_hill.sma`).
- `watch_another(id)`, once a second: somebody dead who has to wait sees through the eyes of those who are left.
- **Where the AI players go.** They don't know the rules of a plugin, but they can be sent somewhere. `ask_places()` in `plugin_init` and `get_places(places)` later give up to eight open places about as far from one side's spawns as from the other's. `set_goal(place, radius, kind, team)` sends them: kind 0, go there and then do as they like; 1, stay and watch; 2, as 0, but going in even while they fight. `clear_goal(team)` ends it.

A plugin that doesn't use the include file can do the same with cvars: `csnz_own_weapons 1`; `csnz_places "?"`, answered in less than a second with `x y z;x y z;...` (or `none`); and `csnz_goal`, `csnz_goal_t`, `csnz_goal_ct` with `"x y z radius kind"`. They are read three times a second, in Deathmatch and Team Deathmatch.

`data/csnz_weapons.txt` has the number and the name of every weapon a plugin can give.

## Write a plugin

Plugins are compiled with the compiler this folder builds (below): put the `.sma` in `plugins` and run `python -X utf8 build.py compiler scripts`. The include files are AMX Mod X's own.

What is different from Counter-Strike 1.6:

| | Counter-Strike 1.6 | Here |
| --- | --- | --- |
| Weapon numbers (`CSW_`) | 1 to 30 | The old guns keep theirs (`CSW_AK47` is 28). The others go up to about 850: use `get_weaponid("weapon_...")` and `get_weaponname`. |
| `pev->weapons` | A bit for each weapon | Doesn't exist. Use `user_has_weapon`, `get_user_weapons`. |
| Models, sounds and sprites | Precache in `plugin_precache` | The same. A name asked for too late is left out and written in the console, instead of ending the match. |
| `TeamInfo` message | `TERRORIST`, `CT` | `T`, `C`, `S`, `U`. The natives and `client_death` give the usual names. |
| `TextMsg` message | Kind, text | Kind, three bytes, text |
| `DeathMsg` message | Killer, victim, headshot, weapon's name | Killer, victim, assistant, headshot, a byte, weapon's **number**, then more |
| `CurWeapon` message | Bytes | Byte, short (weapon), short (magazine), then more |
| `Health`, `Battery`, `Money` messages | Byte, short, long | Long |
| `ScoreInfo` message | Index, frags, deaths, class, team | Index, frags, deaths, four numbers of the teams |
| Temporary effects (`SVC_TEMPENTITY`) | A few have one field less, or their decal in a byte | Nothing to do: Metamod translates what the plugins draw (`nx_effects.inl`, in `patches/metamod-hl1.patch`) |

These modules are here: `fakemeta`, `engine`, `fun`, `cstrike`, `hamsandwich`, `nvault`, `json`, `regex`, `sqlite`, `sockets`. `csx` (statistics) isn't.

`hamsandwich` has the functions whose place in the game's tables has been checked. `cstrike` has money, teams, deaths, armor, bomb, defuse kit, night vision, zoom, weapons and ammunition. A native whose data isn't known writes an error in the log and does nothing. What is known is in `gamedata`.

Not yet: `CS_OnBuy`, `CS_OnBuyAttempt`, `CS_InternalCommand`, `cs_create_entity`, `cs_find_ent_by_class`, hostage natives, the shield.

`exec` finds the settings files of the disk when a plugin or AMX Mod X asks for them (the game's own only looks in its packs).

The bots are the mod's own: they don't know the rules of a plugin, but a mode can send them somewhere (above, *Add a mode*).

Some fields of the player with a name of ours are in `gamedata/common.games/entities.games/cstrike`: Deathmatch lets people back in some seconds after `csnz_flDiedAt`, and the AI players after `m_fDeadTime`. A mode where nobody comes back moves both ahead (`other_battle_royale.sma`).

## Build it

`python -X utf8 build.py` downloads the sources of Metamod, AMX Mod X and the Half-Life SDK at the commits it names, applies `patches`, builds everything and makes `amxx.zip`, what the launcher puts in the game. It needs git, Python, Visual Studio's C++ tools (x86) and nasm.

## How it works

Nexon's engine isn't Valve's: its tables have more functions and in another order, and its structures have more fields. So Metamod doesn't replace the game's DLL here.

- With `-amxx`, `botassist` loads Metamod right after the engine has loaded `mp.dll`, before the game starts. Without it, it loads Metamod just before the map of the first match of the *Other* section (`amxx.inl`, `other_modes.inl`): the messages the game registered long before are taken from the engine's own list.
- `nx_bridge.cpp`, inside Metamod, reads the tables both have already exchanged, shows Metamod the ones it knows (Valve's order), and puts Metamod's functions in Nexon's tables.
- `hlsdk.patch` has Nexon's structures. `layout.cpp` checks about 310 fields when it's compiled.
- It only starts with the `hw.dll` and `mp.dll` it was made for.

## Licence and credits

- [AMX Mod X](https://github.com/alliedmodders/amxmodx), by the AMX Mod X Development Team: GPL 3 or later.
- [Metamod](https://github.com/alliedmodders/metamod-hl1), by Will Day and the AlliedModders community: GPL 2 or later.
- [Half-Life SDK](https://github.com/alliedmodders/hlsdk), by Valve: its own licence, which only allows free mods.
- What is in this folder is under the GPL 3 (`LICENSE`), as they are. It's a program apart from the rest of the mod.

The idea of bringing them here came from [Loner-Strike](https://github.com/jamesontucker/Loner-Strike) (GPL 3), by jamesontucker, and so did King of the Hill, Battle Royale, Warcraft, Superpowers, Paintball, Grenade War and Deagles: that game has modes with those rules. The plugins here were written from scratch for this one. Warcraft's idea is older: Warcraft 3 Frozen Throne, the plugin by Pimp Daddy, Geesu and many others.
