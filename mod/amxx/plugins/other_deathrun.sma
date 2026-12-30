// Deathrun: one Terrorist has the buttons of the map's traps, and everybody else has to run through them, reach the end and get even.
// One life a round, and another one with the buttons each round. Everybody jumps again and again while the key is held, with no top
// speed, and whoever has the traps runs at double speed (both asked for after the event of 2026-12-27).
// It's the classic of the deathrun_ maps, written from scratch.
// The AI players run the way people have found (csnz_trail.inc): the ones of deathrun_temple and deathrun_crash_egypt come from that event.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#define TRAIL_ON_FOOT
#define TRAIL_GATES
#include <csnz_modes>
#include <csnz_rounds>

new g_mapname[64]
#include <csnz_trail>

new const RUNNER[][] = { "weapon_knife", "weapon_usp" }
new const MASTER[][] = { "weapon_knife" }
const MAX_TRAPS = 40
const Float:MASTER_SPEED = 500.0 // (with a knife the rest run at 250)

new g_trap[MAX_TRAPS], Float:g_button[MAX_TRAPS][3], Float:g_place[MAX_TRAPS][3], Float:g_ready[MAX_TRAPS], g_traps
new bool:g_master[33], g_one, Float:g_noticed, g_next = -1
new bool:g_there[33] // an AI player that is as far as anybody has got
new Float:g_end[3], Float:g_start[33] // when each AI player sets off: one after another, not all under the first trap

