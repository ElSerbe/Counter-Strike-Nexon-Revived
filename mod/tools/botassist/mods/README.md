# Weapons, paints, characters, accessories, pets, enemies, HUDs and plugins (mods)

A mod can add all of these with one text file, `mod.json`, plus its models and sounds. No programming is needed. What you add is new, next to the game's own: nothing of the game is replaced, unless you ask for it (see [Replacing](#replacing-something-of-the-games)).

- `Mods\<mod>\mod.json`: your own mods, in the folder chosen in the launcher (Mods > Mods folder...).
- `<game>\Bin\botassist_mods\<mod>\mod.json`: the ones that ship with CSNZ Revived (this folder, copied by the patcher).

**The quickest start:** the mod **Examples** in the launcher's **Mods** window, turned off at first. It has a laser pistol, a rocket launcher, a flamethrower, cluster and bouncing grenades, a mine, a character, accessories, a pet and two enemies, all made with files the game already has. Turn it on, try it, and copy what you like into your own mod.

**Without writing anything:** in the **Mods** window, choose your mod and press **Edit details**. A window shows everything in its `mod.json` with a box for each setting, and **Add...** makes a new gun, laser, rocket launcher, flamethrower, grenade, knife, paint, character, accessory, pet, enemy, plugin or mode that already works, to change from there. The `...` next to a model, sound or picture copies the file into the mod. Notes and settings that have no box stay as they are.

**Seeing it before playing:** **3D view**, in the same window, opens a view beside it that follows what you choose and change. A weapon is seen in first person with every animation it has and the hands it will have, in the hands of a counter-terrorist (standing, running, shooting, reloading...) and on the ground; a character with all of its animations, and its hands in first person; an accessory or a pet on an ordinary counter-terrorist. Drag to look around, use the wheel to get nearer. Move an accessory with the right button or with the bars below, and its `offset`, `yaw` and `scale` are written for you. One of the game's own costumes is shown where the game wears it; once you move it, it's placed by your mod (`"native": false`).

**The game's own models:** **The game's models**, in the **Mods** window, has all of them by kind (weapons, characters, costumes, monsters, objects of the maps...), with a search by file or by the name in the game. Each is seen in 3D with its animations, and **Save the model...** takes it out of the game with its textures as `.png`, to change it or to make another from it. In **Edit details**, the `...` next to a model can take one of the game's without copying it. They're Nexon's: don't upload the untouched ones.

**Weapons and player models made for Counter-Strike 1.6:** drop the `.zip` or the folder on the **Mods** window. The launcher asks what you want of them and makes a mod of it, with a `mod.json` ready to change. The choices:

- **Paint**: a skin for the game's weapon, which you put on in the crafting window. The weapon keeps its stats. See [Paints](#paints).
- **New weapon**: another weapon next to the game's, such as an AK-105 next to the AK-47.
- **Replace**: shown in place of the game's, always. See [Replacing](#replacing-something-of-the-games).

Player models become characters with the first two. In a pack with a folder for each weapon, each takes the name in brackets of its folder: `AK47 (Krebs KTR08)` is the Krebs KTR08. Ask their authors before you share that mod: the models and sounds are their work.

## Music

A **music kit** is an item, as in CS:GO: its owner turns it on with Apply in the inventory (Items), and only one can be on. In the launcher, **Mods > Edit > Add > Music kit** asks for the songs. By hand, in `mod.json`:

```json
"musicKits": [
  {
    "id": "nightdrive",
    "name": "Night Drive",
    "description": "Synths for the small hours.",
    "icon": "icons/nightdrive.png",   // 235 x 81; without it, a record
    "get": "shop", "price": 75,       // or inventory, decoder, both: see "How the player gets it"
    "seconds": { "start": 20 }        // only where the usual isn't right
  }
]
```

and its songs in `music/nightdrive/` (its id, or `"folder": "another"`): an MP3, or a folder with several to take turns, for each moment you want.

| In `music/nightdrive` | When | Lasts |
| --- | --- | --- |
| `start` | the round begins | 15 s |
| `win`, `lose`, `draw` | your side wins it, loses it, nobody does | 12 s |
| `mvp` | you killed the most of the side that won. Without it, `win` | 12 s |
| `bomb` | the bomb is planted | to its end |
| `defused` | the bomb is defused | 10 s |
| `death` | you die | 6 s |
| `lobby` | in the lobby, instead of its theme | to its end |

After that long the song fades away; `0` is to its end. What a kit doesn't have stays as the game has it. When the best of the round has a kit with `mvp`, everybody in the room who has that mod hears it (`cl_mvp_music 0` in the console: only your own). In the modes with zombies, your side is the one you end the round on.

**Without an item**, for whoever has the mod on and no kit of their own: the same songs straight in `music`, called `match_start`, `match_win`, `match_lose`, `match_draw`, `match_mvp`, `match_bomb`, `match_defused` and `match_death`, and a folder `Lobby`. They play to their end: five to ten seconds are enough.

## In the inventory

Everything here is an item of the game, from the next time you press Play: in the inventory with its name and picture, in the weapon sets, and the weapons in the buy menu too, where each costs what its carrier does.

| Here | In the game |
| --- | --- |
| a weapon | a weapon of its carrier's kind: buy it, or put it in a weapon set |
| a knife | a melee weapon |
| a paint | a weapon paint, for the weapon it says |
| a character | a character. It's for the class it's on: `"team": "t"` puts it on Terror and the terrorists, else it's on GIGN and the counter-terrorists; with more characters, each on the next class (Guerilla, Arctic, Militia, Leet; Urban, GSG-9, Spetsnaz, SAS). `"class": "sas"` picks another, `"hands": "female"` one with a woman's hands. Put it in your class order (Inventory > Class > Edit Assign Class Order): choosing its class in a match is choosing it, and the menu of the match writes its name on that class. Whoever chooses any other class, of either team, is that one |
| an accessory | a costume for the head, the back or the pelvis (`place`) |
| a pet with a `shot` | a weapon of the Equipment: buying it calls it to you, for free |
| a pet without one | a pet costume |

Any of them can have these too, none needed:

