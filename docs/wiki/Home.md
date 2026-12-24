# Item IDs

Every item of the game with its number, and how to get it: 3818 items.

## Put an item in your inventory

Write this in the **chat** of the lobby or of a room:

```
/additem <ID> <amount> <days>
```

- `/additem 14` gives you the AWP forever.
- `/additem 165 50` gives you 50 decoders.
- `/additem 14 1 7` gives you the AWP for 7 days.

The amount is 1 and the days are forever when you leave them out. Characters, costumes, paints, boxes and tickets work the same way.

## Get a weapon during a match

Open the **console** in a match that you host and write these two lines:

```
sv_cheats 1
give 14
```

- The number is the item's ID: pistols, rifles, knives, grenades and the weapons from Nexon's last updates all work.
- The weapon is yours until you die or drop it. For good, use `/additem`.
- The weapons from mods use `cw_give` and their internal name. `cw_list` shows them all.
- `sv_cheats 1` lowers the medals you get for that match.
- Some modes don't let you carry other weapons (Zombie Hero as the hero, All Star, Gun Deathmatch...).

## The lists

### Weapons

- [Pistols](Pistols.md) (146)
- [Shotguns](Shotguns.md) (78)
- [Submachine guns](Submachine-guns.md) (74)
- [Rifles and snipers](Rifles-and-snipers.md) (219)
- [Machine guns](Machine-guns.md) (116)
- [Melee](Melee.md) (127)
- [Equipment and grenades](Equipment-and-grenades.md) (120)

### Characters and looks

- [Characters](Characters.md) (152)
- [Character traits](Character-traits.md) (144)
- [Costumes](Costumes.md) (340)
- [Pets](Pets.md) (51)
- [Zombie skins](Zombie-skins.md) (75)
- [Tattoos](Tattoos.md) (17)
- [Sprays](Sprays.md) (310)
- [Damage fonts and kill taunts](Damage-fonts-and-kill-taunts.md) (43)
- [Nameplates](Nameplates.md) (165)

### Weapon upgrades

- [Weapon paints](Weapon-paints.md) (108)
- [Weapon parts](Weapon-parts.md) (113)
- [Crafting](Crafting.md) (165)

### Boxes, decoders and tickets

- [Decoders](Decoders.md) (45)
- [Boxes and rewards](Boxes-and-rewards.md) (665)
- [Tickets and event items](Tickets-and-event-items.md) (181)

### Everything else

- [Skill Perks](Skill-Perks.md) (27)
- [Zombie Scenario add-ons](Zombie-Scenario-add-ons.md) (28)
- [Passes, boosts and other items](Passes-boosts-and-other-items.md) (309)

*Made by [`gen_item_wiki.py`](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/blob/main/mod/tools/gen_item_wiki.py) from the game's own item list. Something wrong? [Tell us](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues).*
