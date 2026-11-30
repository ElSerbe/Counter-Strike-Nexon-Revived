# botassist AI roadmap: lifelike bots (SAIN-style)

The aim: bots that play like people in every mode, the way SPT's SAIN mod (Solarint) does for Tarkov and Incursion
Red River does for its AI.

**Reference**: SAIN, https://github.com/Solarint/SAIN (C#, Unity / SPT's bot framework). Read it for ideas before each
phase: how it models hearing, suppression, searching, squads and personality settings. Don't copy its code: a different
engine and language, and its license hasn't been checked; design our own on botassist's code. Personalities first, then perception, memory, movement, team play, mode by mode. This file
is the plan and the record of what's done; each phase is one `/goal`, ending in a recorded playtest with numbers.

## Where things are

- **Code**: `mod/tools/botassist/` (one translation unit, `botassist.cpp` including the `.inl` files).
  - `personality.inl`: six traits per bot from its name (aggression, caution, patience, teamwork, aim, reaction),
    `PersonalityOf`, `PsBold`, `PsAim` (scales the room skill's aim), `PsWhy`, the match summary, console
    `ai_personality`, `ai_personalities`, `ai_why`, `ai_summary`.
  - `pvp_mixed.inl`: mixed control in game mode 0 (bomb defusal, hostage rescue). The game's own AI keeps strategy and
    movement; botassist takes the view and trigger when an enemy is in view or remembered. Perception (`PvpSpotTime`,
    `PvpSeen`), memory, plans after losing sight (`PvpPlan`: hold, wait, follow, push, flank; holds escalate), fight
    footwork, difficulty tiers (`PvpTier`), the game's trigger held with a gun in hand, console `ai_show`, `ai_look`.
  - `ai_record.inl`: `ai_record [demo|0]` writes `Bin/botassist_rec_<map>_<hhmmss>.csv` (4 rows/s per bot and player)
    and optionally a game demo.
  - `gen_ai_record.py`: draws a recording over its map (paths.png, frames, summary.txt). Needs the map's `.nav` and
    `.bsp` (extract with `export_shop_assets.run_nartool`, NARTOOL = the launcher's `mod/tools/nartool/nartool.exe`,
    `CSNZ_GAME=F:\SteamLibrary\steamapps\common\CSNZ`).
  - `analyze_ai_record.py`: hold vs push time, standoffs and how they break, shots standing (pass several recordings to
    compare).
  - `modes/zombie_shelter*.inl`: Zombie Shelter (falls back, roams, helps teammates, group raids, deadcity raid lanes).
  - `ApplyRoomSkill` (botassist.cpp): personality written into the game's own bots' BotProfile (+0x04 aggression,
    +0x08 skill, +0x0c teamwork, +0x64 reaction, +0x68 attack delay; confirmed in mp.dll's BotProfile.db parser).
- **Build**: `mod/tools/botassist/build.cmd` (MSVC x86). Call it with its full Windows path from bash
  (`cmd //c "E:\\Git Repos\\...\\build.cmd"`); `grep -c " error "` on the output. Install by copying `botassist.asi`
  to `C:\Users\zhunt\Desktop\Games\CSNZ Revived\mod\tools\botassist\`; the launcher's Play copies it into the game
  (`F:\SteamLibrary\steamapps\common\CSNZ\Bin`), so a change needs a relaunch.
- **Logs** (game Bin folder): `botassist.log` (incl. a `pvp mixed control:` summary each minute), `botassist_ai.log`
  (needs `ai_debug 1`: spots, plans, forgets), `botassist_crash.log`.
- **Branch**: `local/v1.1.58-bot-personalities` on the fork (KittehKun), stacked on PR #78
  (`local/v1.1.58-shelter-pvp`). No PR yet. Commits carry no AI signature.

## Test routine (every phase)

1. Relaunch from the launcher (loads the new `.asi`). Map `de_vertigo` (bomb defusal, mode 0), bots on both teams;
   `cs_italy` for hostage rescue.
2. Console: `ai_debug 1`, `ai_show 1`, `ai_look 1`, `ai_record demo`; play 2-3 rounds; `ai_record 0`.
3. Analyse: `analyze_ai_record.py` against the previous recording, `gen_ai_record.py` for frames, the minute summaries
   and errors in `botassist.log`, nothing new in `botassist_crash.log`. Objectives must keep working (bombs planted and
   defused, hostages rescued).

## Done

- Personalities (all modes), personality in the game bots' BotProfile, the room's difficulty kept as the base.
- Zombie Shelter: fall-back lines, roaming, helping teammates, group raids, raid lanes on zsh_deadcity_pvp.
- Mixed control in bomb defusal and hostage rescue: perception (distance, stillness, darkness via the player's
  light_level at entvars +0x134, firing, reaction trait, difficulty), memory, plans on losing sight with escalation and
  jiggle-peeks, feet planted while firing with a counter-strafe, bursts at range, the game's trigger always held with a
  gun, line of sight to chest, head or legs.
- Difficulty tiers: noticing x1.5 (Easy) .. x0.7 (Elite), memory x0.7 .. x1.19; strafing from Fair, counter-strafe and
  pre-fire from Hard, flanking from Normal.
- Tools: ai_show, ai_look, ai_record, gen_ai_record.py, analyze_ai_record.py.

Last measured (de_vertigo, 3 rounds): hold : push time 5.6 : 1 (was 14.8 : 1), standoffs broken 8 of 12 (was 5 of 15),
botassist's sustained shots 93% standing, the game's trigger held 30-73 times a minute. Difficulty tiers: built, not yet
playtested.

## Built, waiting for the batch playtest (2026-11-29)

Phases 1-6 below were built in one go (commits 13f0299, fa2a7c4, a26868a, 8bc563b, bc24208, b9cd95a), each with 0
build errors, to be playtested together. What each logs (botassist.log minute summary, botassist_ai.log with
ai_debug) and records (ai_record: plan names, supp/conf/tilt/stress columns) is in its commit message. Not measured yet:
fill in the numbers here after the batch test, then fix what the data shows.

### Performance with 32 bots (cs_estate_child, 2026-11-29)

botassist's time in the bot move hook, a fight minute: 600-680 ms a second at first (every enemy traced every command,
against every entity) → 193-276 with a field of view and the full look at most 12 times a second → 13-31 with lines of
sight traced against the world only and far unnoticed enemies looked at 4 times a second (58f1119). The minute summary's
`time (ms a second)` line splits the mixed control: look 8.2, rest 6.3, trade and grenade watch 0.1 each.

## Phases (in order)

1. **Hearing and searching.** Bots hear footsteps (running, not walking/crouching), gunfire (by weapon loudness, with
   distance), reloads and the bomb being planted/defused; a heard enemy becomes a "heard" memory (a position with
   uncertainty, no line of sight): turn to it, pre-aim it, and by personality investigate (aggressive), hold the angle
   (careful) or tell the team (team players). When a memory fades, a short search: check the nearest angles around the
   last spot or the likely next one, instead of handing straight back. Difficulty scales hearing range and how exact the
   heard position is. Done when: a recording shows bots turning to and investigating sounds (count heard events,
   investigations, searches), with objectives still working.
2. **Suppression and cover.** Being shot at near (bullets passing within a radius, hits) raises suppression: aim error
   up, a flinch, careful bots duck or step back. Reload, and fall back when hurt, behind the nearest cover (a nav spot
   out of the enemy's line of sight) rather than in the open. Done when: a recording shows reloads in cover vs in the
   open, suppressed bots missing more, fewer deaths while reloading.
3. **Team play and moods.** Callouts: a bot that spots someone shares the position with teammates near (a memory for
   them, with the radio message, rate-limited as today). Trades: a teammate dying near makes team players push the
   killer. Lasting moods: confidence (kills, won fights) and tilt (deaths) shift a bot's play within a match; stress
   (low health, outnumbered, the bomb ticking) makes aim shakier and choices faster. Done when: a recording shows shared
   spots used, trades, and mood changing behaviour over a match.
4. **Grenades.** botassist throws: a flashbang or HE at a remembered held position (aggressive pushing), a smoke to cross
   a sightline (careful); reacts to incoming grenades (moves away from an HE, turns from a flash). Done when: grenade
   throws and reactions appear in a recording, and objectives still work.
5. **Mixed control in more modes.** Deathmatch and team deathmatch (and other modes run by the game's own AI) get the
   same mixed control, perception and memory as mode 0. Done when: a recording in each shows the same metrics as
   de_vertigo.
6. **Mode strategy by personality.** Bomb defusal: CTs split between sites by personality instead of stacking one
   (careful ones anchor, aggressive ones push for information), Ts' entries led by the bold. Zombie Escape: careful
   bots hang back at holds. Done when: a recording shows the split and the entries.

### After the batch test (2026-11-29, cs_estate_child, 32 bots)

- Grenades: the game's AI threw none because no bot carried any. botassist now supplies about 30% of bots a round
  (15% at aggression 0 .. 45% at 1; the buy commands rarely take, so the rest are given) and throws itself: a flash or
  HE before a push, a smoke on a careful hold, one per team in 3 s, the pin waited for. First minute: 7 throws let go,
  13 more by the game's AI now that bots carry grenades, 15 bots blinded. 12-21 throws a minute find no clear arc
  (low ceilings).
- Fixed: the frame hook faulted every second once bots threw their last grenade (SfActiveClass read the gone item).
- Breakables in the way (func_breakable *183/*186: 460 stuck reports a match) are shot open by bots botassist moves.

## Next phases (7-9: map awareness and round sense)

Rule for all of them: decide once per map, round or event, never add traces every frame. The look is about 8 ms a
second with 32 bots; the minute's `time (ms a second)` line must stay near that.

7. **Checking corners.** Read the .nav's hiding spots (and sniper spots / approach areas, CS:CZ nav v5) once per map.
   A bot moving (the game's AI or a plan) with nobody in sight glances at the nearest spots it hasn't cleared yet
   (within ~1200 u, in front of it), clearing each one it has looked at. No traces beyond the look's. Done when: a
   recording shows bots' view turning to corners on the move (count spots checked per minute), with no rise in the
   look's time.
   *Built 2026-11-30, waiting for the playtest*: the .nav's hiding spots read with the mesh (de_vertigo: 371);
   `PvpCorner` in pvp_mixed.inl, only while the game's AI moves the bot and nobody is known. Logs: `N hiding spots on
   <map> for checking corners` at map load; each minute `corners: N glances, N cleared by walking past, N not in sight
   when chosen, N left to a teammate`; the `time` line has a `corners` part; ai_debug logs each glance; ai_record's
   plan column shows `check corner`.
8. **Death spots.** A per-match list of where players died and where the killer stood. Bots near one slow down and
   pre-aim the killer's spot, bold ones flash it, careful ones prefer another way (a path cost, like the blocked links).
   Updated on deaths only. Done when: the log shows death spots used (pre-aims, flashes, ways changed).
9. **Round sense.** Economy (save when poor, buy together, fewer grenades on a save), CT retakes grouping before going
   in, Ts holding angles on the planted bomb instead of wandering. Decided once a round. Done when: a recording shows
   saves, grouped retakes and post-plant holds on de_vertigo.

## Loose ends (not part of a phase)

- The old "exception 0xC0000005 in the frame hook" that sometimes coincides with a bomb plant (seen on earlier days too).
- Issue #33: botassist's crash dump writer leaves 0 KB files when the crash is in the driver; the launcher doesn't
  collect `%LOCALAPPDATA%\CrashDumps`.
- Server: blank item-expiry notices (OnMinuteTick removes timed items without logging which).
- Defender flags the launcher (`Trojan:Script/Wacatac.B!ml`, a machine-learning false positive): a folder exclusion
  fixes it locally; code-signing or a README note for players.
- A PR for this branch once #78 is merged.