- `"description"`: the text under its name.
- `"help"` (weapons): what its buttons do, in one line. The chat says it the first time somebody draws it. (The game's chat turns some words into asterisks, "button" and "spike" among them: write "left click", "right click".)
- `"icon"`: its picture, a `.png` or `.jpg` in the mod's folder (`"icon": "icons/myak.png"`). 235 x 81 for a weapon, a character or an accessory, 62 x 81 for a grenade or a pet that shoots. Without it, a weapon with its own `viewModel` and a paint get a picture made from their model, and the rest have the game's picture of the same thing, or of its carrier, with its name.
- `"get"`: how the player gets it, and `"price"`: see below.
- `"item": false`: not an item, only in the menus below. For a pet, `"item": "equipment"` or `"item": "costume"` chooses which.

A weapon only needs its first-person model (`viewModel`). From it, the launcher makes the ones that are missing: in the hands of whoever carries it (`playerModel`), on the ground (`worldModel`), and on the character of the lobby and the inventory. It also marks the muzzle where the model doesn't, so the flash of the shots shows. Your files aren't touched, and a `playerModel`, `worldModel` or `icon` of your own always goes first. (It needs a model of Counter-Strike 1.6, version 10.)

### How the player gets it

Without anything else, what your mod brings is in the inventory from the first start. You can have it earned instead:

| `get` | What happens |
| --- | --- |
| `inventory` | it's in the inventory from the first start (the same as not writing it) |
| `shop` | it's for sale in the **Mod Shop**, a page of the game's shop, for `price` medals: from 0 to 10,000, and without one some 150 for a gun, 175 for a character, 100 for a knife or a pet and 50 for anything else. A match gives some 10 to 40 medals |
| `decoder` | it comes out of the **Mod Decoder**, sold in the Supply Depot, or a character out of the **Mod Character Decoder**, next to it. Half of its prizes are the things of the mods you have on, each one only once; the other half is a turn of the game's plain Decoder. Without mods that use it, the decoder isn't for sale |
| `both` | it's in the Mod Shop and it comes out of the decoder too |

```json
{
  "name": "My guns",
  "get": "shop",
  "weapons": [
    { "id": "myak", "name": "My AK", "carrier": "ak47", "viewModel": "models/v_myak.mdl", "price": 200 },
    { "id": "mygold", "name": "My golden AK", "carrier": "ak47", "viewModel": "models/v_mygold.mdl", "get": "decoder" }
  ]
}
```

At the first level of the file, `get` and `price` are for everything in the mod; in one thing, for that one. They work for `weapons`, `characters`, `accessories` and `pets`; the `paints` have [ways of their own](#how-the-player-gets-a-paint).

What somebody bought or won is theirs: with the mod off it goes, and turning it on again brings it back.

The player has the last word: **How I get it...** in the **Mods** window changes it for a mod, and **How I get their things...** for all of them at once: everything in the inventory, everything in the shop, everything in the decoder, or in both. In a room, everybody uses their own choice.

**A camera that moves with the weapon.** If the first-person model has a bone called `camera`, what it turns in each animation turns the player's view, as in MMod or MetaHook: a push back when it fires, a look at the magazine in a reload. Make it with no parent, looking the same way as the model, and still in the idle animation. Only its rotation counts, up to 60 degrees. It changes what is seen, never where the shots go, and each player can lower it or turn it off (launcher > More > **Crosshair and camera** > **Weapon**).

**The hands in first person.** Models made for Counter-Strike 1.6 bring arms of their own, always the same ones. The launcher takes them out and puts the game's hands on the same bones, so the weapon is held by whoever carries it: a man or a woman, with their gloves, their tattoo, or the hands of a mod's character. They follow every animation of your model. To keep the arms your model has, write `"hands": "own"` in the weapon, or choose **Hands** > **The ones of the model** in **Edit details**. A model also keeps its arms when the launcher can't tell them apart (robot arms, claws, a hand with three fingers): the launcher's log says so. This is for weapons and paints with a `viewModel` of the mod's own.

### Pictures

The launcher takes them of your model when the mod has none, so a new weapon or character looks like itself everywhere. To choose how they look, open the mod with **Edit details**, choose the weapon, character, accessory or pet and press **Take pictures...** The model is in front of the camera: drag it to turn it, move it with the right button, change its size with the wheel. There's a tab for each picture, and it shows how it will look in the game. For a character you also choose the pose, the weapon in its hands and what's behind it. **Take this picture** saves the one you see and **Take them all** the rest too, in the mod's `icons` folder.

A picture made with any other program works the same. These are the settings, in `mod.json`:

| Setting | Of | Where it's seen | Size |
| --- | --- | --- | --- |
| `"icon"` | everything | the inventory, the shop and the buy menu | 235 x 81 (62 x 81 for a grenade or a pet that shoots) |
| `"hudIcon"` | weapons | the match, in the list of the weapons you carry | 170 x 45 |
| `"killIcon"` | weapons | the match, between two names when it kills | 48 x 16 |
| `"classPicture"` | characters | the menu that chooses the class in a match | 256 x 196 |
| `"portrait"` | characters | the match, next to your health | 99 x 116 |

- A bigger picture with the same shape is best: the launcher makes it smaller.
- `hudIcon` and `killIcon` need a transparent background (`.png`), or a plain one. The game draws them in one colour, so the launcher takes the colours out and adds the lit version of the weapon in hand.
- **The hands aren't in a weapon's pictures.** The launcher tells them apart by the bones of the fingers and the names of the textures. If a model still shows some, double-click them in **Take pictures...**, or choose what's seen in **Its parts...**; with **Without hands** off, they are in the picture. What you take off is written down as `"pictureHide": ["glove.bmp", "skin.bmp#2"]` (a texture of the model, or one piece of it), and the pictures the launcher takes by itself follow it too. `[]` shows everything. It changes only the pictures.
- `"hudText"`: the word under the weapon in the match, up to 17 letters. Without it, PRIMARY, SECONDARY, MELEE or GRENADE.
- In somebody else's match, other players see the pictures of the weapons whose `playerModel` is the mod's own.

An accessory that uses one of the game's own costume models is put on by the game itself, where the game wears it. `"native": false` places it with `offset` instead.

An item's number comes from its `id`, so keep the `id` when you update the mod. Every id ends in `_m` and every name in `(Mod)` in the game, so nobody takes a mod's M4A1 for the game's: what's missing is added by itself, and you can leave it out when you type an id. With the mod off, its items leave the inventory; they come back with it.

## In a match

| In the chat | |
|---|---|
| `/mods` | a menu with everything, whatever you have on in the inventory |
| `/guns`, `/gun <id>` | guns and grenades |
| `/looks`, `/look <id>` | characters, accessories and pets; choosing one again takes it off |

In the console, `cw_list` shows everything and whether it's on this map, and `cw_give <id>` gives it to you at once.

`mod.json` is read again at each map, so change a number, load a map and try it. New models or sounds are taken when you press Play. What's wrong in a mod is written to `Bin\botassist.log`.

Everyone in the room needs the same mod to see its models.

## Guns

A custom gun is a weapon of its own, with its name, models, sounds and numbers. The game only knows how to fire weapons of its own kinds, so each works like one of the classic ones, its **carrier**: it has its ammunition, its price and its way of firing. The carrier stays as it is: an AK-47 is still an AK-47, for you and for everyone else. Drop your gun and it's still your gun for whoever picks it up.

```json
{
  "name": "My mod",
  "weapons": [
    {
      "id": "myak_m",                                // unique, lower case
      "name": "My AK",
      "carrier": "ak47",
      "viewModel": "models/mods/myak/v_myak.mdl",  // first person
      "playerModel": "models/mods/myak/p_myak.mdl",// third person (optional: made from the first)
      "worldModel": "models/mods/myak/w_myak.mdl", // on the ground (optional: the same)
      "hold": "mp5",                               // how soldiers hold it (optional: like the carrier), see below
      "fireSounds": ["weapons/mods/myak/fire.wav"],// one at random; inside "sound\"
      "silencedSounds": [],                        // usp and m4a1 with the silencer on
      "maps": ["de_dust2", "zm_*"],                // optional: only on these maps
      "gun": {
        "damage": 1.2,        // times the carrier's
        "zombieDamage": 1.5,  // and times this against zombies
        "balancedDamage": 1.2,// instead of zombieDamage, in rooms with the weapon balance on (see Damage to zombies)
        "rate": 1.1,          // shots a second, times the carrier's
        "recoil": 0.8,        // the kick, times the carrier's
        "magazine": 40,       // bullets (0: the carrier's)
        "magazines": 5        // how many more of them it's carried with (without it: the carrier's ammunition)
      },
      "script": []
    }
  ]
}
```

`hold` is one of the game's ways of holding a weapon: `rifle`, `carbine`, `ak47`, `mp5`, `shotgun`, `onehanded`, `dualpistols`, `m249`, `m134`, `sfmg`, `chainsaw`, `at4`, `rpg7`, `pianogun`, `violingun`, `slingshot`, `grenade`, `dragontail`, `knife`, `katana`, `katanad`, `skullaxe` or `tomahawk`. Use it when the weapon looks nothing like its carrier: an MP5 that works like an M4A1 is held like an MP5. It works for melee weapons too.

Carriers: `glock18 usp p228 deagle fiveseven elite`, `m3 xm1014`, `tmp mac10 p90 mp5 ump45`, `famas galil ak47 m4a1 aug sg552`, `scout awp sg550 g3sg1`, `m249`, `hegrenade` and `knife` (see Knives).

**The game's special weapons**: the carrier can also be any other pistol, shotgun, submachine gun, rifle, machine gun or launcher of the game, by its name in the game's Item.csv: `"carrier": "janus7"`, `"thanatos11"`, `"balrog7"`... Yours then does everything that weapon does (its second form, its charged shot...) with your models, name, damage and magazine:

```json
{ "id": "myjanus", "name": "My Janus", "carrier": "janus7", "viewModel": "models/v_myjanus.mdl", "gun": { "damage": 1.2 } }
```

- The view model needs the animations of that weapon, in the same order. The easy way: in the launcher, Mods > The game's models, save its `v_` model and edit that one.
- `"shot"` is for the classic carriers only: here the left button is the game's. An `"altShot"` works on all of them and takes the place of whatever the weapon does with the right button.
- `"damage"` is for its bullets. What flies by itself (rockets, blades) keeps the game's damage.
- `"fireSounds"` takes the place of its ordinary shot. The sounds of its other forms stay.
- In the mod editor, "Works like (carrier)" lists them all by name, after the classic ones.

**The game's melee weapons and grenades** can be carriers too: `"carrier": "balrog9"`, `"thanatos9"`, `"dragonsword"`, `"stickybomb"`, `"holybomb"`... Yours does what that one does, with your models and name.

- A melee weapon also takes `"gun": { "damage", "zombieDamage", "balancedDamage" }`, `"script"` (`hit`, `kill` and `draw`) and an `"altShot"`: a hammer that throws something with the right button. Without `"rounds"` that never runs out.
- What a grenade does when it goes off is the game's. For a blast of your own use `"hegrenade"` with a `"shot"`.
- To write the attacks yourself (damage, reach, timing), use `"knife"` instead: see Knives.

Without a "shot", the game plays the carrier's animations by their number, so the view model needs them in the same order as the carrier's. Models made for Counter-Strike 1.6 have it.

## Shots

With `"shot"` a gun fires something of your own instead of bullets, on the left button. `"altShot"` is the same on the right button. With only an `"altShot"`, the gun keeps its bullets: a rifle with a grenade launcher.

A gun with a `"shot"` can use any view model: its animations are found by name (`idle`, `draw`, `shoot...`, `reload`). When yours have other names, write them: `"idle"`, `"draw"` and `"reload"` in the weapon, `"animations": ["fire1", "fire2"]` in the shot. `"gun"` then uses only `"magazine"`, `"damage"`, `"zombieDamage"`, `"balancedDamage"` and `"reloadTime"` (seconds; 0: what the animation lasts).

**All types**

| Setting | |
|---|---|
| `type` | `projectile`, `beam`, `flame`, `burst` or `slash` |
| `damage` | of each hit, or of the blast |
| `zombieDamage`, `balancedDamage` | optional: see Damage to zombies |
| `rate` | seconds between shots |
| `automatic` | `false`: one shot for each click |
| `ammo` | bullets of the magazine each shot takes |
| `rounds` | only in `altShot`: how many it carries apart from the magazine, which then isn't used. Full again in each life and round, and when ammunition is bought |
| `maxRounds` | only in `altShot`: the most it can carry, when the next two add some. Without it, `rounds` |
| `roundEvery` | only in `altShot`: seconds until there's one more, with the weapon in hand |
| `ammoName`, `ammoIcon` | only in `altShot`: what its rounds are called, and their picture (see Ammunition on the screen) |
| `count`, `spread` | how many at once (up to 16), and how many degrees they open |
| `kick` | how much the view jumps |
| `sounds` | one at random |
| `burn` | `{ "damage": 5, "seconds": 3 }`: twice a second |
| `slow` | `{ "speed": 120, "seconds": 2 }` |
| `push`, `up` | pushes enemies away, and up |
| `color` | `[red, green, blue]`, of the beam or the trail |

**Ammunition on the screen**

An `altShot` with `rounds` has its own number and icon on the game's HUD, over the bullets:

```json
"gun": { "magazine": 30, "ammoIcon": "icons/bullets.png" },
"altShot": { "type": "projectile", "damage": 150, "radius": 170,
  "rounds": 3, "maxRounds": 6, "roundEvery": 20, "ammoName": "40mm grenades", "ammoIcon": "icons/40mm.png" },
"script": [ { "on": "kill", "do": [ { "action": "rounds", "amount": 1 } ] } ]
```

- `ammoIcon` is a .png, .jpg, .bmp or .tga in the mod's folder: a square with a transparent or black background. The launcher makes the game's file from it, 24 pixels wide: simple, bright shapes look best. The HUD tints it with its own colour.
- In `"gun"` it's the icon of the gun's own bullets. Without one, the carrier's stays.
- The number and the icons show on the PC that hosts the match. Other players read the rounds left in the centre of the screen.

**`projectile`**: rockets, launched and thrown grenades, plasma balls, mines

| Setting | |
|---|---|
| `model` | a `.mdl`, or a `.spr` sprite that glows |
| `scale`, `spin`, `trail` | its size; how fast it turns; `true`: a line behind it |
| `speed`, `lift` | units a second forward, and up |
| `gravity` | 0 flies straight, 1 falls like a thing thrown |
| `bounce` | 0 goes off when it touches something, 0.5 bounces with half its speed |
| `fuse` | seconds until it goes off |
| `radius` | of the blast; 0: it only hurts what it hits |
| `explosion` | the size of the fireball; 0: none |
| `explosionSprite`, `explosionSize` | a `.spr` of yours seen where it goes off, and its size (10: as wide as 256 units; without it, by the `radius`). With `"explosion": 0` it takes the fireball's place |
| `rain` | instead of leaving the gun, they fall from above around you, this far at most: a bombardment, with a `count` |
| `homing` | follows enemies: 3 a little, 10 a lot |
| `stick`, `proximity` | `true`: it stays where it lands; and it goes off with an enemy this near: a mine |
| `split` | another projectile, with a `count`: what it bursts into (and those can have a `split` too) |
| `explodeSounds`, `bounceSounds` | heard where it goes off (a `beam` or a `burst` with a `radius` too), and each time it bounces |

**`beam`**: lasers and pellets, at once and straight

| Setting | |
|---|---|
| `range` | how far: up to 8192, what a beam reaches when it isn't given (as the game's bullets). A flame, 350 |
| `pierce` | how many enemies it goes through |
| `visible` | `false`: not seen, for the pellets of a shotgun |
| `radius` | more than 0: a blast where it ends |

**`flame`**: a flamethrower. `range` is its length and `spread` half its width in degrees. Its fire is the one of the game's flamethrower, always the same length; with a `model` (a `.spr`) it's puffs of that sprite, as long as `range`. For a gun with two barrels, `muzzle` says which one your fire comes from: 1 (the first point of `viewModel`'s attachments) to 4. `sounds` goes on while it burns and `endSounds` is for when it goes out.

**`slash`**: a knife's blow, for a pistol or a shotgun with a bayonet. It cuts everyone within `range` (70, up to 300) and `spread` degrees to each side (30), and takes no bullets unless `ammo` says so. `hitSounds` and `wallSounds` are heard when it meets somebody or a wall; without them, and without `sounds`, the knife's.

```json
"altShot": { "type": "slash", "damage": 65, "zombieDamage": 400, "range": 80, "rate": 0.9, "push": 150, "animations": ["stab"] }
```

**`burst`**: a blast around whoever fires, within `radius`. Its `split` leaves from there.

### More than a shot

A gun can have a third one, `"special"`, fired with the reload key, or with `"button": "both"` by holding the two buttons. It spends the `rounds` of the `altShot` (or its own, if the `altShot` has none), and each shot takes as many as its `cost`. When there aren't enough, the key only reloads.

| Setting of any shot | |
|---|---|
| `self` | what it does to whoever fires: `invincible` (seconds), `hide` (seconds almost unseen), `dash` (a leap where you aim: its speed), `speed` for `seconds`, `ammo` (bullets back into the magazine), `rage` (seconds of faster fire, with `rate` and `recoil` as in `"gun"`; only for guns that fire the game's bullets) |
| `healAllies` | health for you and your side within its blast; `safeAllies`: seconds in which nothing hurts them |
| `cost` | how many `rounds` it takes |

| Setting of a `projectile` | |
|---|---|
| `guard` | a guardian: it goes around you for `fuse` seconds and attacks whoever comes within `radius`, once each so many seconds. `count`: how many. With one alone it's your model that has to go around |
| `stay` | `true`: the guardian stays where you called it |
| `through` | `true`: it goes through everyone, and hits each one once, within `radius` |
| `rainSeconds`, `rainEvery`, `rainGrow` | a `rain` that goes on: how long, how often, and how much stronger each second (0.1: 10 %). Called again it lasts longer and stays as strong |
| `sequence` | the number of its model's animation |

```json
"altShot": { "type": "projectile", "guard": 0.5, "count": 3, "fuse": 10, "radius": 300, "model": "models/w_hegrenade.mdl", "damage": 20,
             "rounds": 2, "roundEvery": 15 },
"special": { "type": "burst", "damage": 60, "radius": 200, "push": 500, "cost": 2, "self": { "invincible": 1 } }
```

In `"gun"`, `refill` gives a bullet back each so many seconds, with no reload (for guns with a `"shot"`), and for a thrown grenade `recharge` brings another one after so many seconds, up to `carry`.

**More on what is seen and when** (`custom_effects.inl`):

- `"wait": 0.4` in a shot: it leaves that long after the button, when the animation gets there. `"after": [ { "animation": "shootB_end", "at": 1.5 } ]`: animations that follow it.
- `"start": { "animation": "aim_start", "seconds": 0.8, "sounds": [] }` and `"endAnimation"`: for a button that is held, what is seen before the first shot and after the last.
- `"ground": true` with a projectile: its model lies on the ground instead of flying (a trap, a meteor whose model has the fall in it). It goes off after `"delay"` seconds and is still seen until its `"fuse"`. In a `"split"` it appears where the first one hit. `"low": true`: it goes along the ground.
- `"hitSprite"` and `"hitSize"`: a sprite on each one it hurts, and on the walls a `beam` hits. A `beam` with `"visible": false` is a bullet and leaves a hole there too: `"marks": false` takes it away, `true` gives it to any beam without a `radius`.
- `"explosionModel": "models/mods/claw.mdl"`, with `"explosionModelSeconds"` (1) and `"explosionModelScale"` (1): a model with its animation where the shot goes off, on the floor if there is one near. For more than a sprite can show.
- `"slow"` takes an `"icon"`, a sprite over the head of whoever is slowed.
- With `"rain"`: `"rainWait"` seconds before the first falls, and `"rainModel"` (with `"rainModelScale"`), a model on the ground around the player while it lasts.
- `"again": { "seconds": 3, "cost": 25 }`: for that long after it, the next `altShot` or `special` costs only that.
- If both the `altShot` and the `special` have `rounds`, each spends its own.
- `"aura"` in the weapon: a shot of type `burst` that hurts everyone within its `radius` every `rate` seconds while the weapon is in hand, with its `model` on the ground around the player.
- `"gun"`: `speed` (the player's with it in hand; pistols and the M249), `drawTime` (seconds until its first shot), and for a grenade `killRecharge` (seconds less until the next with each kill).
- `"gauges"`: up to six by the crosshair, seen by whoever hosts the match. `of`: `rounds`, `special`, `time` (what's left of `again`), `left` or `right` (how near a script's shot with `every` is), `bullets`, `next` (a grenade with `recharge`: how near the next one is, which is a number beside your grenades too) or, for a melee weapon, `power` and `special`. `style`: `bar`, `bar2` (a thin one under it), `arc`, `strokeLeft` or `strokeRight`. `lights`: a body part of the `viewModel` with two shapes, the second shown once the bar is at `from` (0 to 1) or more, for a weapon that looks charged.

```json
"aura": { "type": "burst", "model": "models/ring.mdl", "radius": 200, "rate": 0.5, "damage": 5, "zombieDamage": 200 },
"gauges": [ { "of": "rounds", "style": "bar", "color": [255, 214, 60] }, { "of": "time", "style": "bar2", "color": [60, 150, 255] } ]
```

In the script, a rule can have `"zoom": true` (only looking through the scope; `false`: only without it) and `"healthAbove": 30` (only with more than that part of the health). The action `damage` takes `"to": 500` for exactly that damage, with `"head": 4` for four times as much in the head; `hurt` takes `amount` or `percent` of the health of whoever fires, who never dies of it; `burst` makes its `"shot"` go off at whoever was hit.

A knife's attacks take `"effects"`, the models of the light of each cut (one for each stage of its `power`), seen for `"effectSeconds"`, and `"anglePower"`, how much wider each stage makes `"angle"`. `"barrier": { "percent": 50, "below": 50, "every": 90 }` (knives and guns): with less than half of the health, points of its own, half of the health, that are hurt first; once a life in the zombie modes and every 90 seconds in the scenarios.

**By mode.** `"scenarioDamage"`, in `"gun"` or in a shot, takes the place of `zombieDamage` in the scenarios. What isn't alive (barricades, crates) takes the damage of the mode, whoever is in it, as from the game's own weapons. `"mode": "zombie"` (or `"normal"`, `"scenario"`, or a list of them) in an `altShot`, a `special` or a rule of the script: only there. A shot's damage is multiplied by the `"gun"`'s `damage` and `zombieDamage`; with `"exact": true` it isn't.

`"magazines": 5` in `"gun"`: how many magazines of it are carried besides the one in the gun, more or fewer than its carrier's. `"reserve": 400` says the same in bullets. For the guns on a classic weapon of the list above, the M249 (200 bullets by itself) and the AK-47 Paladin; the game's other special weapons keep theirs. `"free": true` in `self`: what slowed them down is over. `"price": 5900` in `"gun"`: what it costs in a match (without it, as much as the weapon it's on); not for melee weapons. `"endlessInScenario": true` in `"gun"`: the ammunition carried doesn't run out in the scenario modes. `"chargesAway": true` beside `roundEvery`: it also charges with another weapon in hand. `"mode"` in a `split`: only there are its pieces launched.

**Sprites with their own transparency.** The game adds the light of explosions and flames to what is behind, and black is nothing. A sprite made with a real alpha channel, with its colour whole up to the edges, looks like a solid blob that way. List it in `"alphaSprites": ["sprites/mods/smoke.spr"]`, beside `"weapons"`, and it is blended by its alpha.

**Through the scope.** On the AK-47 Paladin (`"carrier": "buffak"`), `"scopeShot"` is what the gun fires through its scope instead of the Paladin's blue ball: a shot of type `beam` (it hits at once) or `burst`. The script's rules see its hits as a bullet's, with `"zoom": true`. `"healthAbove": 30` in it: with 30 % of the health or less it doesn't fire. `"fireSounds"` and `"scopeSounds"`: what is heard without and with the scope.

```json
"scopeShot": { "type": "beam", "damage": 56, "exact": true, "range": 8192, "healthAbove": 30, "color": [255, 16, 16], "width": 16, "lineSeconds": 0.2 },
"scopeSounds": ["weapons/mine_laser.wav"]
```

- `"width"` in a `beam`: how wide its line is, in tenths of a unit, with a brighter one inside, seen for `"lineSeconds"`.
- `"counter": false` in an `altShot` or a `special`: its `rounds` aren't shown as a second ammunition, for a gauge that isn't ammunition. `"fullSounds"`: when it's full.
- In `self`, beside `rage`: `"zoomRate"`, the pace through the scope; `"keepWhenAway": 0.5`, the rage ends when the gun is put away, and half of what was left of it goes back to the gauge. `"endSounds"` in the `special`: when the rage is over.
- `burn`, in a shot or in the script, takes `"percent"` (of all the victim's health, each second in a shot and each `every` in the script) and `"blood": true`.
- A rule with `"head": true`: only what hits the head (`false`: only the rest).
- `"reserve"` also works on this carrier, which takes 270.

**How it goes in a match.** Each 15 seconds in which you fire a mod's weapon, `botassist.log` says what it did: the time between shots, the damage to people and zombies, in the head apart, and your health and ammunition. Search for `weapon test:`.

**Numbers of the carrier's own.** On one of the game's special weapons, `"gun": { "settings": { "0x620": 14 } }` changes, for the mod's weapon only, a number of the carrier's own table, by its place there (the Pulse Reactor's: `0x620` the metres its right button reaches, `0xa80` its blast's, `0xa48` the special rounds that costs). It works for the attacks written in `<weapon>_fixes.inl`, where the places are. For a grenade, `"start"`: how many you get with it. `"noSkills"` in `slow` can be seconds of its own. A knife's attacks take `scenarioDamage` too.

**More rules.** `"aimed": true`: only whoever is in the middle of the screen (`false`: only the others). `"rage": true`: only while a `special`'s `rage` lasts. `"stage": 2`: only with the scope charged that much, 0 to 3, on the `buffawp`. More actions: `push` with `"up"` throws the victim; `kick` moves the camera, `"up": [8, 10], "side": [-3, 2]` (the least and the most); `line` draws the shot (`color`, `width`, `seconds`). `burst` in a `shoot` rule goes off where the shot ends; with `"around": true` in its shot, not on the one that was hit. `"slow"`, in a shot or as an action, takes `"noAttack": true`; in a shot, `"noSkills": true` too (zombies can't use their skills).

`"speed"`, `"drawTime"` and `"reloadTime"` in `"gun"` also work on the game's special weapons.

`"crosshair": true` in `"gun"` gives a sniper rifle a crosshair while its scope is off (the game shows none with any of them).

**Knives** can have a `"special"` too, with the reload key and its own `rounds`, and a `"power"` that grows with the hits of the left button and is spent by the right one: `{ "hits": 5, "stages": 2, "seconds": 4, "damage": 1.25 }` is 25 % more damage each five hits, twice, and a stage less after 4 seconds without hitting. `"air": 0.5` makes a cut that reaches nobody count too, as half a hit. Held down, the reload key fires the `"special"` again as soon as its `rate` and its `rounds` allow; `"automatic": false` makes it one a press.

**Grenades**: with `"carrier": "hegrenade"`, the throw is the game's and `"shot"` (a `projectile`) is what flies. Its `speed` and `lift` aren't used, since the arm throws it. If its view model has an animation called `hold`, it's played over and over while the button is down, and `"start": { "sounds": ["weapons/my_hold.wav"], "seconds": 2.3 }` in the `"shot"` is the sound that goes on meanwhile (`seconds`: how long the sound is). A cluster grenade:

```json
{
  "id": "cluster_m", "name": "Cluster Grenade", "carrier": "hegrenade",
  "viewModel": "models/v_hegrenade.mdl",
  "shot": {
    "type": "projectile", "model": "models/w_hegrenade.mdl", "damage": 80, "radius": 150,
    "gravity": 0.8, "bounce": 0.45, "fuse": 1.6,
    "split": { "count": 6, "model": "models/w_hegrenade.mdl", "scale": 0.6, "damage": 60, "radius": 120,
               "speed": 420, "gravity": 0.9, "bounce": 0.4, "fuse": 1.2 }
  }
}
```

For a banana bomb, make `split` as strong as the grenade itself, with a lot of `bounce`.

A grenade that isn't thrown, like the Blackwater: with `"gun": { "held": true, "magazine": 4, "refill": 8 }` it's carried in the grenades' place and fires from the hand. It can have a `"shot"`, an `"altShot"` and a `"special"` of any type, as a gun, and `magazine` and `refill` are its rounds. Another grenade can be bought in its place, and it doesn't fall to the ground when its owner dies.

## Damage to zombies

All of this is optional. With nothing written, a weapon does to zombies the same `damage` as to people.

| Setting | In a `"shot"` | In `"gun"` |
|---|---|---|
| `zombieDamage` | the damage of each hit to zombies and monsters, instead of `damage` | multiplies the damage to them |
| `balancedDamage` | the same, in rooms with the **weapon balance** option on | the same, instead of `zombieDamage` |

The weapon balance is an option of the zombie modes' rooms that evens out the damage of the weapons of each kind. Without a `balancedDamage` it decides for your weapon too: it's evened out as a weapon of its own, with everything it does (both buttons, the special one, its aura, its script), first by what its carrier does and what your numbers say, and then by the damage it's seen to do in matches. What's thrown is left as it is, like the game's grenades. With one, that is your weapon's damage. In both cases enemies with a lot of health take more from it, as from every weapon with that option on.

```json
"shot": { "type": "projectile", "damage": 320, "zombieDamage": 1500, "balancedDamage": 2200 }
```

## Scripts

A gun's `"script"` is a list of rules: **when** something happens, if the conditions are met, **do** these actions.

```json
"script": [
  { "on": "hit", "target": "zombie", "chance": 20,
    "do": [ { "action": "burn", "amount": 15, "every": 0.5, "seconds": 4 } ] },
  { "on": "kill", "cooldown": 5,
    "do": [ { "action": "heal", "amount": 25, "max": 150 }, { "action": "message", "text": "+25 health" } ] },
  { "on": "shoot", "every": 10,
    "do": [ { "action": "explode", "amount": 80, "radius": 120 } ] },
  { "on": "hit", "clipBelow": 5, "do": [ { "action": "damage", "amount": 2 } ] }
]
```

| When (`on`) | |
|---|---|
| `shoot` | each shot |
| `hit` | each hit on a player or monster |
| `kill` | |
| `reload`, `draw` | when it's done |

| Condition (optional) | |
|---|---|
| `target` | `zombie` or `human` (with `hit` and `kill`) |
| `chance` | from 0 to 100 |
| `every` | only each so many times |
| `cooldown` | seconds before it can happen again |
| `clipBelow` | only with fewer bullets than this in the magazine |
| `button` | only the shots of `left`, `right` or `special` (with `shoot` and `hit`) |

| Action | |
|---|---|
| `damage` | this hit's damage times `amount` (only with `hit`) |
| `explode` | a blast of `amount` damage within `radius`, at the victim or where you aim |
| `burn` | `amount` each `every` seconds, for `seconds` |
| `slow` | the victim's speed is `amount` for `seconds` |
| `push` | the victim goes back (a negative `amount` brings them closer) |
| `heal`, `armor` | `amount`, up to `max`. `heal` also takes a `percent` of all your health, and `allies`: your side within so many units heals too |
| `fire` | another `shot`, written as any other, for free |
| `ammo` | `amount` bullets into the magazine, as many as fit |
| `rounds` | `amount` more rounds of the `altShot`'s own, up to its `maxRounds` |
| `speed` | your speed is `amount` for `seconds` |
| `sound` | `file`: one or more sounds |
| `message` | `text`, on your screen |

Up to 32 rules, with 8 actions each. They're settings and not code: a mod can't run programs.

## Characters

```json
"characters": [
  { "id": "myhero_m", "name": "My Hero", "model": "models/player/myhero/myhero.mdl" }
]
```

A player model with Counter-Strike 1.6's 111 animations. It has to be at `models/player/<name>/<name>.mdl`, the only place where the game looks. Only the looks change: health and speed stay the same, and zombies look like zombies.

**Without those 111 animations** the launcher makes them too: it takes the ones of the game's character it plays as and turns them to your model's bones, as long as they have the usual names (`Bip01 Head`, `Bip01 L Hand`...). So the model of a monster or of another game's soldier will do.

**One of the game's own models** needs no file at all. `"from"` says which one, `"fromHide"` the textures of the parts to leave out (the weapon an enemy has stuck to its hands), and `"fromScale"` how many times as big it is. `"model"` is then only the name it gets:

```json
{ "id": "rifleman", "name": "Rifleman", "model": "models/player/myrifleman/myrifleman.mdl", "from": "models/monster/bot_light.mdl", "fromHide": ["m-14 [p_model]"] }
```

The project's own soldiers of Human Scenario, Battle Rush and Metal Arena (**Official Expansion** in the **Mods** window; everybody has Battle Rush's; the other two kinds come out of the Mod Character Decoder, and Metal Arena's are also sold in the Mod Shop) are made like that: `mods/revived_characters/mod.json` has the thirteen.

The launcher makes the rest from that file: the model the inventory and the shop show, and the poses for this game's own weapons (katanas, the AT4, the slingshot, the ball...) and the emotions, taken from the game's character it plays as. For that its bones need the usual names (`Bip01 Head`, `Bip01 L Hand`...), as Counter-Strike 1.6's skins have. If you made those poses yourself, put your `myhero1.seq`, `myhero2.seq`... beside the model and yours are used. They have to hold this game's poses in this game's order (the server asks for them by number): a set from another version of the game has more or fewer, so the launcher sees it, says so in its log and makes them again from this game's.

**An ability:** `"class"` says which of the game's characters it plays as, and it has that one's ability where the game gives it. `"class": "buffclass19s4ct"` is Cyborg with your looks. In **Edit details** it's **Plays as**, a list with their names, the ones with an ability first. The class sets the team too. Without it, the character is an ordinary soldier.

`"hands": "female"` puts it on a class with a woman's hands.

**Its hands in first person** are made from its model: the launcher takes the sleeves, the gloves and the skin it has there and paints the game's hands with them, for every weapon. You don't have to do anything. To see them, open **3D view** and choose **Its hands in first person**. To paint them yourself, use `"handTexture"`:

```json
{ "id": "myhero_m", "name": "My Hero", "model": "models/player/myhero/myhero.mdl", "handTexture": "hands.png" }
```

It's one picture (`.png`, `.jpg`, `.bmp` or `.tga`, 512 x 512 is best) painted over the game's own hands. To start from something, open the mod with **Edit details**, choose the character and press **Save the ones of its model, to retouch...** or **Save the game's, to paint over...** `"handTexture": "none"` leaves the game's gloves. The game's weapons have the pieces of the glove laid out in several ways: the launcher makes the others from yours. It's a man's or a woman's picture, by `hands`. They go over the tattoo you wear, which is painted on the same hands. Weapons of mods have them too, except those with `"hands": "own"`. Whoever watches through your eyes sees them too, if they have the mod.

Bots choose it as they choose the game's characters: it's one more of the list of its team, with the same chance as the others. `"bots": false` keeps them off it. Accessories and pets have `"bots"` as a number: how many bots of each hundred wear it, of both teams. The room's option for the bots' accessories turns those off.

### Its team

`"team"` is `"ct"` or `"t"`, whoever it plays as. With a `class` of the other team, the character goes on an ordinary soldier of the team you say and keeps the ability of that `class`.

### Its ability

```json
"ability": "shield", "abilityCooldown": 40, "abilitySeconds": 12
```

`"ability"` gives it any of the game's abilities, without playing as anyone. They work in the modes where the game has them, bots with the character use them too, and each keeps what the game does with it.

| `ability` | |
| --- | --- |
| `heal`, `armor` | health or armor back |
| `damage`, `speed` | more of it for a while |
| `ammo` | the magazine doesn't run out |
| `shield` | extra armor around you |
| `explosion` | a blast around you |
| `anthem` | heals you, and more damage for who is near |
| `invincible` | nothing hurts for a while |
| `buffclass21s3ct`... | the one of that character of the game's: any from `buffclass19s1tr` to `buffclass26s2ct`. **Edit details** has the list with their names |
| `none` | none at all |

`"abilityCooldown"` is the seconds until it can be used again and `"abilitySeconds"` those it lasts; without them, the game's (40 to 80, and 5 to 15).

`"abilityShot"` is what it does besides, when it's used: a `"shot"` as the ones of the mods' weapons (see **Shots**), from the character. This one throws four rockets that look for the enemy, and gives more damage for 8 seconds:

```json
"ability": "damage", "abilityCooldown": 55, "abilitySeconds": 8,
"abilityShot": { "type": "projectile", "model": "models/rpgrocket.mdl", "count": 4, "spread": 9, "speed": 1100, "homing": 5, "damage": 65, "radius": 150 }
```

With `"type": "burst"` it happens around the character: `"push"`, `"slow"`, `"healAllies"`, or only its `"self"` (`"hide"`, `"dash"`, `"speed"`, `"invincible"`) with `"damage": 0`. Without `"ability"`, it goes with `damage`.

It's what the character starts with: whoever has it can choose another active skill for it in the inventory's **Class Awakening**, like for any
character of the game's.

### Its levels in the scenario modes

In Zombie Scenario and the modes like it, health, damage, speed, armor and ammunition go up by levels as you play, each up to the most your character has (15 to 26 in the game's). Yours:

```json
"scenario": { "health": 25, "damage": [3, 28], "speed": 20, "armor": 18, "ammo": 22 }
```

One number is the most it gets to; two, the level it starts with and the most. From 1 to 30. What you leave out is its class's.

### Its voice

`"voices"` are its own sounds, one or as many as you want for each moment (in any order, and all of them before one is heard again). They're `.wav`, inside `sound/`, 16 bits or 8, mono, up to 44,100 Hz:

```json
"voices": {
  "followme": "mods/mine/follow.wav",
  "go": ["mods/mine/go1.wav", "mods/mine/go2.wav"],
  "roundstart": "mods/mine/hello.wav",
  "hurt": ["mods/mine/ouch1.wav", "mods/mine/ouch2.wav"],
  "death": "mods/mine/die.wav",
  "kill": "mods/mine/gotcha.wav", "killChance": 30
},
"voicesOf": "buffclass21s1ct"
```

| When | Names |
| --- | --- |
| In the match | `spawn`, `roundstart`, `win`, `lose`, `hurt`, `hurthead`, `death`, `kill`, `multikill`, `killzombie`, `headshot`, `knifekill`, `revenge`, `ability`, `sprint`, `sprintend`, `deadlyshot`, `infected`, `grenade` |
| Radio, orders | `go`, `followme`, `coverme`, `takepoint`, `holdposition`, `regroup`, `takingfire`, `fallback`, `sticktogether`, `getinposition`, `stormthefront`, `reportin`, `asite`, `bsite` |
| Radio, answers | `affirmative`, `negative`, `enemyspotted`, `enemydown`, `backup`, `sectorclear`, `inposition`, `reportingin`, `getout`, `niceshot`, `thanks`, `help` |

- What you leave out sounds as whoever it plays as; `"voicesOf"` chooses someone else: `"man"`, `"woman"` or one of the game's characters.
- `hurt` is for hits in the body with no armor left: the armor has its own sound in the game.
- `killChance`: of each 100 kills, how many it says something (40).
- `multikill` is for another kill within 6 seconds of the last one, and `killzombie` for the modes with zombies (half of the time, `kill` the other half). Without them, `kill`.
- Any other sentence of the game works by its own name, such as `"MRAD_EMOTION_..."`. They're in `sound/sentences.json`.
- Everybody with the mod hears them, bots included; anyone else hears an ordinary man or woman.

### Where it wears the game's accessories

The game's hats, bags and masks go where its own characters have them. On a taller head or a wider back they float or sink, so each character can say where its own are:

```json
"places": {
  "head": { "move": [1, 0, 2.5], "turn": [5, 0, 0], "scale": 1.15 },
  "back": { "bone": "Bip01 Spine2", "move": [-2, 0, 1] },
  "arm": { "scale": 0.9 }
}
```

- `head`, `face` (as `head` if it isn't there), `back`, `hips` and `arm`. A number from 0 to 24 is one of the game's 25 places, for a single kind of accessory.
- `move`: units forward, to the right and up. `turn`: degrees leaning back, leaning to the right and turned to the left. `scale`: its size. `bone`: another of your model's bones to hang from.

**The easy way:** open the mod with **Edit details**, choose the character and press **Place them in the 3D view...** It's worn by your model in the 3D view: choose the place, the accessory to try and the bone, and move it until it fits. Pets walk by themselves, so they have no place.

## Accessories

```json
"accessories": [
  { "id": "myhat_m", "name": "My Hat", "place": "head", "model": "models/mods/myhat.mdl" },
  { "id": "mywings_m", "name": "My Wings", "place": "back", "model": "models/mods/mywings.mdl", "offset": [-8, 0, 10], "yaw": 0, "scale": 1 }
]
```

`place` is `head`, `back` or `body`, one of each at a time. A model made on the player's bones (`Bip01 Head`...) moves with them by itself. Any other is placed with `offset` (forward, right and up from the player's middle, in units; the head is about 12 to 28 up) and `yaw` (degrees), and turns with the player. You don't see your own, since it would be in front of your eyes: `/looks`, option 7, shows it.

## Pets

```json
"pets": [
  { "id": "mydog_m", "name": "My Dog", "model": "models/mods/mydog.mdl", "speed": 320, "distance": 70, "fly": false,
    "idle": "idle", "walk": "run", "offset": [0, 0, 0], "yaw": 0, "scale": 1,
    "range": 500, "shot": { "type": "beam", "damage": 5, "rate": 1.5 } }
]
```

It follows its owner at `distance`, walking or with `"fly": true` next to their shoulder. `idle` and `walk` are its animations (without them, the ones with those names). A `"shot"`, like a gun's, is fired at the nearest enemy within `range`; without one, the pet is only company. The third number of `offset` lifts a model whose feet aren't at its origin.

## Zombies

Looks for the zombies people play in the zombie modes. Only the looks: health, speed and skills stay the class's. The quickest way is a picture painted over the game's own:

```json
"zombies": [
  { "id": "toxic_m", "name": "Toxic Zombie", "class": "normal", "texture": "normal_body.png", "handTexture": "normal_claws.png", "bots": 20 },
  { "id": "ghoul_m", "name": "Ghoul", "class": ["light", "psycho"], "model": "models/player/ghoul/ghoul.mdl", "hands": "models/v_ghoul_claws.mdl" }
]
```

- `class`: `normal`, `light`, `heavy`, `psycho`, `voodoo`, `deimos`, `ganymede`, `stamper`, `banshee`, `jiangshi`, `venomguard`, `venomsting`, `metatron` or `lilith`. One, several, or none for any of them (a look made for a class goes before one for any).
- `texture` and `handTexture`: pictures for its body and for its claws in first person. In the mod editor, **Save the game's, to paint over them...** gives you the two of the class you chose. Keep everything where it is in the picture, and the size too if you can.
- `model` and `hands`: models instead. `model` can be one of Counter-Strike 1.6 (of a player or of a zombie) or one the game has; its poses are put in the order the class needs, and for the ones it lacks the nearest of its own is used. With a `texture` too, the picture goes on that model.
- `bots`: how many AI players of each 100 wear it.

In a match, `/looks` in the chat shows them: one for each class can be on at the same time, and they're remembered.

## Enemies

Monsters and soldiers of your own for Zombie Scenario, Human Scenario and the modes that play like them. An enemy is made from one of the game's (`base`): it walks, attacks and finds its way as that one does, with your model, numbers, shots and explosion.

```json
"enemies": [
  { "id": "firebrute_m", "name": "Fire Brute", "base": "heavy_zombi_origin", "model": "models/mods/firebrute.mdl",
    "scale": 1.2, "glow": [255, 60, 0], "healthTimes": 3, "speed": 160,
    "shot": { "type": "projectile", "model": "sprites/flame_puff01.spr", "speed": 700, "damage": 15, "radius": 60 }, "shotEvery": 5,
    "explode": { "damage": 40, "radius": 150 },
    "appears": { "chance": 8, "most": 3, "replaces": ["heavy_zombi_origin", "heavy_zombi_host"] } }
]
```

There are two ways to meet it, and it can have both:

- **In the game's own maps**, with `appears`: some of the map's monsters are born as yours.
- **In your own map**: write its id under `appearance` in the map's [table of enemies](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/blob/main/mod/tools/hammer/MAPPING.md#65-the-enemies-zbs_zt_mapcsv), like any of the game's. Its health, damage, speed and the rest are then the table's.

| Setting | What it is |
| --- | --- |
| `base` | The game's monster it's made from: `zombi_origin`, `speed_zombi_origin`, `heavy_zombi_origin`, `zombiedog`, `bot_light`, `bot_heavy`... The launcher's editor has the whole list. The `bot_` ones are for Human Scenario. Without it, `zombi_origin` |
| `model` | Its model. Without one, the look of its `base` |
| `scale` | Its size, 1 is the model's. The body that gets hit grows with it |
| `hull` | `[width, height]` of that body, when the model's shape is another |
| `skin`, `body` | Which of the model's colours it has, 0 the first, when it has several. A list, `[0, 1]`: one of them by chance. `body`: which of its parts are seen |
| `glow` | A coloured glow around it: red, green, blue, 0 to 255 |
| `dieSound` | Its last cry, inside `sound/`: `"mods/mine/die.wav"`. Only for those made from a zombie |
| `animations` | Which of its model's animations it uses: `"idle"`, `"walk"`, `"run"`, `"attack"`, `"die"`, `"flinch"`, one name each. Several names, `"attack": ["attack1", "attack2"]`: one of them each time. Without it they are found by their names, in the game's zombies, in players and in most Half-Life monsters |
| `shot` | Something it fires at the nearest player it sees, like a gun's [shot](#shots). `shotEvery`: seconds between shots (3). `shotRange`: from how far (900). It moves as when it attacks; `shotDelay`: seconds after that until the shot leaves, for an arm that throws (0) |
| `explode` | It blows up when it dies: `damage` and `radius`, and anything else a projectile has when it bursts (`burn`, `slow`, `push`, `split`...) |

What `appears` has, and the numbers of one that comes that way:

| Setting | What it is |
| --- | --- |
| `appears.chance` | Of each 100 monsters it could come instead of, how many are it (10) |
| `appears.most` | The most of them alive at once. 0: no limit |
| `appears.replaces` | The monsters it can come instead of, by their names. Without it, the common ones. The bosses with a fight of their own always stay |
| `appears.maps` | Only on these maps: `["zs_dday", "zs_l*"]` |
| `appears.modes` | Only in these modes, by number: 15 Zombie Scenario, 17 Human Scenario. Without it, everywhere monsters like its `base` do |
| `health`, `damage`, `speed` | Its own numbers. In rounds where everybody gets stronger, `healthTimes`, `damageTimes` and `speedTimes` are better: times what the monster in its place has |
| `range`, `interval`, `armor`, `money` | How far its attack reaches, seconds between attacks, armor, money for killing it |

Two whole examples, with nothing but a `mod.json`, because their models and sounds are the game's own: [Metal Arena Minions](_Metal%20Arena%20Minions/mod.json) (robots in two colours, and Hector, who fires plasma) and [Snowmen](_Snowmen/mod.json) (they throw snowballs that slow you down). They come with the launcher, turned off: turn one on in **Mods** and play Zombie Scenario.

**To try one**, open the console in a match and type `cw_give firebrute_m`: the next five monsters are it. `cw_list` says which ones are on the map. When something is wrong with one (a missing model, an animation that isn't there), `Bin\botassist.log` says so.

## Knives

```json
{
  "id": "myblade_m",
  "name": "My Blade",
  "carrier": "knife",
  "carrierItem": 161,                    // the item bought to carry it (161 = the standard knife)
  "carrierView": ["models/v_knife.mdl", "models/v_knife_w.mdl"],  // the carrier's own view models; another knife in hand is replaced
  "maps": ["at_attack", "zm_*"],         // optional: only these maps (a trailing * matches the start); none = every map
  "viewModel": "models/v_myblade.mdl",
  "playerModel": "models/p_myblade.mdl",
  "hud": "sprites/knife_myblade.txt",    // optional: its HUD icon, a sprite list whose first line is "sprite x y w h"
  "idle": "idle",                        // animation names in the view model, or numbers
  "draw": "draw",
  "drawTime": 0.8,                       // seconds before the first attack
  "drawSounds": [],                      // optional (a draw sound is often an event in the model already)
  "primary": {                           // left mouse button
    "type": "melee",
    "damage": 80,                        // each cut
    "range": 90,                         // units from the eye
    "spread": 8,                         // degrees around the aim also checked (more forgiving)
    "zombieDamage": 900,                 // optional: to zombies and monsters, instead of "damage"
    "area": 0,                           // optional: everyone this near is cut too, whatever you aim at
    "angle": 360,                        // optional: of "area", only the ones in front, this wide
    "push": 0,                           // optional: how hard they are pushed away
    "moves": [                           // taken in turns
      { "animation": "slash1", "duration": 0.45, "hits": [0.2] },        // seconds: until the next attack, the cuts
      { "animation": "slash2", "duration": 0.5, "hits": [0.35], "damage": 100, "sound": "weapons/myblade_slash2.wav" }
    ],                                   // "sound": played as that move starts (instead of "swing"); "endAnimation": the way back to
                                         // its idle pose, played when no other move comes after (and the next one is the first again)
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
```

## Paints

A paint is a skin for one of the game's weapons, like the game's own Weapon Paints: a golden AK-47, an ivory one, or a whole new model. It's usually an item of your inventory: you put it on a weapon in the crafting window, in **Weapon Paint**, and take it off or change it there whenever you like. You can also have it come out of a decoder, come already on its weapon, or simply replace the game's look: see [how the player gets it](#how-the-player-gets-a-paint). The weapon keeps its damage, speed, recoil and magazine. Unlike the game's paints, a mod's isn't used up: put it on every weapon it's for.

**With a picture**, on the game's own model:

```json
"paints": [
  {
    "id": "ivory", "name": "Ivory AK-47",
    "weapon": "ak47",
    "viewTexture": "paints/ivory_v.png",
    "playerTexture": "paints/ivory_p.png"
  }
]
```

**With models of its own**, in place of the weapon's:

```json
"paints": [
  { "id": "krebs", "name": "Krebs AK-47", "weapon": "ak47", "viewModel": "models/mods/myskin/v_krebs.mdl" }
]
```

| Setting | What it is |
| --- | --- |
| `weapon` | the game's weapon it goes on: a carrier's name (`ak47`, `deagle`, `awp`, `knife`...), the name of any weapon in the game's Item.csv, or its item number |
| `viewTexture` | the picture for the weapon in first person: `.png`, `.jpg`, `.bmp` or `.tga`, laid out as the weapon's own texture |
| `playerTexture` | the one for others' hands, the ground and the lobby. Those models have another layout, so they need another picture |
| `textures` | for a model with several pictures, which one each of yours goes on, by the name it has inside the model: `{ "ak47_body": "paints/body.png" }` |
| `viewModel`, `playerModel`, `worldModel` | models of its own: in first person, in others' hands and on the ground. The last two are made from the first when they're missing |
| `get` | how the player gets it: `inventory` (without it too), `shop`, `decoder`, `weapon` or `replace` |
| `price` | in the shop, in medals |

To paint over the game's texture, take the weapon's model out of your game first (Mods > Map editor > The game's files) and save its texture from it with a model viewer. Pictures are best at 512 x 512. The hands are left alone. With a `viewModel` of its own, a paint has the hands of whoever carries it (`"hands": "own"` keeps the model's).

A view model needs its animations in the same order as the weapon's, as Counter-Strike 1.6's have. A second form of a weapon that uses another model keeps the game's look. In a room, whoever has the mod sees the paint.

### How the player gets a paint

| `get` | What happens |
| --- | --- |
| `inventory` | the paint is in the inventory from the first start, to put on whenever you like |
| `shop` | it's for sale in the **Mod Shop** of the game's shop, for `price` medals (50 without one) |
| `decoder` | it comes out of the **Custom Paint Jobs Decoder**, sold in the Supply Depot with the other decoders. Half of its prizes are the paints of the mods you have on, each one only once, and the other half are the game's own paints. Without mods that use it, the decoder isn't for sale. A paint you won is yours: turn the mod off and on again and it's back |
| `weapon` | the weapon comes with the mod, for good, with the paint already on. It leaves with the mod, unless you have enhanced it or put parts on it |
| `replace` | the game's weapon looks like that for as long as the mod is on. There's no item and nothing to put on, and every weapon of that kind has it |

```json
"paints": [
  { "id": "ivory", "name": "Ivory AK-47", "weapon": "ak47", "viewTexture": "paints/ivory_v.png", "get": "decoder" }
]
```

A whole example with the four of them: [Camo Paints](_Camo%20Paints/mod.json). It comes with the launcher, turned off.

The player has the last word: **Its paints...** in the **Mods** window changes it for all the paints of a mod (and **How I get their things...**, for everything of every mod but the ones that replace the game's look). In a room, everybody uses their own choice. `replace` with pictures brings them down to 256 colours and to the size of the game's own texture, as the game's models have them; as an item, a paint keeps your picture as it is.

## HUDs

A HUD is a file in the mod's `huds` folder (`huds/<name>.json`): the health, the ammunition, the money and the rest, drawn as you say, with the game's own hidden or not. Whoever has the mod chooses it in the launcher, **More > HUD...**, which also makes them: drag the parts to their place, and **Make a mod of it...** puts yours in a mod. What is changed there is seen at once in a match that's on. Nobody else in the match needs it.

```json
{
  "name": "My HUD",
  "hide": ["health", "armor", "ammo", "plates", "speed"],
  "elements": [
    { "type": "box", "at": "bottom left", "x": 28, "y": 24, "w": 430, "h": 84, "color": "#0b0f14a8", "slant": 18 },
    { "type": "text", "text": "{health}", "at": "bottom left", "x": 58, "y": 40, "size": 54, "bold": true, "low": "health < 26", "lowColor": "#ff4038", "blink": true },
    { "type": "bar", "value": "health", "at": "bottom left", "x": 172, "y": 70, "w": 260, "h": 14, "color": "#e8eef4", "back": "#00000080" },
    { "type": "picture", "file": "gfx/hud/my_mod/skull", "at": "top", "x": 0, "y": 90, "w": 64, "h": 64, "when": "kills > 0" }
  ]
}
```

`hide`, of the game's: `health`, `armor`, `ammo` (with the weapons at the side; the crosshair stays), `money`, `clock`, `score`, `plates` (the character's face and what's under the numbers), `radar`, `kills` (the list of who kills whom), `icons` (the shopping cart and the like), `flashlight` (and the night vision's goggles), `speed` (how fast you run, next to the health).

Measures are for a screen 1080 high, and grow or shrink with the player's. The later elements go over the earlier ones.

| | |
| --- | --- |
| `at` | The corner, the edge or the middle it's counted from: `top left`, `top`, `top right`, `left`, `center`, `right`, `bottom left`, `bottom`, `bottom right` |
| `x`, `y` | How far from there, inwards. From the middle: to the right and down |
| `w`, `h` | Its size. A text needs none; with `w`, it's written at one side of it (`align`: `left`, `center`, `right`) |
| `color` | `#rrggbb`, or `#rrggbbaa` to see through it |
| `rainbow`, `turn`, `spread` | `true`: every color, along the bar, the box or the letters, instead of `color`. `turn`: the seconds they take to go round (6; with 0 they stay still); `spread`: how wide a whole rainbow is (430). After version 2.4.3; before, `color` is what's seen |
| `low`, `lowColor`, `blink` | Another color when something is so: `"health < 26"`, `"clip = 0"` |
| `when` | It's only seen when something is so: `"armor > 0"` |
| `text`, `size`, `font`, `bold`, `shadow` | Of a text. The font has to be in the player's Windows; if it isn't, it's Tahoma |
| `value`, `most`, `fill`, `parts`, `back`, `slant` | Of a bar: what it shows, what fills it (by itself, for health, armor and the magazine), to which side (`right`, `left`, `up`, `down`), in how many pieces, the color behind and how much it leans |
| `file` | Of a picture: a `.tga` of the mod's `gfx` folder, without its ending. The launcher makes it from a `.png` |

What can be shown, in a text between `{ }` or as a `value`: `health`, `armor`, `clip` (the rounds in the magazine), `ammo` (the rest), `money`, `time`, `kills`, `deaths`, `score_t`, `score_ct`, `speed`, `fps`, and `weapon` in texts. With a knife in hand there's no `clip` nor `ammo`, and what shows them isn't drawn.

The mod `_Example HUDs` has two to start from: **Rainbow**, with a picture and every color going round, and **Modern Gold**.

In the game's console, `cl_hud_custom 0` and `1` take the HUD away and bring it back (`bind h "cl_hud_custom toggle"`).

## Plugins and modes

A mod can bring plugins of AMX Mod X, as text (`.sma`): small programs that change the matches of whoever has the mod, or whole modes for the *Other* section of *Create Room*.

```json
"plugins": [
  { "file": "plugins/moon.sma", "name": "Moon Pistols", "description": "Low gravity and a USP.", "base": 2, "picture": 23 },
  { "file": "plugins/hello.sma", "name": "Hello" }
]
```

| | |
| --- | --- |
| `file` | Its text, in the mod's `plugins` folder. The `.inc` files it needs go next to it, and its texts in other languages in `plugins/lang` |
| `name`, `description` | What the mode list says of it |
| `base` | The number of the game's mode it's played over: it's a mode of the *Other* section. Without it, it runs in every match the player hosts |
| `picture` | The mode whose picture it shows, by its number |
| `maps` | Only for maps with these names: `"surf_* my_surf_*"` |

The launcher compiles them and asks the player before using them, saying what they do besides playing. Only who hosts the match needs the plugin; its models and sounds, everybody. How to write one, from nothing: [the tutorial](../../../../docs/plugins-tutorial.md).

### A weapon with a plugin

`mod.json` says what a weapon is, fires and does. For anything else, the same mod can bring a plugin, and the plugin knows whose weapon it is. `csnz_weapons.inc` has what it needs:

| | |
| --- | --- |
| `mod_weapon(id, name, len)` | is it a weapon of a mod that this player holds? Its `"id"` goes to `name` |
| `weapon_play(id, "inspect")` | plays an animation of the weapon in their hands, by its name in the model, and says how many seconds it lasts (0.0: it hasn't got it). The weapon doesn't go back to its rest until it's over |
| `view_animation_with(model, "inspect", name, len)` | the first animation of a view model with those letters in its name |
| `weapon_busy(id)` | are they loading it or have they just fired? Not the moment for another animation |
| `weapon_in_hand(id)` | its entity, for everything else in AMX Mod X |

What it fires or throws (its `"shot"`) is an entity with the `"model"` you gave it. `pev_owner` is the player who fired it and `pev_team` their side (1 Terrorists, 2 Counter-Terrorists), so a plugin can leave them and their team alone.

```pawn
#include <amxmodx>
#include <csnz_weapons>

public plugin_init()
{
	register_plugin("Look at it", "1.0", "You")
	register_clcmd("inspect", "look") // "bind f inspect" in the console
}

public look(id)
{
	new name[32]
	if (mod_weapon(id, name, charsmax(name)) && equal(name, "my_gun_m") && !weapon_busy(id))
		weapon_play(id, "inspect")
	return PLUGIN_HANDLED
}
```

Two whole mods to start from: [_Weapon Inspect](_Weapon%20Inspect) brings a gun and looks at any weapon with R when there's nothing to load, and [_Kill Combos](_Kill%20Combos) has a plugin with sprites of its own. The knives and guns made for Counter-Strike 1.6 that have an `inspect` animation work with the first one as they are.

A plugin runs in the match of whoever hosts, so the others only see what it does if the host has the mod.

## Replacing something of the game's

The simplest way to have a skin: nothing to put on and no item, it's just there while the mod is on. The mod gets the **Replacements** tag in the launcher. To change how something of the game looks or sounds, instead of adding something new:

```json
"replace": {
  "models/v_ak47.mdl": "models/mods/myskin/v_ak47.mdl",
  "sound/weapons/ak47-1.wav": "sound/mods/myskin/ak47-1.wav"
}
```

On the left, the game's file; on the right, yours (or another of the game's), of the same kind: models, sounds, sprites and pictures. While the mod is on, the game shows yours. Its own files aren't touched: turn the mod off and everything is back. Only you see it, and the weapon works the same. With two mods that replace the same file, the first one by its folder's name is used.

A replaced view model needs its animations in the same order as the game's.

## Files

A mod brings its files in the folders `models`, `sound` and `sprites`, as in Counter-Strike 1.6; the launcher packs them for the game each time you press Play. They add to the game's files, and with the same name the game's is the one used, so give yours names nobody else has: `models\mods\<your mod>\...` works well. The game's own files can be used too, as the Examples do. Sounds are written without the `sound/` in front. What isn't there is left out, and `Bin\botassist.log` says so.

## For developers

`custom_weapons.inl` reads the mods and plays the knives, `custom_guns.inl` the guns and their scripts, `custom_shots.inl` what they fire, `custom_looks.inl` characters, accessories and pets (`mod_characters.inl` the characters' voices, abilities and levels), and `custom_enemies.inl` the enemies. It all runs on the PC that hosts the match. A folder whose name starts with `_` is a mod turned off.
