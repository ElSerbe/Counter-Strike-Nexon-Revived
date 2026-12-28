// Rounds of one life for the modes of the "Other" section (Counter-Strike Nexon: Revived, GPL 3 or later). They are played over
// Team Deathmatch, that has none: who dies waits, watching, and at the end everybody comes back.
//
// The mode calls rounds_begin("Its name", <seconds to get ready>, <seconds of a round>, <rounds to win>) in plugin_init, has csnz_modes
// included first, and the functions below. The rounds are those of the room (its line in modes.txt has the list), and the number here is
// for a room without one. One more argument, true: they are the rounds of the whole match, for the modes where a side wins nothing.
//   round_roles()             before everybody spawns: sides (put_in_side)
//   round_arm(id)             somebody spawned: their weapons
//   round_go()                the time to get ready is over
//   round_second(left)        each second of the round
//   round_late()              the time of the round is over: round_over(...)
//   round_look(id, line[], len)  what somebody's screen says under the clock
// and ends a round with round_over(the side that wins or 0, "what it says").
#if defined _csnz_rounds_included
	#endinput
#endif
#define _csnz_rounds_included

#include <csnz_bots>

enum { R_GATHER, R_READY, R_PLAY, R_OVER }
new g_round, g_roundState, g_roundLeft, g_roundReady, g_roundTime, g_roundName[32], g_roundWins[3], g_roundDead[33]
new bool:g_roundHidden // the clock isn't shown
new g_roundUsual, bool:g_roundPlayed