public plugin_init()
{
	register_plugin("Other: Deathrun", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	for (new i = 0; i < sizeof GOALS; i++)
		create_cvar(GOALS[i], "")
	bots_ready()
	rounds_begin("Deathrun", 5, 240)
	set_pcvar_num(create_cvar("csnz_hop", "0"), 2) // (botassist does it, in every player's game too: jump_rules.inl)
	set_pcvar_num(create_cvar("csnz_pass_mates", "0"), 1) // (nobody shuts a way for the rest)
	set_cvar_num("sv_maxspeed", floatround(MASTER_SPEED) + 20) // (the game writes its own, 390, at each match)
	register_forward(FM_PlayerPreThink, "hop")
	RegisterHam(Ham_CS_Player_ResetMaxSpeed, "player", "run_fast", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	set_task(1.0, "find_traps")
	set_task(0.25, "press", 0, "", 0, "b")
	get_mapname(g_mapname, charsmax(g_mapname))
	trail_begin()
	RegisterHam(Ham_Killed, "player", "got_even", 1, true)
}

public plugin_end()
{
	trail_end()
	forget_all()
}

// a runner who gets the one with the traps by hand has been through the whole map
public got_even(id, who)
	if (g_roundState == R_PLAY && g_master[id] && 1 <= who <= MaxClients && g_trailOn[who])
	{
		new Float:a[3], Float:b[3]
		pev(id, pev_origin, a)
		pev(who, pev_origin, b)
		if (get_distance_f(a, b) < 120.0)
			trail_done(who)
	}

public foot_lost(id, bool:end)
	g_there[id] = end && !g_way_whole

// A door has been shut for long with runners before it, and only whoever has the traps could open it: it opens, or nobody would get any farther
public foot_shut(door)
{
	static Float:last
	new name[64], what = -1, Float:now = get_gametime()
	pev(door, pev_targetname, name, charsmax(name))
	if (!name[0] || (last <= now && now < last + 10.0))
		return
	last = now
	while ((what = engfunc(EngFunc_FindEntityByString, what, "targetname", name)) > 0)
		ExecuteHamB(Ham_Use, what, door, door, 3, 0.0)
	for (new i = 0; i < g_traps; i++) // (and an AI player with the traps doesn't shut it at once)
	{
		new target[64]
		pev(g_trap[i], pev_target, target, charsmax(target))
		if (equal(target, name))
			g_ready[i] = now + 15.0
	}
}

// ---- the traps: a button each, and what it moves

public find_traps()
{
	new Float:t[3], Float:ct[3]
	if (!start_of("info_player_deathmatch", t) || !start_of("info_player_start", ct))
		return
	g_end = t
	static const KINDS[][] = { "func_button", "func_rot_button" }
	new name[64]
	for (new k = 0; k < sizeof KINDS; k++)
	{
		new e = -1
		while (g_traps < MAX_TRAPS && (e = engfunc(EngFunc_FindEntityByString, e, "classname", KINDS[k])) > 0)
		{
			pev(e, pev_target, name, charsmax(name))
			if (!name[0])
				continue
			middle_of(e, g_button[g_traps])
			g_place[g_traps] = g_button[g_traps]
			new what = -1
			while ((what = engfunc(EngFunc_FindEntityByString, what, "targetname", name)) > 0)
			{
				static kind[32]
				pev(what, pev_classname, kind, charsmax(kind))
				if (equal(kind, "multi_manager") || !(pev(what, pev_model)))
					continue
				middle_of(what, g_place[g_traps])
				break
			}
			g_trap[g_traps++] = e
		}
	}
	server_print("[Deathrun] %d switches", g_traps)
}

bool:start_of(const kind[], Float:at[3])
{
	new e = engfunc(EngFunc_FindEntityByString, -1, "classname", kind)
	if (e <= 0)
		return false
	pev(e, pev_origin, at)
	return true
}

// ---- the rounds

public round_roles()
{
	new bool:taken[33], masters = count_side(0, false) > 16 ? 2 : 1
	arrayset(g_master, false, sizeof g_master)
	bots_forget()
	g_next = -1
	for (new i = 0; i < masters; i++)
	{
		g_one = next_of(taken)
		if (g_one)
			g_master[g_one] = true
	}
	for (new id = 1; id <= MaxClients; id++)
		if (playing(id))
			put_in_side(id, g_master[id] ? 1 : 2)
}

public round_arm(id)
{
	g_foot[id] = g_there[id] = false
	g_trailOn[id] = !g_master[id] && !is_user_bot(id)
	if (g_roundState == R_PLAY && !g_master[id] && is_user_bot(id)) // (put back at the start in the middle of a round)
		g_start[id] = get_gametime() + random_float(0.5, 6.0)
	trail_new(id)
	if (g_master[id])
	{
		keep_weapons(id, MASTER, sizeof MASTER)
		tell(id, 255, 120, 80, 0.24, 6.0, "You have the traps, and double speed!^nPress the switches when they go by.")
	}
	else
	{
		keep_weapons(id, RUNNER, sizeof RUNNER)
		cs_set_user_bpammo(id, CSW_USP, 24)
		engclient_cmd(id, "weapon_knife")
		rules(id, "Deathrun", "Run to the end through the traps. One Terrorist sets them off. Hold jump to keep jumping.")
	}
	cs_set_user_armor(id, 0, CS_ARMOR_NONE)
	if (g_roundState == R_READY)
		set_user_maxspeed(id, 1.0)
}

public round_go()
{
	new Float:when = get_gametime()
	FOR_ALIVE(id)
	{
		ExecuteHamB(Ham_CS_Player_ResetMaxSpeed, id)
		if (!g_master[id] && is_user_bot(id))
		{
			g_start[id] = when
			when += random_float(1.0, 5.0)
		}
	}
}

// (each change of weapon gives them their speed again). A game asks for no more than its cl_*speed, 400 at first
public run_fast(id)
	if (g_roundState == R_PLAY && is_user_alive(id) && g_master[id])
	{
		set_user_maxspeed(id, MASTER_SPEED)
		if (!is_user_bot(id))
			client_cmd(id, "cl_forwardspeed %d;cl_backspeed %d;cl_sidespeed %d", floatround(MASTER_SPEED), floatround(MASTER_SPEED), floatround(MASTER_SPEED))
	}

public hurt(id, by, who)
	return g_roundState != R_PLAY || (1 <= who <= MaxClients && who != id && get_user_team(who) == get_user_team(id)) ? HAM_SUPERCEDE : HAM_IGNORED

// Only AI players are left, at the end of all they know of the map, for a while: there's nothing else to see until the time is over
bool:all_through()
{
	static since
	new bool:all = true
	FOR_ALIVE(id)
		if (get_user_team(id) == 2 && !g_there[id])
			all = false
	since = all ? since + 1 : 0
	if (since < 6)
		return false
	since = 0
	return true
}

public round_second(left)
{
	new runners = count_side(2, true), masters = count_side(1, true)
	if (!masters)
		round_over(2, "The runners win: the traps have nobody left!")
	else if (!runners)
		round_over(1, "The traps win: nobody got through.")
	else if (all_through())
		round_over(2, "The runners win: they got through!")
	send_bots()
}

public round_late()
	round_over(1, "The time is over: the traps win.")

public round_look(id, line[], len)
{
	new name[32]
	if (g_one && is_user_connected(g_one))
		get_user_name(g_one, name, charsmax(name))
	formatex(line, len, "Traps: %s   Runners: %d", name, count_side(2, true))
}

// ---- the AI players. The one with the traps goes where the next one is; the others run for the end

Float:away_of(const Float:a[3], const Float:b[3])
	return get_distance_f(a, b)

// how many runners are by a trap
near_trap(i, Float:reach)
{
	new num, Float:at[3]
	FOR_ALIVE(id)
		if (get_user_team(id) == 2)
		{
			pev(id, pev_origin, at)
			if (away_of(at, g_place[i]) < reach)
				num++
		}
	return num
}

send_bots()
{
	// the trap with runners by it that is ready, or the one they'll get to next
	new best = -1, Float:value = 1.0e9, Float:at[3], Float:v
	for (new i = 0; i < g_traps; i++)
	{
		if (g_ready[i] > get_gametime() + 2.0)
			continue
		v = 1.0e9
		FOR_ALIVE(id)
			if (get_user_team(id) == 2)
			{
				pev(id, pev_origin, at)
				v = floatmin(v, away_of(at, g_place[i]))
			}
		if (v < value)
			value = v, best = i
	}
	if (best != g_next)
	{
		g_next = best
		g_noticed = 0.0
	}
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id))
			continue
		if (g_master[id])
		{
			if (best >= 0)
				bot_goal(id, g_button[best], 70.0, 1)
		}
		else
		{
			if (get_gametime() < g_start[id])
			{
				pev(id, pev_origin, at)
				bot_goal(id, at, 60.0, 3)
			}
			else if (g_start[id] > 0.0 && trail_known())
			{
				g_start[id] = 0.0
				foot_start(id)
			}
			else if (g_foot[id] || g_there[id])
			{
				pev(id, pev_origin, at)
				bot_goal(id, at, 120.0, g_foot[id] ? 3 : 1)
			}
			else
				bot_goal(id, g_end, 200.0, 0)
		}
	}
}

// they press when somebody is by the trap, after what a person takes to see it
public press()
{
	if (g_roundState != R_PLAY || g_next < 0 || !is_user_alive(g_one) || !is_user_bot(g_one) || g_ready[g_next] > get_gametime())
		return
	if (!near_trap(g_next, 260.0))
	{
		g_noticed = 0.0
		return
	}
	if (!g_noticed)
	{
		g_noticed = get_gametime() + (random(5) < 3 ? random_float(0.15, 0.7) : random_float(1.2, 2.6)) // (now and then they're looking somewhere else)
		return
	}
	new Float:me[3], Float:away
	pev(g_one, pev_origin, me)
	away = away_of(me, g_button[g_next])
	if (get_gametime() < g_noticed || away > 900.0 || (away > 110.0 && get_gametime() < g_noticed + 2.0)) // (from a bit farther, if it can't get to it)
		return
	ExecuteHamB(Ham_Use, g_trap[g_next], g_one, g_one, 2, 1.0)
	g_ready[g_next] = get_gametime() + random_float(9.0, 16.0)
	g_noticed = 0.0
}
