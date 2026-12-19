# Custom weapons (mods)

botassist (`custom_weapons.inl`) plays weapons that are defined only by data. Each mod is a folder with a `mod.json`:

- `<game>\Bin\botassist_mods\<mod>\mod.json`: the mods that ship with CSNZ Revived (this folder, copied by the patcher).
- `<game>\Mods\<mod>\mod.json`: your own. A weapon with the same `id` as an earlier one replaces it.

The files are read again at every map, so you can edit a weapon and load a map to try it. In a match, type in the console:

- `cw_list`: every custom weapon, and whether it's on this map.
- `cw_give <id>`: the weapon in your knife's place until you die.

## How it works

The game can only hold weapons of its own classes. A custom weapon rides on one of them, its **carrier**. For now that's the knife (melee slot). Nothing of the game is taken over: no item number and no weapon row change. The carrier is the plain standard knife, bought for that player. The knife's own attacks are held back, and botassist plays the custom weapon on the server: its models, its animations (by name), its sounds, its hits and its damage.

## Format

```json
{
  "name": "My mod",
  "weapons": [
    {
      "id": "myblade",                       // unique, lower case
      "name": "My Blade",
      "carrier": "knife",                    // only "knife" for now
      "carrierItem": 161,                    // the item bought to carry it (161 = the standard knife)
      "carrierView": ["models/v_knife.mdl", "models/v_knife_w.mdl"],  // the carrier's own view models; another knife in hand is replaced
      "maps": ["at_attack", "zm_*"],         // optional: only these maps (a trailing * matches the start); none = every map
      "viewModel": "models/v_myblade.mdl",   // first person
      "playerModel": "models/p_myblade.mdl", // third person (optional)
      "hud": "sprites/knife_myblade.txt",    // optional: its HUD icon, a sprite list whose first line is "sprite x y w h"
      "idle": "idle",                        // animation names in the view model, or numbers
      "draw": "draw",
      "drawTime": 0.8,                       // seconds before the first attack
      "drawSounds": [],                      // optional (a draw sound is often an event in the model already)
      "sounds": [],                          // optional: more sounds to precache, for a mode's own use
      "primary": {                           // left mouse button
        "type": "melee",                     // only "melee" for now
        "damage": 80,                        // each cut
        "range": 90,                         // units from the eye
        "spread": 8,                         // degrees around the aim also checked (more forgiving)
        "moves": [                           // taken in turns
          { "animation": "slash1", "duration": 0.45, "hits": [0.2] },        // seconds: until the next attack, the cuts
          { "animation": "slash2", "duration": 0.5, "hits": [0.35], "damage": 100, "sound": "weapons/myblade_slash2.wav" }
        ],                                   // "sound": played as that move starts (instead of "swing")
        "fast": {                            // optional: other moves while you go at least this fast (units/s)
          "speed": 350,
          "moves": [ { "animation": "spin", "duration": 0.85, "hits": [0.5, 0.7] } ]
        },
        // (simpler: "animations": ["slash1", "slash2"], "rate": 0.5, "hitDelay": 0.1 for the same timing on all)
        "sounds": {
          "swing": [],                       // on every swing
          "miss": ["weapons/myblade_miss.wav"],
          "hit": ["weapons/myblade_hit1.wav", "weapons/myblade_hit2.wav"],  // one at random
          "hitWall": ["weapons/knife_hitwall1.wav"]
        }
      },
      "secondary": null                      // right mouse button: the same fields, or null for none
    }
  ]
}
```

While your knife carries a custom weapon, the weapon selection shows its `name` and the HUD its icon (on a match hosted on your own PC). Sound names are relative to `sound/`. A weapon whose models aren't in the game's files is left out of that map, and a missing sound is left silent; both are written to `Bin\botassist.log`.

## Files

A mod in `<game>\Mods` brings its own models, sounds and sprites in the folders `models`, `sound` and `sprites`: the launcher packs them for the game each time you press Play. They add to the game's files and never replace them. The game's own files and the lost content (`Data\lostcso.nar`) can be used too. Guns (hitscan and projectiles), shop items and scripts aren't possible yet.
