<p align="center">
  <img src=".github/assets/banner.png" alt="Counter-Strike Nexon: Revived" width="100%">
</p>

<p align="center">
  <a href="https://patreon.com/ltsYuri"><img src="https://img.shields.io/badge/Support_me_on-Patreon-F96854?style=for-the-badge&logo=patreon&logoColor=white" alt="Support me on Patreon"></a>
  <a href="https://discord.gg/fjxubwyhYv"><img src="https://img.shields.io/badge/Discord-Join-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Discord"></a>
  <a href="https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/releases"><img src="https://img.shields.io/github/downloads/ElSerbe/Counter-Strike-Nexon-Revived/total?style=for-the-badge&logo=github&label=Downloads&color=15805F" alt="Downloads"></a>
</p>

**Counter-Strike Nexon: Revived** is Counter-Strike Nexon: Zombies played offline, on your own PC, against room bots that play every mode: a local
server (accounts, rooms, shop, inventory, missions, medals), client patches, and `botassist`, which gives the bots
an AI for each mode (Zombie Giant, Zombie Scenario, Human Scenario, Zombie Tag, Soccer, All Star, Item Battle and
more).

**It doesn't include the game:** you need Counter-Strike Nexon: Zombies (free on Steam). If you don't have it, the
launcher gets it for you.

## Installing and playing

### The easy way: the launcher does everything

1. Download **`CSNZ-Revived-Launcher.exe`** from the
   [latest release](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/releases/latest) and put it in a
   folder of its own (for example `Documents\CSNZ Revived`).
