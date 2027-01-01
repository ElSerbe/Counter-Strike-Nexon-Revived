# Metamod and AMX Mod X for Counter-Strike Nexon

Server plugins, as in Counter-Strike 1.6, in the rooms you host. The players who join don't need anything.

There are two ways to use them, and the files are in `Bin\cstrike\addons` for both:

- **The modes of the "Other" section.** In *Create Room*, the last tile of the mode list, *Other*, opens a page with the modes made with plugins. Nothing has to be turned on: Metamod, AMX Mod X and the mode's plugin are loaded when that match starts.
- **Plugins in any match you host.** Launcher > More > **Server plugins (AMX Mod X)**, from the next Play. Off, nothing of this is loaded until a match of the *Other* section.

It's new: a plugin made for Counter-Strike 1.6 may work as it is, may need changes, or may not be possible. Ask for the ones you'd like in [the suggestions thread](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues/314).

## Add a plugin

1. Copy its `.amxx` to `Bin\cstrike\addons\amxmodx\plugins` (launcher > More > **Open the plugins folder**). If you have its text (`.sma`), **Compile a plugin (.sma)...** does this and the next step.
2. Add a line with its file name to `Bin\cstrike\addons\amxmodx\configs\plugins.ini`.
3. Start the game from the launcher.

A plugin is a program: only add the ones you trust. If something fails, the reason is in `addons\amxmodx\logs`. In the console, `amxx plugins` lists the ones that run and `meta list` shows that Metamod is there.

The files of `configs` that you change are kept when the mod is updated.

You're the admin of the rooms you host: `amxmodmenu` opens the menu.

## Get one as a mod