stock rounds_begin(const name[], ready, time, usual = 7, bool:played = false)
{
	g_roundUsual = usual
	g_roundPlayed = played
	copy(g_roundName, charsmax(g_roundName), name)
	g_roundReady = ready
	g_roundTime = time
	RegisterHam(Ham_Spawn, "player", "rounds_back", 0, true)
	RegisterHam(Ham_Spawn, "player", "rounds_spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "rounds_killed", 1, true)
	set_task(0.5, "rounds_hold", 0, "", 0, "b")
	set_task(1.0, "rounds_watch", 0, "", 0, "b")
}

public client_putinserver(id)
	g_held[id] = g_roundState == R_PLAY

public client_disconnected(id)
	g_held[id] = false

public rounds_back(id)
	return g_held[id] && pev(id, pev_deadflag) != DEAD_NO ? HAM_SUPERCEDE : HAM_IGNORED

public rounds_hold()
	for (new id = 1; id <= MaxClients; id++)
		if (g_held[id] && is_user_connected(id) && !is_user_alive(id))
			stay_dead(id)

public rounds_spawned(id)
{
	if (!is_user_alive(id))
		return
	if (g_held[id] && g_roundState == R_PLAY)
		set_task(0.1, "rounds_leave", id)
	else
		set_task(0.25, "rounds_arm", id)
}

public rounds_leave(id)
	if (is_user_alive(id) && g_held[id] && g_roundState == R_PLAY)
	{
		user_silentkill(id)
		client_print_color(id, print_team_default, "^4[%s]^1 You play from the next round.", g_roundName)
	}

public rounds_arm(id)
	if (is_user_alive(id))
		round_arm(id)

public rounds_killed(id)
{
	g_roundDead[id] = 0
	if (g_roundState == R_PLAY || g_roundState == R_READY)
	{
		g_held[id] = true
		stay_dead(id)
	}
	set_task(0.1, "rounds_scores")
}

// (in Team Deathmatch a kill is a point of the side: here a round is)
public rounds_scores()
	set_team_scores(g_roundWins[1], g_roundWins[2])

// somebody changes sides, without dying
stock put_in_side(id, side)
	if (get_user_team(id) != side)
		cs_set_user_team(id, side == 1 ? CS_TEAM_T : CS_TEAM_CT, CS_NORESET) // (they keep their character)

stock bool:playing(id)
	return is_user_connected(id) && 1 <= get_user_team(id) <= 2

stock count_side(side, bool:alive)
{
	new num
	for (new id = 1; id <= MaxClients; id++)
		if (playing(id) && (!side || get_user_team(id) == side) && (!alive || is_user_alive(id)))
			num++
	return num
}

stock round_over(winner, const text[], any:...)
{
	if (g_roundState != R_PLAY)
		return
	new line[160]
	vformat(line, charsmax(line), text, 3)
	g_roundState = R_OVER
	g_roundLeft = 6
	if (winner)
		g_roundWins[winner]++
	rounds_scores()
	tell(0, 120, 255, 120, 0.24, 5.0, "%s", line)
	replace_all(line, charsmax(line), "^n", " ") // (the chat has one line)
	client_print_color(0, print_team_default, "^4[%s]^1 %s", g_roundName, line)
	if (match_decided(g_matchPlayed ? g_round : max(g_roundWins[1], g_roundWins[2])))
	{
		if (g_matchPlayed)
			client_print_color(0, print_team_default, "^4[%s]^1 That was the last round.", g_roundName)
		else
			client_print_color(0, print_team_default, "^4[%s]^1 The match is for the %s: %d - %d.", g_roundName, winner == 1 ? "Terrorists" : "Counter-Terrorists", g_roundWins[winner], g_roundWins[3 - winner])
	}
}

rounds_new()
{
	g_round++
	arrayset(g_held, false, sizeof g_held)
	round_roles()
	for (new id = 1; id <= MaxClients; id++)
		if (playing(id))
		{
			if (is_user_alive(id))
				strip_user_weapons(id)
			ExecuteHamB(Ham_CS_RoundRespawn, id)
		}
	rounds_things()
	g_roundState = R_READY
	g_roundLeft = g_roundReady
	rounds_scores()
}

// what the last round broke or opened goes back
stock rounds_things()
{
	static const KINDS[][] = { "func_breakable", "func_door", "func_door_rotating", "func_button", "func_rot_button", "func_wall_toggle",
		"momentary_door", "momentary_rot_button", "func_vehicle", "multi_manager", "trigger_multiple", "trigger_once", "func_pushable", "env_fire" }
	for (new i = 0; i < sizeof KINDS; i++)
	{
		new e = -1
		while ((e = engfunc(EngFunc_FindEntityByString, e, "classname", KINDS[i])) > 0)
			if (pev_valid(e) == 2)
				ExecuteHamB(Ham_CS_Restart, e)
	}
}

public rounds_watch()
{
	if (g_roundState != R_GATHER) // (by then the room's limit is in its place)
		match_rounds(g_roundUsual, 21, g_roundPlayed)
	switch (g_roundState)
	{
		case R_GATHER:
		{
			if (++g_roundLeft > 4 && count_side(0, false) > 1)
				rounds_new()
		}
		case R_READY:
		{
			if (--g_roundLeft <= 0)
			{
				g_roundState = R_PLAY
				g_roundLeft = g_roundTime
				for (new id = 1; id <= MaxClients; id++)
					g_held[id] = playing(id) && !is_user_alive(id) // (who came in late, too)
				round_go()
			}
		}
		case R_PLAY:
		{
			if (--g_roundLeft <= 0)
				round_late()
			else
				round_second(g_roundLeft)
		}
		case R_OVER:
		{
			if (--g_roundLeft <= 0)
				rounds_new()
		}
	}
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		if (g_held[id] && !is_user_alive(id) && ++g_roundDead[id] > 3)
			watch_another(id)
		if (g_roundHidden || g_roundState == R_OVER)
			continue
		new line[160]
		round_look(id, line, charsmax(line))
		set_hudmessage(255, 200, 60, -1.0, 0.08, 0, 0.0, 1.3, 0.0, 0.2, TEXT_TOP)
		if (g_roundState == R_GATHER)
			show_hudmessage(id, "Waiting for the players...")
		else if (g_roundState == R_READY)
		{
			new number[40]
			round_number(g_round, number, charsmax(number))
			show_hudmessage(id, "%s^nGet ready: %d:%02d^n%s", number, g_roundLeft / 60, g_roundLeft % 60, line)
		}
		else
			show_hudmessage(id, "%d:%02d^n%s", g_roundLeft / 60, g_roundLeft % 60, line)
	}
}

// who it is this time, by turns: whoever hasn't been for longest (a person before a bot when it's the same)
new g_roundTurn[33]
stock next_of(bool:taken[33])
{
	new best, Float:value = 1.0e9, Float:v
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!playing(id) || taken[id])
			continue
		v = float(g_roundTurn[id]) + random_float(0.0, 0.5) + (is_user_bot(id) ? 0.4 : 0.0)
		if (v < value)
			value = v, best = id
	}
	if (best)
	{
		taken[best] = true
		g_roundTurn[best] = g_round
	}
	return best
}

// holding the key is enough to jump again and again, and it doesn't tire (the maps of jumps)
stock hop(id)
{
	if (!is_user_alive(id) || !(pev(id, pev_button) & IN_JUMP) || !(pev(id, pev_flags) & FL_ONGROUND))
		return
	set_pev(id, pev_oldbuttons, pev(id, pev_oldbuttons) & ~IN_JUMP)
	set_pev(id, pev_fuser2, 0.0)
}

stock Float:middle_of(e, Float:at[3])
{
	new Float:a[3], Float:b[3]
	pev(e, pev_absmin, a)
	pev(e, pev_absmax, b)
	for (new i = 0; i < 3; i++)
		at[i] = (a[i] + b[i]) / 2.0
	return get_distance_f(a, b)
}
