# Make your own plugin or game mode

This page takes you from nothing to a plugin of your own running in your matches, then to a whole game mode in the **Other** section, and at the end tells you how to share it: as a mod on GameBanana, or sent to us to come with the mod.

You don't need to know how to program to follow it. You need the mod, the Windows Notepad and about half an hour.

- [What this is](#what-this-is)
- [1. Your first plugin, in five minutes](#1-your-first-plugin-in-five-minutes)
- [2. What it says, line by line](#2-what-it-says-line-by-line)
- [3. Change it, and make another](#3-change-it-and-make-another)
- [4. Your first game mode](#4-your-first-game-mode)
- [5. The AI players](#5-the-ai-players)
- [6. Bring a plugin from Counter-Strike 1.6](#6-bring-a-plugin-from-counter-strike-16)
- [7. When something doesn't work](#7-when-something-doesnt-work)
- [8. Share it as a mod, on GameBanana](#8-share-it-as-a-mod-on-gamebanana)
- [9. Send us yours](#9-send-us-yours)

## What this is

**Metamod** and **AMX Mod X** are what the servers of Counter-Strike 1.6 have used for twenty years. Metamod sits between the game and whatever wants to change it. AMX Mod X runs *plugins*: small programs that say "when a player dies, do this". Zombie mods, Surf timers, Jailbreak and Deathrun were all made that way.

Counter-Strike Nexon is built on the same engine, but Nexon changed it so much that the ones you can download from their pages don't work in it. So the mod has **its own version of both**:

| | Downloaded from their pages | The mod's |
| --- | --- | --- |
| Made for | Counter-Strike 1.6 | This game: Nexon's tables and structures (`mod/amxx/patches`) |
| How it starts | `liblist.gam` | By itself, when a match needs it. You don't touch any file |
| Version | | AMX Mod X 1.10, with its usual functions |
| Plugins (`.amxx`) | | The same kind of file, made with the same compiler |
| Modules (`.dll`) | Any | Only the ones that come with it: a module made for 1.6 closes the game |

Three things that are good to know from the start:

- **Only the host needs the plugin.** Whoever joins your room sees what it does without installing anything.
- **Don't install the official Metamod or AMX Mod X** in the game's folder, nor copy their `.dll` files there.
- **A plugin is a program.** Only use the ones from people you trust, or whose text you have read.

There are two ways to use one:

1. **In every match you host**: a small change to the game, whatever the mode is.
2. **As a mode of the *Other* section** of *Create Room*: it's loaded only when somebody chooses it.

You only want to play with the ones other people made? Launcher > **Mods** > the tab with GameBanana's mods, and look for the tag *Plugins and Modes*. **Get**, **Allow**, and that's all.

## 1. Your first plugin, in five minutes

It gives you some health back for each kill, and answers when you write `/hello` in the chat. It comes with the mod.

1. Open the launcher and press **More > Compile a plugin (.sma)...**

   A folder opens: `Bin\cstrike\addons\amxmodx\scripting`, inside the game's. The files that end in `.sma` are the *text* of each plugin, the part people write. There are the two of this tutorial, and those of all our modes.
2. Choose **my_first_plugin.sma**. The launcher *compiles* it: it turns the text into `my_first_plugin.amxx`, what the game can run, and puts it in the `plugins` folder.
3. It asks you whether it should run in every match you host. Say **Yes**. If the server plugins were off, it asks you to turn them on: **Yes** again.
4. Press **Play**, and make a room of Team Deathmatch with some AI players.
5. Write `/hello` in the chat. It answers *Hello, (your name)! You have 100 health.*
6. Let somebody hurt you and kill somebody: *+10* in the middle of the screen, and your health goes up.

You have a plugin running. If you don't, go to [When something doesn't work](#7-when-something-doesnt-work).

To stop using it: launcher > **More** > **Open the plugins folder**, go up to `configs`, open `plugins.ini` with Notepad and put a semicolon in front of its line: `;my_first_plugin.amxx`.

## 2. What it says, line by line

Open `my_first_plugin.sma` with Notepad, or better with [Notepad++](https://notepad-plus-plus.org) or Visual Studio Code. The language is called *Pawn*. This is all of it:

```pawn
#include <amxmodx>
#include <fun>
#include <hamsandwich>
```

What the plugin uses. `amxmodx` is always there. `fun` has health, speed and gravity. `hamsandwich` lets you know when something happens to a player: a spawn, a hit, a death. Each one is a file you can read in `scripting\include`.

```pawn
new g_heal // the setting "my_first_heal"
```

A box to keep a number in. `new` makes it, and `g_` at the start is only a habit, to remember that every part of the plugin can see it. What goes after `//` is a note for people: the compiler doesn't read it.

```pawn
public plugin_init()
{
	register_plugin("My First Plugin", "1.0", "your name")
	g_heal = register_cvar("my_first_heal", "10")
	register_clcmd("say /hello", "said_hello")
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
}
```

`plugin_init` is called once, when the map has been loaded. Here you say what you want to be told about:

- `register_plugin`: its name, version and author. Put yours!
- `register_cvar`: a setting that can be changed in the console while you play. Its value is 10 until somebody writes `my_first_heal 25`.
- `register_clcmd`: when a player writes `/hello`, call the part named `said_hello`.
- `RegisterHam`: when a player dies, call `killed`. The `1` means *after* it has happened (`0` would be before, in time to change it), and `true` means the AI players too.

```pawn
public said_hello(id)
{
	new name[32]
	get_user_name(id, name, charsmax(name))
	client_print(id, print_chat, "Hello, %s! You have %d health.", name, get_user_health(id))
	return PLUGIN_HANDLED
}
```

`id` is the player's number, from 1 to 32: nearly everything works with it. `name[32]` is a box for a text of up to 31 letters. In the message, `%s` is replaced by a text and `%d` by a number, in order. `PLUGIN_HANDLED` means that the line has done its job, so the others don't read `/hello` in their chat.

```pawn
public killed(victim, killer)
{
	if (!(1 <= killer <= MaxClients) || killer == victim || !is_user_alive(killer))
		return
	new heal = get_pcvar_num(g_heal)
	set_user_health(killer, min(100, get_user_health(killer) + heal))
	client_print(killer, print_center, "+%d", heal)
}
```

The first lines say when to do nothing, and **they matter more than they look**: somebody who falls from a roof has no killer (`killer` is 0), and asking for the health of player 0 is an error. `!` is *not*, `||` is *or*. After that, the killer gets their health, never over 100.

## 3. Change it, and make another

**Change a number.** In the console, in a match: `my_first_heal 50`. It works at once.

**Change the text.** Write something else in the message, save the file, and compile it again (step 1). It runs from the **next match**: the game reads the plugins when it loads a map, so you don't have to close it.

**Make a new one.** Copy `my_first_plugin.sma`, call the copy `my_second_plugin.sma`, change its name in `register_plugin` and go on from there. Things to try, each with one line:

| You want | Write |
| --- | --- |
| Run faster, after a spawn | `set_user_maxspeed(id, 320.0)` |
| Jump like on the moon | `set_user_gravity(id, 0.4)` |
| A weapon | `give_item(id, "weapon_deagle")` |
| Armor | `set_user_armor(id, 100)` |
| $16000 | `cs_set_user_money(id, 16000)`, with `#include <cstrike>` at the top |
| Something every ten seconds | `set_task(10.0, "my_part", 0, "", 0, "b")` in `plugin_init`, and a `public my_part()` |
| A big text on the screen | `set_hudmessage(255, 200, 60, -1.0, 0.3, 0, 0.0, 3.0)` and then `show_hudmessage(id, "Hello!")` |

Where to find the rest:

- [AMX Mod X's list of functions](https://www.amxmodx.org/api/), with a search box.
- `scripting\include`: the same, in your own computer.
- **The text of our 31 modes**, in the same `scripting` folder. Vampire, Headhunter and Deagles are the shortest. They are free to copy from.
- `addons\amxmodx\data\csnz_weapons.txt`: the name of each weapon of this game that can be given.

## 4. Your first game mode

A mode is a plugin with rules, and with a line that puts it in the *Other* section. The mod brings one to start with, `my_first_mode.sma`: **Moon Pistols**. Low gravity, a USP for everybody, and a headshot counts as two kills.

1. **More > Compile a plugin (.sma)...** > **my_first_mode.sma**. When it asks if it should run in every match, say **No**: a mode is loaded only when it's chosen.
2. Press **More > Open the plugins folder**, go up to `configs`, and make a text file called **`modes-mine.txt`** with this line:

   ```
   my_first_mode | 2 | Moon Pistols | Low gravity and a USP. A headshot counts as two kills. | 23
   ```

   | Part | What it is |
   | --- | --- |
   | `my_first_mode` | The plugin's file, without `.amxx` |
   | `2` | The game's mode it's played over: `0` Original (rounds, the bomb), `1` Deathmatch, `2` Team Deathmatch |
   | `Moon Pistols` | Its name |
   | `Low gravity...` | What it is, in a sentence |
   | `23` | The picture: the one of the game's mode with that number. It can be left out |

   A mode that needs maps of its own has one more part, with how their names start: `| 16 | surf_* my_surf_*`. For modes of rounds, or where the mode decides who is what, there are [two more](../mod/amxx/README.md#add-a-mode-to-the-other-section).
3. Start the game. *Create Room*, the last tile (**Other**), and there it is.

What a mode does that a small plugin doesn't, all of it in `my_first_mode.sma`:

```pawn
#include <csnz_modes>
```

Our own file of functions for modes. It includes `amxmodx`, `fun`, `cstrike`, `hamsandwich` and `fakemeta` for you.

```pawn
new const WEAPONS[][] = { "weapon_knife", "weapon_usp" }
```

A list of texts that doesn't change: the weapons of the mode.

```pawn
	own_weapons()
```

In `plugin_init`: the mode hands out the weapons. The shop doesn't open, there is no money, and the AI players don't buy theirs.

```pawn
	rules(id, "Moon Pistols", "Low gravity and a USP. A headshot counts as two kills.")
```

After a spawn: the rules, once for each player, on the screen and in the chat. Always tell people what they are playing.

```pawn
public watch()
	FOR_ALIVE(id)
	{
		if (keep_weapons(id, WEAPONS, sizeof WEAPONS))
			engclient_cmd(id, "weapon_usp")
		cs_set_user_bpammo(id, CSW_USP, 100)
	}
```

Twice a second: everybody who's alive has those weapons and nothing else, whatever they picked up from the ground, and all the ammunition they want.

```pawn
public hit(victim, attacker, Float:damage, Float:direction[3], trace, bits)
	g_head[victim] = get_tr2(trace, TR_iHitgroup) == HIT_HEAD
```

Before each hit does its damage: was it in the head? It's kept for when we are told about the death.

```pawn
		add_frags(killer, 1)
		tell(killer, 120, 200, 255, 0.62, 1.5, "Headshot! +1")
```

One more kill on the scoreboard, and a text for 1.5 seconds. The three numbers are its colour (red, green and blue, from 0 to 255) and `0.62` its height, from 0 (the top) to 1.

What else is in that file (the team's score, menus that close by themselves, circles on the floor, somebody dead who watches the others, places of the map) is explained in [the plugins' README](../mod/amxx/README.md#add-a-mode-to-the-other-section). For modes with rounds there's `csnz_rounds.inc`, and for races and climbing `csnz_course.inc`.

**Before you call it done**, play it:

- alone with AI players, and with both teams full;
- until the end of the match, by the score and by the time;
- joining halfway, dying in every way you can think of, and changing team;
- in at least three maps of different sizes.

## 5. The AI players

They fight, buy and walk as always, but **they don't know your rules**. If your mode has a place to be in, tell them:

```pawn
// in plugin_init
ask_places()

// some seconds later: open places about as far from one team as from the other
new Float:places[MAX_PLACES][3]
new count = get_places(places) // -1: not yet
if (count > 0)
	set_goal(places[0], 150.0, 1) // go there and stay
```

| `set_goal`'s third number | What they do |
| --- | --- |
| `0` | Go there, then do as they like |
| `1` | Go there and stay on guard |
| `2` | Go in even while they are fighting (the zone of a Battle Royale) |
| `3` | Go there and stay, without fighting |
| `4` | Get away from there (somebody about to blow up) |

They can also be told how to shoot, when the rules of your mode need it: `bots_aim("head 0.75")` (at the head, three shots of each four), `bots_aim("lead 2200 0.35")` (your bullets fly at that speed and fall: they aim ahead) or `bots_aim("sure 1100")` (each round counts: they only fire when they are sure, and no further than that). `bots_aim("")` is as always.

`bot_goal` (in `csnz_bots.inc`) sends one of them, `nobody_fights()` is for races, and `leave_alone(id, true)` is for somebody they shouldn't attack. King of the Hill (`other_king_of_the_hill.sma`) is a good example to read.

## 6. Bring a plugin from Counter-Strike 1.6

Many work as they are. What you need is its **`.sma`**: with only the `.amxx` nobody can read it, fix it or send it to us.

1. Put the `.sma` in `scripting` and compile it. If it needs an include file you don't have (`fatal error 100: cannot read from file`), it goes in `scripting\include`.
2. If that file belongs to a module (`.dll`) that isn't in the list below, the plugin can't work here.
3. Try it alone, with AI players, and look at the [logs](#7-when-something-doesnt-work).

Modules that are here: `fakemeta`, `engine`, `fun`, `cstrike`, `hamsandwich`, `nvault`, `json`, `regex`, `sqlite`, `sockets`. The ones that aren't: `csx` (so `client_death` and the statistics don't exist: use `RegisterHam(Ham_Killed, ...)`), `orpheu`, `reapi`, `okapi`.

What most often has to be changed:

| In the plugin | Why | Instead |
| --- | --- | --- |
| `get_pdata_int`, `set_pdata_*` with a number | Those numbers are places in Counter-Strike 1.6's memory. Here something else is there, and writing on it closes the game | `cs_get_user_...`, or `get_ent_data(id, "CBasePlayer", "m_...")` |
| `pev(id, pev_weapons)`, `1 << CSW_AK47` | This game has about 850 weapons, and 32 bits aren't enough | `user_has_weapon`, `get_user_weapons` |
| Arrays with a place for each weapon: `[31]`, `[CSW_P90 + 1]` | The numbers go up to about 850 | Look for the weapon by its name: `get_weaponid`, `get_weaponname` |
| `message_begin` with `CurWeapon`, `DeathMsg`, `TextMsg`, `ScoreInfo`, `Health`, `Money` | Nexon changed what those messages carry | The functions that do the same (`client_print`, `set_user_health`...), or [the table of the README](../mod/amxx/README.md#write-a-plugin) |
| `client_death`, `client_damage` | They belong to `csx` | `RegisterHam` with `Ham_Killed` and `Ham_TakeDamage` |
| Buying (`CS_OnBuy`), hostages, the shield | Not done yet | |
| Its own models and sounds | Nothing changes: `plugin_precache`, and the files in `Bin\cstrike` | Those who join need them too: they go with the plugin in a [mod](#8-share-it-as-a-mod-on-gamebanana), or alone in a [mod](../mod/tools/botassist/mods/README.md) |

## 7. When something doesn't work

**The compiler complains.** It says the line in brackets: `my_plugin.sma(14) : error 017: undefined symbol "heal"`. Start with the **first** error, because the others are often caused by it, and look at the line above too.

| It says | Usually |
| --- | --- |
| `error 017: undefined symbol` | A name with a typing mistake, or an `#include` that's missing |
| `error 001: expected token` | A bracket, a comma or a quotation mark that's missing, often in the line before |
| `error 054: unmatched closing brace` | One `}` too many |
| `error 035: argument type mismatch` | A text where a number goes, or the other way round |
| `warning 217: loose indentation` | It works. The spaces at the start of the lines aren't even |
| `warning 213: tag mismatch` | It runs, but not as you think: a number that can have decimals needs them (`10.0`, not `10`) |
| `fatal error 100: cannot read from file` | The include file isn't in `scripting\include` |

**It compiles, but nothing happens.**

1. In a match you host, open the console and write `amxx plugins`. Each one says `running`, `debug` or what's wrong with it.
2. *Unknown command*: AMX Mod X isn't loaded. Is **More > Server plugins (AMX Mod X)** on? It works from the next Play.
3. Your plugin isn't in the list: is its line in `configs\plugins.ini`, without a semicolon in front? For a mode: is the first part of its line in `modes-....txt` the same as the file's name?
4. `bad load`: it asks for a module that isn't here.

**It runs, and something goes wrong.** The reason is in `addons\amxmodx\logs`, in the newest file. To see the line of the plugin, write `debug` after its name in `plugins.ini` (`my_first_plugin.amxx debug`). *Invalid player id 0* and *Player out of range* mean that somebody died without a killer, or left.

**The game closes.** Take your plugin out and try again, to be sure that it's the plugin. The most common reason is `set_pdata_*` (see above). If it happens without any plugin, [tell us](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues/new/choose).

## 8. Share it as a mod, on GameBanana

A mod of this game can bring plugins, with their models, sounds and maps. Whoever gets it presses **Get** and **Allow**: their launcher compiles the plugin and puts everything in its place.

1. Launcher > **Mods** > **New mod**, and give it the name of your plugin or mode.
2. Choose it in the list and press **Edit details** > **Add...**:
   - **Mode for the "Other" section (a plugin)**, or
   - **Plugin for every match**.

   It starts with the text of the ones of this tutorial. Is yours written already? In **Its text (.sma)**, press `...` and choose it. The include files (`.inc`) that don't come with the mod go next to it, in the mod's `plugins` folder.
3. Fill in its name and a sentence about it, and for a mode, the game's mode it's played over, its picture and the maps it's for.
4. Press **Try to compile it**. If it's right, **Save**, and play it.
5. Its models, sounds and maps go in the same mod, in the folders `models`, `sound`, `sprites` and `maps`. In the plugin they're written as always (`models/mine/hat.mdl`). Who joins your room needs those files: the game offers them the mod.
6. **Share...** makes one `.zip` with everything. Upload it to [our space on GameBanana](https://gamebanana.com/games/26744), in **Plugins and Modes**. A picture of the game with it on, and its rules in a few lines, is what people look at first.

In the mod it looks like this, if you'd rather write it by hand:

```
My mode\
  mod.json
  icon.png
  plugins\
    my_mode.sma
    my_own.inc          only if it needs one
    lang\my_mode.txt    its texts in other languages, if it has them
  models\  sound\  sprites\  maps\
```

```json
{
  "name": "Moon Pistols",
  "author": "You",
  "version": "1.0",
  "plugins": [
    { "file": "plugins/my_mode.sma", "name": "Moon Pistols", "description": "Low gravity and a USP.", "base": 2, "picture": 23, "maps": "" }
  ]
}
```

Without `base` it isn't a mode: it runs in every match of whoever has it.

**Two mods to copy from**, whole and small:

- [_Kill Combos](../mod/tools/botassist/mods/_Kill%20Combos): a plugin with sprites of its own. "3 COMBO!" over whoever falls.
- [_Weapon Inspect](../mod/tools/botassist/mods/_Weapon%20Inspect): a weapon, and a plugin that makes it do something the game's can't: look at it with a key. What a plugin can know and do with the weapons of a mod is in [the mods' guide](../mod/tools/botassist/mods/README.md#a-weapon-with-a-plugin).

Copy one of those folders to your `Mods` folder, change its name and its `id`, and start changing things.

**What a plugin in a mod can't do.** Whoever gets your mod has to be able to trust it, so:

- it goes as **text** (`.sma`), never compiled (`.amxx`). The launcher says so and leaves the others out;
- the launcher reads what it asks AMX Mod X for and tells the player, before anything runs: that it gives orders to the console, keeps files, names administrators... Take out what you don't need, and that list gets shorter;
- it can't use the internet (`sockets`);
- in this version of AMX Mod X, no plugin can open or write files out of the game's `cstrike` folder, nor make one that Windows could run.

When you upload a new version, the players' launchers get it by themselves, and ask them again if the plugin has changed.

A `.zip` of a plugin for Counter-Strike 1.6, with its `addons\amxmodx\scripting` inside, can also be dropped on the **Mods** window: if it can be compiled here, it's installed as a mod.

## 9. Send us yours

Would you like your plugin or your mode to come with the mod, for everybody? Fill in this form:

**[Send a plugin or a mode](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues/new?template=plugin_submission.yml)**

What happens then:

1. We **read the text** of the plugin, all of it, and we **compile it ourselves**. That's why we need the `.sma`; an `.amxx` isn't opened.
2. We play it, with AI players and with people.
3. We tell you there: it's in, it needs changes, or it's not for the mod. We may change some things to make it fit (texts, how the AI players act), and we'll say what.
4. If it's in, it comes with the next version, with your name in its text and in the credits.

It has more chances if:

- it's **yours**, or its licence lets us share it and its author is named. AMX Mod X is under the GPL, so plugins for it are too;
- everything on the screen is in **English**, and short;
- it does **one thing**, well, and says its rules at the start;
- it can be played with AI players, or it's clear that it's only for people;
- it doesn't touch what a plugin shouldn't: other people's settings (`client_cmd` to change their keys), files outside its own, or the internet. If it needs `sockets` or `sqlx`, tell us why;
- its models, sounds and maps are yours too, or free to share.

You don't have the plugin, but you have the idea? [The suggestions thread](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues/314) is for that.

---

Metamod is by Will Day and the AlliedModders community, and AMX Mod X by the AMX Mod X Development Team. How our version is built and what is different in it is in [mod/amxx](../mod/amxx/README.md).