A mod can bring plugins and modes as text, with their models and maps ([how to make one](../../docs/plugins-tutorial.md#8-share-it-as-a-mod-on-gamebanana)). The launcher compiles them, says what they do besides playing and asks before using them (`launcher/ModPlugins.cs`): the modes appear in *Other*, and the rest run in every match while **Server plugins** is on.

What a plugin can do with files has a limit in this version, whoever it comes from (`csnz.cpp` in `patches/amxmodx.patch`): nothing out of the `cstrike` folder, and nothing written with a name Windows or the game could run. Modules and Metamod's plugins are only loaded from a `.dll`.

## Add a mode to the "Other" section

1. Copy its `.amxx` to the `plugins` folder. Don't write it in `plugins.ini`: it would run in every match.
2. In `configs`, make a file called `modes-<any name>.txt` with a line like this one:

```
my_mode | 2 | My Mode | What it is, in a sentence. | 57
```

That is: the plugin without `.amxx`, the number of the game's mode it's played over (0 Original, 1 Deathmatch, 2 Team Deathmatch), its name, a sentence about it, and the mode whose picture it shows (this one can be left out).

A mode that needs maps made for it has one more field, with the start of their names: `| 16 | surf_* my_surf_*`. The map window then shows only those, once the mode is chosen (with none of them in the game, the mode isn't in the list).

Two more fields, for a mode of rounds or with roles (leave the ones before empty if you don't need them, `| 57 | | 3 21 7 2 | drawn`):

- **Rounds**: the mode is won by rounds and not by points. The numbers are the least, the most, the usual one and the step of the list the room offers. Your plugin counts them with `match_rounds` (`csnz_modes.inc`).
- **Sides**, over Team Deathmatch. Nothing: everybody plays on the side they chose in the room. `wish`: the plugin decides how many there are of each, and the side in the room is what one would like to be (`roles_wished`, `csnz_rounds.inc`). `ffa`: no plugin, the game's own mode without its teams; only for Gun Deathmatch (22). `drawn`: the plugin says who is what. `none`: there are no sides. With these last two the room shows one list of players.

What your plugin says in the chat goes through the game's word filter, which also looks inside words: "button" and "moment" come out with asterisks.

The host's plugin does everything, so the players who join don't need it. The room says which mode it plays, and in *Extra Settings* you can choose another one of the same base mode, or none.

The ones that come with the mod are in `plugins`, and they are good examples:

| Mode | Over | What it is |
| --- | --- | --- |
| Gun Deathmatch: FFA | Gun Deathmatch | Everybody against everybody, a new weapon every few kills and a grenade for the last one. It has no plugin: it's the game's own mode without its teams. |
| One in the Chamber | Deathmatch | A pistol with one round, and a hit kills. Each kill gives you another round. |
| Juggernaut | Deathmatch | One player has far more health. Kill the Juggernaut and you become the next one. |
| Weapon Roulette | Deathmatch | Everyone has the same gun, and it changes every 30 seconds. |
| Scouts & Knives | Team Deathmatch | Only Scouts and knives, with low gravity. |
| Headhunter | Team Deathmatch | A hit in the head kills. Anywhere else it does little. |
| Vampire | Team Deathmatch | Half of the damage you do heals you. |
| Explosive Finish | Team Deathmatch | Everyone who dies blows up a second later. Keep your distance! |
| King of the Hill | Team Deathmatch | Take the circle and hold it: a point a second for your side. |
| Domination | Team Deathmatch | Three circles. Each one your side holds gives it points. |
| Kill Confirmed | Team Deathmatch | A kill only counts when somebody of your side takes the coin it leaves. The other side can take it too, and then it's worth nothing. |
| Instagib | Team Deathmatch | A ray gun for everybody: one hit kills, and the ammunition never ends. |
| Harvester | Team Deathmatch | Each kill leaves a skull. Take the enemy's to their base: the more you bring at once, the more each is worth. |
| Payload | Team Deathmatch | A bomb on wheels in the middle of the map: walk beside it and it rolls to the other side's base. It stops with an enemy beside it. |
| Red Rover | Team Deathmatch | Whoever dies changes side. A side is left with nobody and the round ends; the one with the most kills wins. |
| Clan Arena | Team Deathmatch | One life a round, and everybody has the same weapons and 200 health. The last side standing wins. |
| Freeze Tag | Team Deathmatch | Nobody dies: they freeze. Stay next to a frozen friend and they're back. The side that freezes the whole other one wins. |
| VIP | Team Deathmatch | One life a round. The Counter-Terrorists take their VIP to the green way out, marked on everybody's screen, and the Terrorists stop them. They also win if none of the other side is left. |
| Hot Potato | Team Deathmatch | One life, no weapons, and somebody has a bomb. Touch another one and it's theirs. The last one alive wins. |
| Base Builder | Team Deathmatch | A minute to build something to hide behind, with boxes. Then the zombies come (three kinds, with the claws, voices and healing of the game's own), and they can break them. Nobody sees or shoots through a box, so leave a gap. The builders win if one of them is alive at the end. |
| Battle Royale | Deathmatch | One life, crates with weapons, and a zone that closes. Be the last one alive. |
| Battle Royale: Squads | Deathmatch | The same in squads of two, three or four, by the number of players. The last squad wins. |
| Extraction | Deathmatch | Boxes with things of value, and a way out that opens somewhere else each time. Stay in it four seconds with what you carry and it's yours, for the next matches too: it buys the weapons you go in with (`/kit`). If you die, you drop it all. A point of the scoreboard is $500 taken out. |
| Warcraft | Team Deathmatch | Choose a race. Kills give you levels, and levels give you skills. |
| Superpowers | Team Deathmatch | Everybody has a power, and another one in the next life. |
| Paintball | Team Deathmatch | Balls of paint you can see coming. Two hits and out. |
| Grenade War | Team Deathmatch | Only grenades, and a new one right after each throw. |
| Deagles | Team Deathmatch | Only the Desert Eagle, with all the ammunition you want. |
| Capture the Flag | Team Deathmatch | Take the other side's flag home, while yours is there. |
| Last Stand | Team Deathmatch | Hold out together against waves that never stop getting stronger, with a boss every five. |
| Traitor | Deathmatch | One in four is a traitor, and only the traitors know it. They kill the others when nobody looks (their knife kills with one stab). The others win if they find them all, or if the time ends. Nobody is told who killed whom: only what somebody saw, and who the dead were once their body is found. The detective, in blue, reads more in a body. |
| Predator | Team Deathmatch | One player hunts the others with a knife, almost invisible, faster, and with a leap (RELOAD). They win if they kill it, or hold the green circle when the rescue opens 80 seconds before the end. |
| Hide'n'Seek | Team Deathmatch | The Terrorists hide, the Counter-Terrorists seek with knives. |
| Match | Original, `de_*` | A round with knives for the side, and then the first to the room's win limit (13 without one). The sides change one round before that number. |
| Retakes | Original, `de_*` | The bomb is already planted: hold the site, or take it back. |
| Practice | Team Deathmatch | Nobody dies: grenades that draw their way, AI players where you put them, and what each shot does. |
| Surf | Team Deathmatch, `surf_*` | Down the ramps, holding the key of their side. |
| Climb | Team Deathmatch, `kz_*` `bhop_*`... | Up to the end against the clock, with checkpoints of your own (also `/cp` and `/tp` in the chat, or `bind mouse4 climb_cp` and `bind mouse5 climb_tp`). |
| Deathrun | Team Deathmatch, `deathrun_*` | One player has the traps, and everybody else has to run through them. |
| Jailbreak | Team Deathmatch, `jail_*` `jb_*` | Guards, prisoners, and a warden who gives orders from a menu (`say menu`). Who attacks a guard or has a gun is a rebel (red). Who doesn't obey is orange, and can be shot until they do. Once every three rounds the warden can make it Zombie Day, Hide and Seek or War Day. The last prisoner chooses a duel: knives, Deagles, or one round each. |
| Race | Team Deathmatch, `ka_*` `race_*` | From one end of the map to the other, on foot or in karts. |
| Death Race | Team Deathmatch, `deathrace_*` | Break the boxes in your lane, for better or worse, and get to the end first. |
| Fun Maps | Team Deathmatch, `fun_*` | Maps with games, guns and secrets of their own. |

The last seven need maps made for them. The launcher downloads sixteen by the community of Counter-Strike 1.6, each one from its author's page, as a mod called *Community maps* (its `credits.txt` says who made them). Any other map whose name starts like that can be added in a mod, and appears with them.

**Sides.** In the modes with two sides you play on the one you choose in the room. In Jailbreak, Base Builder and Hide'n'Seek the mode decides how many there are of each, and the side of the room is the role you'd like: the team key, or `/role` in the chat, changes it from the next round (when more people want a role than there are places, they take turns). In Deathrun and Predator it goes by turns, and in races, climbing, Surf, Practice, Last Stand, Hot Potato and Fun Maps there are no sides: the room shows one list of players. In Battle Royale: Squads the team key or `/squad` chooses with whom you play. In a list of modes of your own (`modes-<name>.txt`) it's the last field of the line; `configs/modes.txt` explains it.

What each person has in Extraction and Warcraft's levels are kept in `data/vault`, and `csnz_warcraft_level 6` in the host's console is the least level everybody has.

What they share is in `plugins/include/csnz_modes.inc`:

- `own_weapons()` in `plugin_init`: the mode hands out the weapons. The AI players don't buy theirs, the window of weapon sets doesn't open and there is no money. `keep_weapons(id, names, count)` leaves a player with those and nothing else.
- `set_team_scores(t, ct)`, `team_score(team)`, `score_limit()` and `add_frags(id, n)`: the match's own score, so the game ends it by itself at the limit of the room. Half way there, Team Deathmatch changes everybody's side and swaps the two scores: a mode that counts by itself has to swap its own (`put_scores` in `other_king_of_the_hill.sma`).
- **Texts on the screen.** Four at once, a channel each, as in Counter-Strike 1.6 (the game had room for one; botassist's `screen_texts.inl`). `tell(id, r, g, b, y, seconds, text, ...)` chooses the channel by the height: the bar of the mode above 0.15, what has just happened above the middle, the rest under the crosshair. The fourth is for the rules and for lists on the left. A new text takes the place of the one before in its channel. `set_dhudmessage` has eight more places, with bigger letters. While `reading_rules(id)`, a list of the mode waits.
- `menu_for(id, menu, seconds)` and `close_menu(id)`: a menu that goes away when its time is over. With `menu_display` alone this game leaves it on the screen.
- `watch_another(id)`, once a second: somebody dead who has to wait sees through the eyes of those who are left.
- **Where the AI players go.** They don't know the rules of a plugin, but they can be sent somewhere. `ask_places()` in `plugin_init` and `get_places(places)` later give up to eight open places about as far from one side's spawns as from the other's. `set_goal(place, radius, kind, team)` sends them: kind 0, go there and then do as they like; 1, stay and watch; 2, as 0, but going in even while they fight. `clear_goal(team)` ends it.

- **Places on the screen.** `mark(id, slot, place, color, seconds, words)` puts a diamond with some words and the distance over a place, seen through the walls (eight slots a player; id 0 is everybody). `mark_player(id, slot, who, ...)` follows a player, and `unmark(id, slot)` takes it away. Tell it again before its seconds are over.
- **Zombies.** `csnz_zombie.inc`: `zombies_precache()`, `zombies_ready()`, and then `make_zombie(id, health)` and `not_zombie(id)`. They have the body, claws, voice and healing of the game's zombies.
- **Things nobody sees through.** With the variable `csnz_walls` at 1, the AI players don't see through the entities whose `pev_iuser4` is 5540.
- **One player or one side.** `bot_goal(id, place, radius, kind)` (`csnz_bots.inc`) sends one AI player. Kind 3 is to go there and stay without fighting, and kind 4 to get out of there. `leave_alone(id, on)` and `calm(id, on)` are for truces: a player nobody attacks, and one who attacks nobody. `ask_corners()` and `corners(places)` give up to 24 places to hide.
- `stay_dead(id)`, `bots_unarmed()`: somebody who doesn't come back by himself, and AI players who don't buy.
- **Places all over the map.** `ask_spread()` (once `get_places` has answered), later `corners(at, most)`: up to forty, apart from each other, for what is found or falls from the sky (`csnz_places "?spread"`).
- **Places near a point.** `csnz_places "?near x y z from to"` answers with up to sixteen places to stand at, apart from each other, that far from the point walking.
- **How they shoot.** `bots_aim(how)` (`csnz_bots.inc`) is for modes where shooting as always is no use: `"head 0.75"` (how many of their shots go to the head), `"lead 2200 0.35"` (bullets that fly at that speed and fall that much: they aim ahead and above), `"sure 1100"` (they fire only when on target and not further), with `hunt` behind it to use the knife when there are no rounds left. How well they do it is their skill (`other_aim.inl`).
- **A way learnt from people.** `csnz_trail.inc` writes down how a person gets to the end of a climbing map, and the AI players follow it. It's kept in `data/csnz_ways/<map>.txt`; the ones that come with the mod are in `configs/ways`. In a climb they are moved along it; with `#define TRAIL_ON_FOOT` (Deathrun) they run and jump along it themselves, so traps and falls are for them too.
- **Squads.** `csnz_squads`, a character for each player (the first is player 1): the AI players don't take those with the same one for enemies, even in Deathmatch. `0` is nobody's.
- `nobody_fights()` in `plugin_init`: the AI players don't look for enemies, not even with a knife. For races.
- `one_side()` in `plugin_init`: a mode in which everybody may be on the same side (races, climbing). Without it the game waits for ever for the other team, and the time of the match never runs out.

Two more files are for the modes with rounds of one life (`csnz_rounds.inc`: sides, turns, roles people ask for with `roles_wished`, the clock, doors and boxes back in their place) and for the ones with a course (`csnz_course.inc`: points from `configs/courses/<map>.txt`, best times; `wait 22` in that file is how long the map takes to put everybody on the line).

A plugin that doesn't use the include file can do the same with cvars: `csnz_own_weapons 1`; `csnz_places "?"`, answered in less than a second with `x y z;x y z;...` (or `none`); and `csnz_goal`, `csnz_goal_t`, `csnz_goal_ct` with `"x y z radius kind"`; for each player, `csnz_goals` with `"number x y z radius kind;..."`; `csnz_peace` with the two masks; `csnz_aim` as `bots_aim`; and `csnz_one_side 1`. They are read three times a second, in Deathmatch and Team Deathmatch.

`data/csnz_weapons.txt` has the number and the name of every weapon a plugin can give.

## Write a plugin

**[The tutorial](../../docs/plugins-tutorial.md)** goes from nothing to a plugin and a mode of your own, step by step, and says how to send us yours. The two it explains are in `plugins/examples`.

The compiler comes with the mod: launcher > More > **Compile a plugin (.sma)...**, or `amxxpc.exe` in `addons\amxmodx\scripting`, with the include files (AMX Mod X's own, and ours) and the text of every mode next to it. For the ones in this repository, put the `.sma` in `plugins` and run `python -X utf8 build.py compiler scripts`.

To review a plugin somebody sends: `python -X utf8 check_plugin.py <file.sma>` compiles it and lists what it does outside the match (files, the internet, the console, other people's settings).

What is different from Counter-Strike 1.6:

| | Counter-Strike 1.6 | Here |
| --- | --- | --- |
| Weapon numbers (`CSW_`) | 1 to 30 | The old guns keep theirs (`CSW_AK47` is 28). The others go up to about 850: use `get_weaponid("weapon_...")` and `get_weaponname`. |
| `pev->weapons` | A bit for each weapon | Doesn't exist. Use `user_has_weapon`, `get_user_weapons`. |
| Models, sounds and sprites | Precache in `plugin_precache` | The same. A name asked for too late is left out and written in the console, instead of ending the match. |
| `TeamInfo` message | `TERRORIST`, `CT` | `T`, `C`, `S`, `U`. The natives give the usual names. |
| `TextMsg` message | Kind, text | Kind, three bytes, text. In the middle of the screen (`print_center`) the game fills in no `%s`: write the whole text yourself. `client_print` does it. |
| `DeathMsg` message | Killer, victim, headshot, weapon's name | Killer, victim, assistant, headshot, a byte, weapon's **number**, then more |
| `CurWeapon` message | Bytes | Byte, short (weapon), short (magazine), then more |
| `Health`, `Battery`, `Money` messages | Byte, short, long | Long |
| `ScoreInfo` message | Index, frags, deaths, class, team | Index, frags, deaths, four numbers of the teams |
| Temporary effects (`SVC_TEMPENTITY`) | A few have one field less, or their decal in a byte | Nothing to do: Metamod translates what the plugins draw (`nx_effects.inl`, in `patches/metamod-hl1.patch`) |

These modules are here: `fakemeta`, `engine`, `fun`, `cstrike`, `hamsandwich`, `nvault`, `json`, `regex`, `sqlite`, `sockets`. `csx` (statistics) isn't.

`hamsandwich` has the functions whose place in the game's tables has been checked. `cstrike` has money, teams, deaths, armor, bomb, defuse kit, night vision, zoom, weapons and ammunition. A native whose data isn't known writes an error in the log and does nothing. What is known is in `gamedata`.

Not yet: `CS_OnBuy`, `CS_OnBuyAttempt`, `CS_InternalCommand`, `cs_create_entity`, `cs_find_ent_by_class`, hostage natives, the shield.

`exec` finds the settings files of the disk when a plugin or AMX Mod X asks for them (the game's own only looks in its packs).

The file natives with `use_valve_fs` (`file_exists(name, true)`, `fopen`, `open_dir`...) see the game's own files too, the ones inside its packs.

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

The idea of bringing them here came from [Loner-Strike](https://github.com/jamesontucker/Loner-Strike) (GPL 3), by jamesontucker, and so did King of the Hill, Battle Royale, Warcraft, Superpowers, Paintball, Grenade War and Deagles: that game has modes with those rules. The other modes with rules of theirs, and the ones for the community's maps, started there too. The plugins here were written from scratch for this one, but for one part: how the AI players surf (`other_surf.sma`) is adapted from its `gm_botsurf`. The maps made these modes famous long before: Surf, Kreedz, Deathrun, Jailbreak and Hide'n'Seek belong to the players of Counter-Strike 1.6 who invented them. Warcraft's idea is older too: Warcraft 3 Frozen Throne, the plugin by Pimp Daddy, Geesu and many others.