2. Open it. If Windows says *"Windows protected your PC"*, click **More info > Run anyway** (the launcher is new and
   not signed yet; see [Antivirus warnings](#antivirus-warnings)).
3. Click **Install**. The launcher finds your game, or installs it if you don't have it (with Steam, or by
   downloading the same version from the Internet Archive), downloads the mod and patches the game. It keeps a copy of
   every game file it changes, so it can always put the original back.
4. Click **Play**. The first time, Windows asks for administrator rights: say yes (it keeps the game offline, on
   your own PC).

That's it. Updates install by themselves: the launcher checks GitHub when it opens and every hour while it's open,
and updates the mod and itself when a new version is out (after you close the game, if it's running). When something can't be
downloaded, **More > Update by hand...** lists what you have and what's missing: its first button opens the download in your
browser and the second takes the file you downloaded, checks it and puts it in its place. The **AUTO**
end of the update button turns that on (green, ON) or off (red, OFF); when it's off, the button says **Update**
and one click does it.

Don't have the game, or want it again? **More > Download the game (Steam or archive.org)...** opens the same window
the launcher shows when it can't find the game.

Handy extras in the launcher:

- **Language** (the button under *More*): the launcher in English, Español, Русский, Tiếng Việt, 简体中文, 日本語 or
  한국어 (by default Windows' own language), and the game's language: Steam's, or English, Deutsch, Español, Français,
  Русский, Türkçe, Bahasa Indonesia (Português, Italiano and Polski with older texts). The game has no Vietnamese,
  Chinese, Japanese or Korean texts. Translations live in `launcher/lang/<code>.json`: fixes are welcome.
- **More > Create a desktop shortcut that starts the game**: one double click and you're in the game.
- **Store assets**: extracts the item pictures and 3D previews for the in-game shop and pages (it asks once). The
  shop shows a small note when they're missing.
- **Online play**: play with friends through Steam (Steam must be open).
- **Logs > Report a problem on GitHub...**: something went wrong? See [Reporting a problem](#reporting-a-problem).

<details>
<summary>What the launcher does, in detail</summary>

- **The game:** it finds it in Steam's libraries (app 273110). If it isn't installed, a window offers **Install with
  Steam**, or downloads the copy of the same Steam version kept on the Internet Archive
  ([csnz-1362486462562801379](https://archive.org/details/csnz-1362486462562801379)): 12.9 GB, resumable, checked
  against archive.org's MD5, unpacked into the folder you choose (about 27 GB free needed while installing). When
  archive.org doesn't answer, the download goes on from a copy of the same file in Google Drive (thanks to NeBaldyara),
  and **I have the zip...** installs the one you downloaded yourself, with your browser or the torrent: whatever it comes
  from, it's unpacked only if its MD5 is that one. The repository doesn't host the game. A copy that isn't a Steam library install gets the Goldberg Steam Emulator's
  `steam_api.dll` in its `Bin` on Play, so it starts without the game on your Steam account (v0.2.5 from its
  author's GitLab, see `mod\tools\goldberg`, LGPL v3; Valve's is kept for online play).
  The same goes for a Steam library install when the Steam account that's open doesn't have the game: the launcher asks
  Steam at each Play, and puts Valve's back when an account that has it is open.
- **The mod** is installed next to the launcher, in `mod\`. Don't open the launcher from the browser's downloads bar:
  the browser runs a new temporary copy each time (the launcher offers to move itself to `Documents\CSNZ Revived`
  when that happens).
- **Play:** the first time, it adds the hosts block (the game's Nexon addresses go to 127.0.0.1; the only thing that
  needs administrator rights), makes the local server's certificate, patches the game, starts the local server and the
  game (which asks for administrator rights itself), and stops the server when the game closes.
- **Extra content:** the first Play also downloads Attack on Titan's map (3.5 MB, from archive.org) and what Nexon made
  after this version of the game: maps, weapons, characters and accessories (about 620 MB, from the collection gaz keeps
  at [git.gtahub.st/gaz/test](https://git.gtahub.st/gaz/test)). If it can't, the game works without them, and
  **More > Download the extra content again** tries again. They go into two archives of their own in the game's `Data`
  folder, which unpatching removes.
- **Store assets:** runs the mod's Python scripts on your game's files. Without Python, it offers to download the newest
  installer from python.org (checked to be signed by the Python Software Foundation) and installs it for your Windows
  user only. The asset exporter does not need pip or any extra Python packages.
- **Under the game's folder** it shows the game's state (original, patched, or not matching this release) and a
  **Patch the game** / **Unpatch (original game)** button: unpatching puts the original files back and takes the
  mod's files out of `Bin` (keeping your `botassist.ini`). If a backup is missing it offers Steam's *Verify integrity
  of game files*. **More > Remove the hosts block** is the other half of going back online.
- If Steam updates the game, the patches no longer fit: the launcher says so and doesn't touch anything until a
  release for the new version is out.

</details>

### The manual way (advanced)

If you'd rather not use the launcher, these are the same steps by hand. You need
[Python 3](https://www.python.org/downloads/) with the `pefile` package (`py -m pip install pefile`).

1. **Install the game** with Steam (or download the
   [Internet Archive copy](https://archive.org/details/csnz-1362486462562801379)).
2. **Download** `CSNZ-Revived-<version>.zip` from the
   [latest release](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/releases/latest) and unzip it
   into a folder. You get a `mod` folder.
3. **Back up the game** (to be able to undo): copy the game's `Bin` folder to `mod\backup\original\Bin`.
4. **Patch the game** (in a terminal, in the folder that has `mod`):
   `py mod\tools\apply_patches.py "C:\...\Counter-Strike Nexon Zombies\Bin" apply`
   For the Internet Archive copy it also puts the [Goldberg Steam Emulator](https://gitlab.com/Mr_Goldberg/goldberg_emulator)'s
   `steam_api.dll` in the game (a 5 MB download, checked): without it the game closes by itself right after it opens.
   With the Steam copy, keep Steam open with an account that has the game, or run it again with `emulator` instead of
   `apply` to play without Steam.
5. **Keep it offline:** open Notepad as administrator, open `C:\Windows\System32\drivers\etc\hosts`, paste the
   lines of `mod\tools\hosts_block.txt` at the end and save.
6. **Make the server's certificate** (once):
   `powershell -ExecutionPolicy Bypass -File mod\tools\make_server_cert.ps1`
7. **Play:** double-click `mod\server\run_server.cmd` (the local server; leave it open), then start the game as
   administrator from its `Bin` folder: `cstrike-online.exe --proxy-server=http://127.0.0.1:9` (the address keeps the
   game's built-in browser off the internet).

To undo it: `py mod\tools\apply_patches.py "C:\...\Bin" revert` and take the lines back out of the hosts file.
Updates are the same steps with the new release's zip.

### Linux and Steam Deck

The game, the local server and the bots are Windows programs that run under Proton. No administrator rights are
needed, and Linux's own files aren't changed unless you choose to (step 6).

**1. Install the game.** In Steam, install *Counter-Strike Nexon: Zombies* (it's free), open its Properties >
Compatibility, tick *Force the use of a specific Steam Play compatibility tool* and pick a Proton version.

**2. Pick a Proton.** GE-Proton is the recommended one: a Steam Deck played the lobby, online rooms and matches with
bots on GE-Proton9-10. Proton 11.0 and Proton Experimental start the game too. To get GE-Proton on a Steam Deck:
Desktop Mode > the Discover store > install **ProtonUp-Qt** > open it > *Add version* > GE-Proton > restart Steam, then
pick it in step 1.

**3. Get the launcher.** Download `CSNZ-Revived-Launcher.exe` from the
[latest release](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/releases/latest) and put it in a folder of
its own, for example `~/csnz`.

**4. Add it to Steam.** Steam > *Games* > *Add a Non-Steam Game to My Library* > *Browse* > the launcher's `.exe`
(choose *All files* if it isn't listed). Then the launcher's Properties > Compatibility > the same Proton as the game.

**5. Install and play.** Start the launcher from Steam (on a Steam Deck, from Gaming Mode's library too). It finds the
game in Linux's Steam libraries, an SD card's included. Press **Install**, then **Play**, as on Windows. Under Proton
the game plays without Steam: online play goes through the online lobby. **Store assets** works too: it installs
Python inside the launcher's Proton prefix and needs nothing else (no pip).

**6. Optional: block Nexon's other addresses.** The patches already send the game's own servers to this PC. To also
block the rest (configuration, logs, statistics), add the lines of `mod/tools/hosts_block.txt` to Linux's `/etc/hosts`
(as root, for example `sudo nano /etc/hosts`). Windows' hosts file isn't used under Proton.

**Without the launcher (offline only).** For a setup with nothing but Steam:

1. Unzip `CSNZ-Revived-<version>.zip` from the latest release into a folder, for example `~/csnz`.
2. In the game's Properties > General > Launch Options, put:

   ```text
   bash ~/csnz/mod/tools/linux/csnz.sh %command%
   ```

3. Press Play in Steam. Each start, `csnz.sh` patches the game if it isn't (with Python 3, which SteamOS has), makes
   the server's certificate the first time (`openssl`), starts the local server in the game's Proton prefix and stops
   it when the game closes. Its log is `mod/logs/csnz-linux.log`.

This way has no online lobby or LAN (the Steam bridge) and no lost maps (Attack on Titan): the launcher has those. To
undo it, empty the Launch Options and run `python3 ~/csnz/mod/tools/linux/csnz-patch.py revert <the game's Bin
folder>` (`status` instead of `revert` shows the game's state).

**If something goes wrong:** the bots need a sound device (the game loads `botassist.asi` with its sound system),
which a Steam Deck always has. To report a problem:

- **With the launcher:** *More > Report a problem on GitHub*. Under Proton it opens the
  [Linux form](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues/new?template=linux_report.yml) with your
  Proton filled in, and a folder with your logs to drag into it.
- **Without the launcher**, or when it doesn't start: run `bash ~/csnz/mod/tools/linux/csnz-report.sh` in a terminal
  (Desktop Mode on a Steam Deck). It puts the logs and your system's details (distribution, graphics card and driver,
  Proton) into one file in `mod/logs` and opens the Linux form with them filled in. Your home folder and user name are
  left out. Nothing is sent: you drag the file into the form.
- **The game crashes at start?** Put `PROTON_LOG=1 ` in front of the Launch Options, play until it fails, then run
  `csnz-report.sh`: it adds Proton's log (`~/steam-273110.log`).

### Online play

Online play goes through the real Steam client, with Spacewar, so Steam has to be open and any Steam account works. The
Steam bridge always uses Valve's own `steam_api.dll`: if the game's `Bin` has another one (a Steam emulator), the bridge
uses a copy kept in `mod\tools\steambridge\out`, or downloads that one file from the archive.org copy of the game.
Leaving a room on another player's server takes you back to your own (as `/home` in the lobby chat does).

The lobby's **Add/Accept Friend** and **My Ban List** buttons open the friends page: add players by name or from the ones
you played with, see which friends are online, join the room they have open, and block players (out of your rooms, your
chat and your friend requests). Requests arrive when the other player has the game open too. Both have to play online the
same way: through Steam, or through the online lobby.

**The room's owner** can hand it over while it waits: right button on a player > **Make room owner**, or `/host <name>` in the
room's chat (the beginning of the name is enough). The match still runs in the game of the player whose room it was, so they have
to stay. Whoever comes in joins the side with fewer players.

**If the player whose game runs the match leaves**, it ends for everybody: the others get its results and rewards, and whoever
left gets none (the game asks first). If their game closes, everybody else goes back to their own server with what they earned.

**Big parties: up to 32 players in almost every mode**, which is as many as the game's engine holds. A room starts with its mode's
normal number; the owner raises it in the room's settings, or with `/changemaxplayers 28`. Past the normal number (10 in Zombie
Scenario, 4 in Zombie Disaster Zone...) nobody gets EXP, medals or any other reward, and the room says so to everybody who comes in:
the mode wasn't made for it. Monsters take no places, so the scenario modes are the ones for many people together against the game.

**Big Battle: 32 against 32.** The engine can't hold more than 32 players, but the soldiers of Human Scenario aren't players. In
that mode's map list, the maps called "Big Battle" (Dust II, Dust, Aztec, Inferno, Cobble, Piranesi, Survivor, Vertigo, Airstrip
and Estate) put the whole room on one side against as many soldiers as people play, from 8 to 40 at once. They come by every way
of the map in three rounds, each harder, the last one with a boss, and get stronger or weaker as the battle goes. Whoever falls is
back in a few seconds. AI players fill the places you want, and these maps are made for 32: they give Human Scenario's rewards.
(The tables: `mod/tools/gen_big_battle.py`.)

The host needs a good upload for that many. Fewer than 32: Zombie Hide and Seek 22, Partner 16, Zombie Shelter 15, Scenario TX 4.

To play another of your characters, or make a new one, without closing the game: VIP button > Characters, or
`/character <name>` in the lobby chat (not while you are in a room).

### Your own crosshair, and less camera shake

Launcher > More > **Crosshair and camera**. Make a crosshair of any colour, length, thickness and gap, with a dot, a T shape
or an outline, still or moving with your aim. **Copy** gives you its code and **Paste** takes anybody's, Counter-Strike's own
`CSGO-xxxxx-...` codes included. Weapons with a crosshair of their own keep it.

The same window lowers how much the camera kicks when you shoot and shakes with explosions, from 100% to 0%. The crosshair
and the weapon in your hands still move, so the shots go where the crosshair is; with a scope on, nothing changes.

Changes are seen at once, in a match too. In a match you host, the chat does it as well: `/crosshair <code>`,
`/crosshair off`, `/kick 60` and `/shake 60`.

### The weapon in your hands

The **Weapon** page of that window moves it, as CS:GO and CS2 do: to the side, forward, up, its field of view, how much it
moves when you walk (forward and back, or from side to side) and how much it falls behind when you turn. The preview is the
game's own weapon, walking and looking around. Where the shots go never changes.

In the game's console: `viewmodel_fov` (54 to 150, the game's is 90), `viewmodel_offset_x`, `viewmodel_offset_y` and
`viewmodel_offset_z` (-10 to 10), `viewmodel_presetpos` (0 to 4), `viewmodel_bob`, `viewmodel_bob_style`, `viewmodel_lag`,
`viewmodel_camera` and `camera_bob`.

**A wider view**, also in the console and remembered: `fov_angle` (90 to 110; 0 is the game's own), `fov_horplus` (1 shows more
at the sides on a wide screen, 0 the same as on a 4:3 one; the game already does it when its screen setting is 16:9) and
`fov_lerp` (0.1 to 1: the seconds the view takes to go from one width to another, a scope's too; 0 is at once). Scopes keep their
own zoom.

### Tracers, your own legs, kill combos and bullet holes

The **Effects** page of the same window. All of it is only on your screen, and works in anybody's match:

- **Bullet tracers**: a line of light behind the bullets of every weapon, not only of those that have it in the game. Every
  bullet, or one of every two, three or five.
- **See my own legs when I look down**: they stand, walk, run, crouch and jump as you do.
- **Kill combos**: "3 COMBO!" over whoever falls, for kills with less than five seconds between them, and a sign for head shots,
  the knife and grenades. Yours, or everybody's.
- **Bullet holes that depend on what they hit**, on by default: concrete, metal, wood, tiles, earth, plastic, glass and snow, bigger
  or smaller by the calibre, instead of the game's black dots.

In the game's console: `cl_tracers`, `cl_feet`, `cl_combos` and `cl_holes`.

**Sharp textures in the distance** (the Camera page, or `cl_anisotropic` 2, 4, 8 or 16 in the console): anisotropic filtering. The game's
own command for it, `gl_anisotropic`, only reached the textures already loaded and was lost with the next map. 0 is as the game has them.

**Bodies that burst** is an option of the room: Extra Settings > Blood > **Bodies burst**, with explosions and very strong hits, or
always. Everybody in the room sees it, and it works with zombies and monsters too.

### Translate what the mod adds

The game's own texts come in its languages. What the mod adds (notices, modes, options of the room, the shop's pages, orders...)
is in English, and anybody can put it in another language, a part of it or all:

1. In the launcher, press the language button and choose **Translation of the new content > New translation...** Write the
   language's name. A file with every text opens, in the `Translations` folder beside the launcher.
2. Write yours between the empty quotation marks: `"Hello"  "Hola"`. Keep `%s`, `%d`, `{0}` and `\n` as they are, and leave
   empty what you don't want to translate: it's seen in English.
3. Save it and press **Play**.

**Write down what has no translation**, in the same menu, keeps a list of what you saw in English while playing. After an update,
**Add this version's new texts to it** puts the new ones at the end of your file. To share it, share the file: the others put
it in their `Translations` folder and choose it. The game's own texts can be changed in the same way, by their name
(`"CSO_Item_Name_AK47"  "AK-47"`), so a file like the game's `cso_*.txt` works too.

Letters that the game's fonts don't have (Korean, Chinese, Japanese, Russian in some of them) are taken from Windows, also in
the names of mods.

### Your save, and taking it to another PC

Everything of yours lives in the launcher's folder, not in the game's: the accounts with their inventory and progress
are `mod\server\CSNZ_Server\bin\UserDatabase.db3`, the rest is next to it in `Data` (your Studio maps in
`Data\Studio`). Deleting the launcher's folder deletes them; updating or uninstalling the game on Steam doesn't.

**More > Save my profile to a file...** writes all of it into one `.csnzsave` file (accounts, inventory, progress,
room and bot settings, Studio maps and their bots' meshes, your game settings). **More > Load a profile from a
file...** on another PC, or after installing again, puts it back; the profile that was there is kept in
`mod\backup\saves`. Close the game first. Each PC keeps its own online identity, so the same profile isn't meant to
be online from two PCs at once.

**More > Launch options** adds your own parameters to the game's command line (for example `-debug`).

### Studio maps

Studio (Create, the editor and its game rooms) works offline. Every map has a **share code** (like `ZQAH-Y6Y9`),
shown at the start of its description in the game and on the **Studio maps** page (Shop > Studio maps). With
**Online play** on, a friend types the code in the game's Studio search and gets the map from your PC over Steam
while you're online. **Publish online** on that page lists the map for every player online: the online maps show up
in the game's Studio browser and in the page's Online maps tab. A map someone downloaded can be passed on by their PC
too, and a Studio room on another player's server downloads its map by itself.

A map can also travel as a file, with nobody online: **Save as a file** on the Studio maps page writes the map and
its bots' mesh into one `.csnzmap` file (the **Map files** tab shows the folder, `Data\Studio\files` in the mod's
server). Send the file any way you like; whoever gets it puts it in their own folder and presses **Add to this PC**
in the same tab. The map keeps its share code.

To share a map with everyone, press **Pack for GameBanana** on it. That leaves a `.zip` in the same folder, ready to upload to
[GameBanana](https://gamebanana.com/games/26744) with at least two screenshots from the game. Players get it in the launcher,
**Mods > Get more mods**, and it's in their game's Studio browser while the mod is on. A `.csnzmap` file dropped on the Mods window
is installed the same way.

**Sample maps**: a new Studio map can start from one of these instead of an empty world. Pick it when you create the
map; you get your own copy to change.
- Six of ours: Warehouse, Town, Fortress, Escape, Maze and Jumps, next to the flat one.
- Ten classic maps in blocks, at their real size: Dust, Dust 2, Inferno, Aztec, Nuke, Train, Italy, Office, Assault and
  Militia. The launcher makes them on your PC from your own game files the first time you press Play, which takes a
  minute or two in the background.
- Nexon's own: 78 Studio maps its team made, and 66 of them can be played as they are. The launcher downloads them from
  archive.org (2 MB) in the background the first time you press Play.
- Any other map of the game: open it in the navigation mesh editor and press **To Studio**.

And the other way round: open a Studio map in that editor and press **To .map** for a map you can go on with in Hammer, TrenchBroom
or J.A.C.K., with a `.wad` of plain textures, one for each kind of block.

Maps made from the game's have walls, floors and stairs. Doors, glass, ladders, water, lights and models don't come through.

**Player-like names** in a room's **Extra Settings** (Bots) gives the AI players nicknames like the ones people use online,
the game's own bots' included, instead of first names. Save it with the rest as your defaults. The names come from
`mod\server\CSNZ_Server\bin\Data\botnames.txt`, one a line: add yours there, updates keep the file.

**Accessories** next to it, turned off, leaves the AI players without hats, wings and pets.

**My AI players**: AI players of your own that stay. Open **My AI players** from a room's **AI settings** or from your Service
Record and make one with a name, or press **Keep as mine** on one of a room's. Each has:
- a character for each side, and weapons that can be different as a Counter-Terrorist and as a Terrorist (when the teams swap, it
  changes to the other side's), and up to eight accessories;
- other guns it likes: it changes to one of them now and then, when it goes badly, in every life, or never;
- a way of playing (rusher, anchor, lurker, support, balanced, or its own), and whose side it wants to be on;
- six abilities: reflexes, aim, recoil control, thinking, communication and toughness. They get better with the matches it plays, by
  what it did in them, each up to where its talent goes, so none is the best at everything. It gains levels too.

Each account of the PC has its own. **The same ones for every account of this PC**, under the list, puts them all together; turned off, each
goes back to the account it was of.

The ones marked **Always comes** join every room you create. **Fill room** brings those first, then the rest of yours in any order,
then ordinary bots; **Extra Settings**, Bots, says how many of yours at most and how likely each free place is to be for one.
(The idea of AI friends comes from Loner-Strike, by James Tucker, and from Kannibal on our Discord.)

**Room templates**: the top of **Extra Settings** saves the room under a name, its options and its AI players with their
weapons and skills, and puts it all back in another room. The map and the mode stay as they are; up to 20 templates.

**Boss health** in **Extra Settings** (Zombie Scenario, Zombie Disaster Zone, Partner, Scenario TX and the Hide-Out's
boss) sets the health of the big bosses from 10% to 300%, for the ones that never seem to end.

**Bots hold their position every round**: after "Hold this position" they go back to the spot each round, also after being
infected, until you give another order.

**Season Pass**: the game's own, in the bottom right corner of the lobby. All 25 seasons are back, one a month, each with its
weapons, characters, costumes, sprays, paints and titles along 100 ranks, in two rows. Everybody has the pass, so both rows are for everybody.
Finishing orders and challenges gives Season Badges (20 a daily order, 40 a weekly one, 25 a challenge) and 160 of them are a
rank: the whole season takes about a month of doing every order. Ranks can also be bought with medals. A season that ends stays there: its ranks can still be bought.
Prices, badges, the calendar and every reward are in `mod/server/CSNZ_Server/bin/Data/SeasonPass.json`.

**Extending what has days**: the inventory's own **Extend** button, on any weapon, character or accessory with days left,
spends Item Extension Coupons, one a day. The coupons come from taking things apart in **Craft**.

**Shop**: a whole page of a pass can be bought at once, with the total shown first. The Daily Armory, the Black Market and
the Rift Exchange change their stock every six hours (0:00, 6:00, 12:00 and 18:00). The Supply Depot sells every decoder,
for 500 to 4,000 medals, and for 300 the **Mod Character Decoder**: half of its prizes are characters for good that you don't
have yet, the soldiers of the Vanguard Company and of Metal Arena and the characters of your mods. The Metal Arena ones are
in the **Mod Shop** too, for 175 medals each. You can hold up to 20,000 medals.

**Encyclopedia** (the lobby's **Info** button): every weapon, character, costume and item of the game, the ones you don't have
in grey. Right click on one for what it does and where to get it here. The **Mode** tab explains each mode and starts a match.

**Economy in the zombie modes** (new, please report how it goes): off by default, in **Extra Settings**. Weapons cost their
price there: you choose the starting money, the limit and how much damage, kills, assists, infections and rounds pay. A kill pays
more with a weapon that's harder to kill with, and **Purchases each round** can limit how many weapons one buys. The bots pay too.

**Big heads** in **Extra Settings**, in any mode.

**Daily Challenges and reward boxes** (Missions, **Reward Boxes** tab): two hard missions a day, and three more each week
once every mission of the event is claimed. Each one gives a box, now and then two.

The boxes are the game's own, in your inventory: press **Use** to open one, in the game's windows. Sonya's Secret Box hides
its prizes under question mark cards and you turn one; the Mystery Box lets you choose; the Clear Boxes (Zombie Scenario from
level 3) and the Bonus Box draw one. Winning matches gives some too. Most prizes are supplies or weapons for some days; a
permanent weapon is very rare. The Missions page shows every chance. To make your own boxes, edit
`mod/server/CSNZ_Server/bin/Data/RewardBoxes.json`: any of the game's 380 box items can have the contents you want.

Daily orders have a 10% chance of coming with a reward box, weekly ones 40%.

**Orders and challenges** (Missions): 22 daily orders and 59 challenges. Every 5 you complete give 5 random decoders to claim;
the daily orders start again each day. Each challenge also gives a random decoder, and completing them all, a Mystery Box. In the scenario modes 10 monsters count as one kill for them.

**Crafting**: the craft menu of the game has a **Crafting** tab again. Pick a Combat Blueprint and a Durable to make a weapon.
Blueprints go from [E], the commonest, which always works and costs little, to [S], the rarest: it works 3 times in 10 and can
cost up to 10,000 medals, but its weapons last longer and are permanent much more often. Every number is in
`mod/server/CSNZ_Server/bin/Data/Crafting.json`.

**Achievement Shop**: the game's own, in the **Medals** tab of your profile. Each medal you earn gives Achievement Points to
spend there: name plates, lobby backgrounds, decoders, 7-day decoder supply boxes, the Selective Supply Pass, zombie costumes,
Skill Perks and characters. To change what it sells, edit `mod/server/CSNZ_Server/bin/Data/HonorMoneyShop.csv`.

**Timed copies** (Craft page): the weapons, characters and accessories you have for some days and also own for good, taken apart together.

**Open decoders** (Craft page): all the ones of a kind at once, ten at a time, with one list of everything at the end.

**Extension Coupons** add days to a weapon you have for some days: use them in your inventory. They come from taking weapons,
characters and costumes apart and from the reward boxes.

**The same weapon again**: a weapon you own can be bought again in its pass, to enhance a second one. Each copy costs double.

**Scenario TX** (new, please report how it goes): up to four players against monsters on a Studio map, with levels, gold, loot and skills that are kept between matches. It is in Create Room again and plays one of two maps of ours, Burnt City or Underground Lab, which are also samples to start a Studio map from. The room's AI players join as players and go with you.

**Prop Hunt on the game's own maps** (new, please report how it goes): create a Prop Hunt room on Dust, Dust 2, Inferno, Aztec,
Nuke, Train, Cobblestone, Italy, Office, Assault, Militia or Estate. The match plays on the real map, with crates, drums,
chairs and other Studio props spread over it to hide among. They are also in the Studio map list and the sample maps as
"(real map)": start from one to build on top of the real map. AI players play both sides: hiders pick a
prop, find a corner and stay still, seekers search the map and lose health when they shoot the wrong thing.

A room on a Studio map has its own card in **Extra Settings**: **Player health** and **Player armor** (up to 1000,
for humans, each life), **No fall damage** (everyone), and in the editor **1-person creation (Lua)**: the editor's
**Lua Project** only opens in a room for one player, and this makes the room one. **Build Marker area** lets the
editor's Build Marker copy up to 40 x 40 x 40 blocks instead of 10 x 10 x 10 (the game allows 40 only in 1-person
creation).

The editor takes up to 16 **Hotspot Blocks** instead of 4. The game's bots only know four at a time, so on a map with
more, four of them are drawn at random for each round.

### Mods: your own maps, music and weapons

Every folder in `Mods` (next to the launcher, or where you choose: **Mods > Mods folder...**) is a mod, with everything it needs inside: `maps`, `music`, `models`, `sound`, `sprites`,
`gfx`, texture files (`.wad`) and a `mod.json` with its name, its [weapons](mod/tools/botassist/mods/README.md) and its
maps' options. The launcher's **Mods** button (under Logs) opens the mods window: every mod with its icon, author, dates and
labels for what it adds. It installs a mod from a file (a `.csnzmod`, or a `.zip` with a Counter-Strike 1.6 map), turns mods
on and off, makes a new one with its folders ready, and packs yours into one file to share. Changes are taken the next time you press Play; `Mods\README.txt` explains each folder.

- **Maps**: Counter-Strike 1.6 maps (`.bsp`) are in the room window under the modes they can be played in. Bots need a
  navigation mesh: open the map in the navigation mesh editor, press Generate, then Save.
- **Music**: an MP3 named like one of the game's (the ones in its `Bin` folder) plays instead of it; the songs in
  `music\Lobby` take turns in the lobby.
  **More > Lobby music...** puts yours in place without touching a folder (on the same drive they aren't copied, so they take no more room), and its
  **No music** leaves the lobby without its theme.
- **Music kits**: as in CS:GO, items that put their music to the start of the round, winning or losing it, being the best of it, the bomb, your death and
  the lobby. Ten are in the shop (**Music Kits**), made of the game's own songs; their numbers are 7180 to 7189 (`/additem 7180`). **Inventory > Items >
  Apply** turns one on, **Cancel** off. When somebody with a kit is the best of the round, everybody in the room hears theirs (`cl_mvp_music 0`, in the
  console: only yours). A mod can bring its own: **Mods > Edit > Add > Music kit**.
- **Your own maps**: the launcher's **Map Editor** button (next to Mods) is for maps made with J.A.C.K., Hammer 3.5 or
  TrenchBroom. It takes the game's textures, models, sprites, skies, sounds and maps out of your own copy, with its own entities (`csnz.fgd`), for the editor, starts new maps from a
  template (team map, Human Scenario or Zombie Scenario), compiles a `.map` into one of your mods with the compile tools you
  put in `<game>\MapEditor\tools` (VHLT, for example; not included), and says what a map still lacks.
  [The mapping guide](mod/tools/hammer/MAPPING.md) explains it all, with what each mode needs and the tables of waves.
- **Mods by other players**: **Mods > Get more mods** has the ones players share on
  [GameBanana](https://gamebanana.com/games/26744), by kind, date, downloads or likes. Getting a mod subscribes you
  to it, so the launcher installs its new versions when it opens. To share yours, follow
  [the guide](https://github.com/ItsYuriil/csnz-revived-mods/blob/main/GUIDE.md) or the step-by-step tutorials:
  [your first mod](https://gamebanana.com/tuts/20623), [weapons](https://gamebanana.com/tuts/20624),
  [characters, accessories and pets](https://gamebanana.com/tuts/20625), [maps](https://gamebanana.com/tuts/20626) and
  [skins](https://gamebanana.com/tuts/20627).
- Skins come in two ways: as **weapon paints**, items you put on a weapon in the game's crafting window (a new texture or a whole new model, with
  the weapon's own stats), or as **replacements**, shown in place of the game's model while the mod is on.
- A mod adds files and doesn't replace the game's unless its author asks for it. Playing online, everyone in the room needs the same mods: when you enter
  a room whose host has some you don't, the game says which and offers to get them. The launcher downloads them into your Mods
  folder, starts the game again and takes you to the room; they stay on for that session only.
- The host's own mods, the ones that aren't on GameBanana, can come straight from their PC (200 MB at most, 40 MB through the
  online lobby). **Nobody has checked those**, so each one is a box you tick only if you trust the host. Only a mod's kinds of
  file are taken, never a program. A host who doesn't want to give theirs turns it off at the bottom of the Mods window.

### Navigation mesh editor

Bots only walk where a map's navigation mesh says there is floor. When a map's mesh has holes, or its parts aren't
joined, you can fix it yourself: in the launcher, **More > Navigation mesh editor...** opens the editor in your
browser. It shows the map in 3D with its mesh on top.

- **Generate** makes the whole mesh again in a few seconds. **Fill** makes mesh only where you click.
- **Draw**, **Split**, **Connect** and **Select** change areas by hand. **Jumps** adds jumps, drops and ladders
  between parts. **Points** marks places the bots like or avoid.
- **Check** lists the parts nothing joins, the places with no mesh under them and where the bots got stuck the last
  time you played the map. **Route** shows the way a bot would take between two points.
- **Save** writes to `Bin\botassist_nav` in the game's folder; the game's own files aren't touched, and **Back to the
  original** undoes it. With **Live** on, you see yourself and the bots while you play, and bots use a saved mesh at
  once.
- **Export** makes one `.navpack` file to share; **Import** (or dropping the file on the page) loads one.

**Studio maps** have no mesh until you make one. The editor's first screen lists the Studio maps on your PC (the
ones you built and the ones you got from other players): open one, press **Generate**, then **Save**. Save the map
in Studio before you open it here, and generate again after you change its blocks. Each Studio map keeps its own
mesh. Doors, pistons and portals show by name: the mesh goes through doors as if they were open, **Generate** adds a
teleport from each portal to the portal it's linked to, and a piston is a solid block where the map has it. Where
a piston or another device opens or closes the way, fix it by hand with **Jumps** or by deleting areas. 

The mesh travels with the map: whoever gets your map by its share code or from the online list gets its mesh too,
as long as you saved the mesh after the last time you saved the map in Studio. A mesh that arrives this way never
replaces one the other player made themselves, and a map they already have isn't fetched again just for its mesh.

Keep the launcher open while you edit.

### What each mode gives

Every finished match gives EXP and medals, and advances orders, bingo and Zombie Disaster Zone traits. Matches with **Endless
rounds** on give nothing at all. Every 100 kills give a random decoder (400 in Zombie Scenario, Human
Scenario and Zombie Disaster Zone). On top of that
(`mod\server\CSNZ_Server\bin\Data\ModeRewards.json`, from the game's own item texts and the
[CSO wiki](https://cso.fandom.com/wiki/Item)):

- **Zombie Scenario**: a clear gives a Daily Reward Box by difficulty (a harder clear upgrades it while it's unopened;
  once opened, the next comes after midnight), and each season 1 to 4 map gives its clue. Rift Tickets as before. The
  supply boxes give up to 15 medals a match; their items have no limit.
- **Human Scenario**: Desert Storm, Hellfire and Blaze each give their data item, Sidewinder one of the three, and
  Mosque an EXP Medal to the top 3. Rift Tickets as before.
- **Challenge**: an EXP Medal to the top 3. **Zombie File**: a 1-Day or 2-3 Day Durable. Rift Tickets as before.
- **Dr. A's bags**: holding every clue of a set, the clues become his bag, with one of his items for 30 days.
- **Any mode**: a 15% chance of a Parts Reward Box for a finished match with a kill (the sources don't list this per
  mode; it's the game's "Game Result Reward", and the chance is in that file).

### Any item, by its number

[**The list of every item of the game**](docs/wiki/Home.md), 3,818 of them, with its ID and name. In the chat of the lobby or of
a room, `/additem <ID> <amount> <days>` puts one in your inventory (`/additem 14` is the AWP, forever). In a match you host,
`give <ID>` in the console, after `sv_cheats 1`, puts that weapon in your hands.

### Server plugins and the "Other" modes

In *Create Room*, the last tile of the mode list, **Other**, opens a page with modes made with
[AMX Mod X](mod/amxx/README.md) plugins: One in the Chamber, Juggernaut, Weapon Roulette, Scouts & Knives, Headhunter,
Vampire and Explosive Finish. **Gun Deathmatch: FFA** is there too: Gun Deathmatch without teams, with its weapon sets. The plugin runs in the host's game, so the players who join don't need anything else. To use plugins of your own in the matches you host, turn on
**Server plugins (AMX Mod X)** in the launcher, under **More**.

**Would you like to make one?** [The tutorial](docs/plugins-tutorial.md) starts from nothing: your first plugin in five minutes,
then a game mode of your own in the *Other* section, and how to bring one from Counter-Strike 1.6. When it's done,
[send it to us](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues/new?template=plugin_submission.yml): we read it,
compile it and play it, and if it fits it comes with the mod. If you only have the idea,
[ask for it](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues/314).

### Gift codes

Each account can use each code once: in the game's Coupon window, in the shop page (**Redeem code**, top right) or
with `/redeem <code>` in the lobby chat, in any case and with or without spaces.

- **Stop Killing Games**: 5 of every decoder in the game.
- **Welcome**: 3 Point Coupons (100 points each), M1911 A1 (permanent), MP7A1 Unicorn (90 days), MG42 (permanent),
  15 Bingo Tickets and 5 Advanced Decoders.
- **1000DOWNLOADS**: 10 Transcendence Decoders, AK-47 60R, M2, Brick Piece V2, AKM and M4A1 CSOGS Edition,
  Natasha, Walter, Spade, Michaela, 3 Point Coupons Lv. 2, a weapon enhancement reward box, 20 Large Medical Kits and
  Double UP + Zombie Mode Double UP (10 days).
- **NOP2W**: a Snowflake Transcendence Class Box, a Rare Decoder Supply Box (15 days), Weapon Paint Decoders, Point
  Coupons, a Maverick Points Voucher, a Jackpot Point Box, StG44 Gold Edition, Elegant Mosin-Nagant, BALROG-I,
  VULCANUS-9 and 40 random decoders.
- **5000DOWNLOADS** (thank you!): Tiger Tattoo, Corps 1 Armband, CSO Pendant, a Transcendence Decoder Supply Box
  (30 days), an Epic Decoder Ticket (15 days), Paint Reset Blueprints, Fernando, Criss, Point Coupons, PP-19 Bizon
  Splash, JANUS-3, Infinity Black and 40 random decoders.
- **HAPPYHOLIDAYS** (Christmas 2026): M95 Xmas Edition, Winchester M1887 Xmas Edition, the Santa Light and Heavy Zombie
  skins, a Christmas Hat Set, Christmas Stocking, Snowman Mask and Snowflake Hat, 5 Point
  Coupons (100 points each), 10 Rare Decoders and 15 Weapon Paint Decoders.
- **10000DOWNLOADS** (thank you!): 5 All-Star Decoders, 10 Weapon Paint Decoders, 5 Rare Decoders, 10 Top 50
  Premium Decoders, 5 of every Zombie Scenario add-on, Dominique, an Epic Decoder Ticket (15 days), Norse Sting Finger,
  the Last Man Standing Skill Perk, the CSN Black Nameplate, AK-47 60R, AK-74U, Galil Maverick, M1918 BAR, MP7A1
  Extended Mag and 10 Point Coupons.

Advanced Decoders aren't sold in the game's
shop; the shop page's Supply Depot sells them for 60 medals each.

### Antivirus warnings

The launcher and the mod's programs are new, unsigned and downloaded by few people, which is what makes antivirus
programs suspicious of them (Microsoft Defender's `Wacatac.B!ml` and Malwarebytes' `MachineLearning/Anomalous` are
machine-learning guesses, not a known threat). Everything is built from the source in this repository:

- **The launcher** downloads the mod from this repository's releases, patches your game (with a backup of every file),
  adds the hosts block (the only thing it asks administrator rights for) and starts the local server and the game.
- **botassist.asi** is loaded by the game (the bots' AI); **CSNZ_Server.exe** is the local server;
  **CSNZ-SteamBridge.exe** carries Online play through Steam; **nartool.exe** reads the pictures out of your game's
  own files with the game's `FileSystem_Nar.dll`, only when you extract the pictures.

There's no need to turn your antivirus off. If it stops one of them:

1. Restore it from the antivirus' quarantine (or, in the launcher, **Download the mod again**: the launcher notices
   when one of the mod's programs is gone and offers it).
2. Add two folders as exceptions: the launcher's folder (with `mod\` inside) and the game's `Bin` folder. In Windows
   Security: *Virus & threat protection > Manage settings > Exclusions > Add or remove exclusions > Add an exclusion >
   Folder*. **More > Antivirus warnings: is this safe?** in the launcher shows both folders with a Copy button, opens
   Windows Security and opens this launcher's VirusTotal page (by its SHA-256, nothing is uploaded).
3. Tell us which antivirus and which file: we report them as false positives to the vendor.

It may also take one of the game's own files that the mod changes (`hw.dll`, `GameUI.dll`...). The launcher notices when
it starts and with **Play**, and puts them back from the copy it made before changing them.

### Reporting a problem

> **Careful with "fixes" in the comments:** people with throwaway accounts answer reports with a command to paste in PowerShell.
> It's malware, and players have fallen for it. Nobody from this project will ask you for that. Only
> [ElSerbe](https://github.com/ElSerbe) and [ItsYuriil](https://github.com/ItsYuriil) speak for it: click the name above the
> comment, and it has to open one of those two pages.

Something doesn't work? In the launcher: **Logs > Report a problem on GitHub...** (also in **More**). It opens the
[problem form](https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/issues/new?template=bug_report.yml)
with your versions filled in and gets your logs ready to paste or drag in (you need a free GitHub account). Prefer to
talk? Ask on [Discord](https://discord.gg/fjxubwyhYv).

The logs help a lot. For a problem that's hard to catch:

1. Turn on **Detailed logs** under the game's folder (the local server and the Steam bridge log every packet; turn it
   off again afterwards, the files get bigger).
2. Play until the problem happens, then close the game.
3. **Logs > Copy the last session's logs** puts everything in the clipboard: the launcher, the Steam bridge, the
   local server and the game (`Bin\Error.log`, `botassist.log`). The same text is in `mod\logs\last-session.txt`.

## Authors

- **ItsYuri** ([ItsYuriil](https://github.com/ItsYuriil)): the offline port and rework: bot AI, game modes, items,
  shop, missions, gameplay, new features and quality of life. Discord: https://discord.gg/fjxubwyhYv.
  Enjoying it? Support the development on Patreon: https://patreon.com/ltsYuri
- The local server is based on [JusicP/CSNZ_Server](https://github.com/JusicP/CSNZ_Server) by Jusic, Hardee,
  NekoMeow, Smilex_Gamer and xRiseless.

### Thanks

- **KittehKun**: the idea for the Zombie Classic fix (zombie bots coming back, rounds that end; v1.1.46).
- **EfeDursun125** ([CS-EBOT](https://github.com/EfeDursun125/CS-EBOT)): the ideas behind the Zombie Escape bots' defences
  (humans holding spots together at a door) and their escape paths scored by the danger (no code taken).
- **Jazz Ranka**, for the idea of the tracers, the legs, the combos and the bodies that burst, and for showing us the plugins for
  Counter-Strike 1.6 they come from: *Advanced Tracers* by Ivan (from OLO's), *Showing feet* by Fai, *ComboSprites* by Chrescoe1
  and *Gore* by JTP10181. They're written again here, as part of the mod.
- **jamesontucker** ([Loner-Strike](https://github.com/jamesontucker/Loner-Strike), offline Counter-Strike with bots that
  play like people): the mistakes of the game's own bots found and put right, nobody sidestepping off a beam (adapted from
  the MIT code of its [ReGameDLL_CS](https://github.com/jamesontucker/ReGameDLL_CS) fork:
  `mod/tools/botassist/narrow_footing.inl`), and the ideas of each bot keeping to its own side of the way, of looking for a
  map's missing models before playing it, of reports with no private data in them and of which links up a wall may be real.

## Making a release

1. Build what Git doesn't keep: `botassist.asi` (`mod/tools/botassist/README.md`), `CSNZ_Server.exe`
   (`mod/server/README.md`) and `nartool.exe` (`mod/tools/nartool/build.cmd`).
2. Raise `mod/VERSION`, commit, then `python mod/tools/release/build_release.py`. With `CSNZ_SIGN_CERT` set to a code
   signing certificate's thumbprint it signs our programs first (see the script's header).
3. `gh release create v<version> dist/CSNZ-Revived-<version>.zip dist/CSNZ-Revived-Launcher.exe`. Launchers up to
   v1.1.30 only take a zip named `CSNZ-Offline-Revived-*.zip`, which releases no longer have since v1.1.41: their
   players download `CSNZ-Revived-Launcher.exe` once by hand. A launcher still named
   `CSNZ-Offline-Revived-Launcher.exe` renames itself when it starts (and fixes its desktop shortcut).

The launcher compares the release's tag with `mod\VERSION` (and with its own version) to offer the update.

## License

This project's own work is licensed under [Creative Commons Attribution-NonCommercial-NoDerivatives 4.0 International](LICENSE)
(CC BY-NC-ND 4.0). In short: you may use and share it, with credit, for non-commercial purposes only, but you may not
modify it, or share modified versions, without explicit written permission from the author (ItsYuri). Ask first:
https://discord.gg/fjxubwyhYv

Parts that come from others keep their own licenses: the local server's base is [JusicP/CSNZ_Server](https://github.com/JusicP/CSNZ_Server)
(GPL-3.0), the Goldberg Steam Emulator is LGPL v3,
`narrow_footing.inl` is adapted from [ReGameDLL_CS](https://github.com/jamesontucker/ReGameDLL_CS) (MIT, see
`LICENSE-ReGameDLL_CS.txt` beside it), and the game's files and Nexon's trademarks are not part of this project.
