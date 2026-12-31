// Capture the Flag: each side has its flag where it comes in. Take the other side's and carry it to yours, that has to be
// there. A flag falls where its carrier dies: the other side can take it up again, and its own sends it back by touching it.
// A capture is worth ten points and a kill one, on the match's own score.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

const CAPTURE = 10
const Float:TOUCH = 70.0
const RETURNS = 25     // seconds a flag that fell waits
const FLAG = 5530      // pev_iuser4 of ours
new const COLORS[3][3] = { { 220, 220, 220 }, { 255, 70, 40 }, { 60, 130, 255 } }
new const SIDES[3][] = { "nobody", "Terrorist", "Counter-Terrorist" }

new Float:g_home[3][3], Float:g_at[3][3], g_carrier[3], g_wait[3], bool:g_on
new g_points[3], g_entity[3], g_goal, g_job[33]
new const g_model[] = "models/voxel/common/common_a_flagani01.mdl" // (Studio's)
new bool:g_hasModel

public plugin_precache()
{
	precache_beam()
	g_hasModel = file_exists(g_model, true) != 0
	if (g_hasModel)
		precache_model(g_model)
}

public plugin_init()
{
	register_plugin("Other: Capture the Flag", "1.0", "Counter-Strike Nexon: Revived")
	ask_places()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	bots_ready()
	set_task(0.2, "look", 0, "", 0, "b")
	set_task(1.0, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

public spawned(id)
	if (is_user_alive(id))
		g_job[id] = random(100), rules(id, "Capture the Flag", "Take the other side's flag and bring it to yours. A capture is 10 points, a kill is 1.")

public client_disconnected(id)
	drop(id)

public killed(victim, killer)
{
	drop(victim)
	put_scores(1 <= killer <= MaxClients && killer != victim && get_user_team(killer) != get_user_team(victim) ? get_user_team(killer) : 0)
}

// (half way the game changes everybody's side and swaps the two scores: ours are swapped too, and the flags go home)
put_scores(scorer = 0)
{
	if (scorer)
		g_points[scorer]++
	new a = team_score(1), b = team_score(2)
	if (abs(a - g_points[2]) + abs(b - g_points[1]) < abs(a - g_points[1]) + abs(b - g_points[2]))
	{
		new other = g_points[1]
		g_points[1] = g_points[2]
		g_points[2] = other
		send_home(1)
		send_home(2)
	}
	set_team_scores(g_points[1], g_points[2])
}

// ---- the flags

// a side's flag stands where that side comes in: the middle one of its starting points, or where the first of them appeared
bool:find_home(team)
{
	new const CLASSES[3][] = { "", "info_player_deathmatch", "info_player_start" }
	new Float:spots[40][3], num, e = -1
	while (num < sizeof spots && (e = engfunc(EngFunc_FindEntityByString, e, "classname", CLASSES[team])) > 0)
		pev(e, pev_origin, spots[num++])
	if (!num)
	{
		FOR_ALIVE(id)
			if (num < sizeof spots && get_user_team(id) == team && (pev(id, pev_flags) & FL_ONGROUND))
				pev(id, pev_origin, spots[num++])
		if (!num)
			return false
	}
	new best, Float:least = 1.0e9
	for (new i = 0; i < num; i++)
	{
		new Float:sum
		for (new k = 0; k < num; k++)
			sum += get_distance_f(spots[i], spots[k])
		if (sum < least)
			least = sum, best = i
	}
	g_home[team] = spots[best]
	g_home[team][2] -= 20.0
	return true
}

send_home(team)
{
	g_carrier[team] = 0
	g_wait[team] = 0
	g_at[team] = g_home[team]
	stand(team)
}

stand(team)
{
	new e = g_entity[team]
	if (e && pev_valid(e))
		engfunc(EngFunc_SetOrigin, e, g_at[team])
}

make_flag(team)
{
	if (!g_hasModel)
		return
	new e = engfunc(EngFunc_CreateNamedEntity, engfunc(EngFunc_AllocString, "info_target"))
	if (!pev_valid(e))
		return
	engfunc(EngFunc_SetModel, e, g_model)
	set_pev(e, pev_solid, SOLID_NOT)
	set_pev(e, pev_movetype, MOVETYPE_NOCLIP)
	set_pev(e, pev_iuser4, FLAG)
	set_pev(e, pev_animtime, get_gametime())
	set_pev(e, pev_framerate, 1.0)
	look_of(e, kRenderFxGlowShell, COLORS[team], kRenderNormal, 20)
	g_entity[team] = e
}

drop(id)
	for (new team = 1; team <= 2; team++)
		if (g_carrier[team] == id)
		{
			g_carrier[team] = 0
			g_wait[team] = RETURNS
			glow(id, 0)
			stand(team)
			tell(0, COLORS[team][0], COLORS[team][1], COLORS[team][2], 0.24, 2.5, "The %s flag has fallen!", SIDES[team])
		}

glow(id, team)
	if (is_user_connected(id))
		set_user_rendering(id, team ? kRenderFxGlowShell : kRenderFxNone, team ? COLORS[team][0] : 255, team ? COLORS[team][1] : 255, team ? COLORS[team][2] : 255, kRenderNormal, 25)

bool:touches(const Float:me[3], const Float:at[3])
{
	if (floatabs(me[2] - at[2]) > 90.0)
		return false
	return floatsqroot((me[0] - at[0]) * (me[0] - at[0]) + (me[1] - at[1]) * (me[1] - at[1])) < TOUCH
}

public look()
{
	if (!g_on)
		return
	for (new team = 1; team <= 2; team++)
		if (g_carrier[team])
		{
			pev(g_carrier[team], pev_origin, g_at[team])
			g_at[team][2] -= 20.0
			stand(team)
		}
	FOR_ALIVE(id)
	{
		new mine = get_user_team(id), Float:me[3], name[32]
		if (!(1 <= mine <= 2))
			continue
		new theirs = 3 - mine
		pev(id, pev_origin, me)
		get_user_name(id, name, charsmax(name))
		if (!g_carrier[theirs] && touches(me, g_at[theirs]))
		{
			g_carrier[theirs] = id
			g_wait[theirs] = 0
			glow(id, theirs)
			send_bots()
			tell(0, COLORS[mine][0], COLORS[mine][1], COLORS[mine][2], 0.24, 2.5, "%s has the %s flag!", name, SIDES[theirs])
			client_cmd(0, "spk buttons/bell1")
		}
		else if (!g_carrier[mine] && g_wait[mine] && touches(me, g_at[mine]))
		{
			send_home(mine)
			add_frags(id, 1)
			send_bots()
			tell(0, COLORS[mine][0], COLORS[mine][1], COLORS[mine][2], 0.24, 2.5, "%s sends the %s flag back.", name, SIDES[mine])
		}
		if (g_carrier[theirs] == id && !g_carrier[mine] && !g_wait[mine] && touches(me, g_home[mine]))
		{
			glow(id, 0)
			send_home(theirs)
			g_points[mine] += CAPTURE
			new most = score_limit()
			if (most > 0)
				g_points[mine] = min(g_points[mine], most)
			set_team_scores(g_points[1], g_points[2])
			add_frags(id, 5)
			send_bots()
			tell(0, 120, 255, 120, 0.24, 3.5, "%s captures the flag for the %ss!", name, SIDES[mine])
			client_cmd(0, "spk buttons/bell1")
		}
	}
}

// What each AI player does, by its lot in this life (g_job): three of four go for the other side's flag, each by a way of their own, and the
// rest guard theirs. With the flag in a mate's hands some go along; when somebody runs with theirs, some go after them and some to
// where they have to bring it; and one that lies on the ground, the two who are nearest pick up
send_bots()
{
	new near[3][2]
	for (new team = 1; team <= 2; team++)
		if (g_wait[team] && !g_carrier[team])
			nearest_two(team, near[team])
	new Float:me[3]
	FOR_ALIVE(id)
	{
		new team = get_user_team(id)
		if (!is_user_bot(id) || !(1 <= team <= 2))
			continue
		new theirs = 3 - team, job = g_job[id]
		pev(id, pev_origin, me)
		if (g_carrier[theirs] == id)
		{
			if ((g_carrier[team] || g_wait[team]) && get_distance_f(me, g_home[team]) < 450.0)
				bot_goal(id, g_home[team], 380.0, 1) // (theirs has to be home first: it waits near by, and not on the spot)
			else
				bot_goal(id, g_home[team], 40.0, 2)
		}
		else if (id == near[team][0] || id == near[team][1])
			bot_goal(id, g_at[team], 40.0, 2)
		else if (g_carrier[team] && (job < 65 || !g_carrier[theirs]))
		{
			if (job % 2)
				bot_goal(id, g_home[theirs], 420.0, 1)
			else
				bot_goal(id, g_at[team], 160.0, 0)
		}
		else if (g_carrier[theirs])
		{
			if (job < 60)
				bot_goal(id, g_at[theirs], 260.0, 0)
			else
				bot_goal(id, g_home[team], 480.0, 1)
		}
		else if (job < 25)
			bot_goal(id, g_home[team], 480.0, 1)
		else
			bot_goal(id, g_at[theirs], 40.0, get_distance_f(me, g_at[theirs]) < 350.0 ? 2 : 0)
	}
}

nearest_two(team, who[2])
{
	new Float:best[2] = { 1.0e9, 1.0e9 }, Float:me[3]
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id) || get_user_team(id) != team || g_carrier[3 - team] == id)
			continue
		pev(id, pev_origin, me)
		new Float:away = get_distance_f(me, g_at[team])
		if (away < best[0])
		{
			best[1] = best[0], who[1] = who[0]
			best[0] = away, who[0] = id
		}
		else if (away < best[1])
			best[1] = away, who[1] = id
	}
}

public watch()
{
	if (!g_on)
	{
		if (get_gametime() < 3.0 || !find_home(1) || !find_home(2))
			return
		g_on = true
		for (new team = 1; team <= 2; team++)
		{
			make_flag(team)
			send_home(team)
		}
	}
	send_bots()
	put_scores()
	for (new team = 1; team <= 2; team++)
		if (g_wait[team] && --g_wait[team] == 0)
		{
			send_home(team)
			send_bots()
			tell(0, COLORS[team][0], COLORS[team][1], COLORS[team][2], 0.24, 2.0, "The %s flag is back.", SIDES[team])
		}
	if (++g_goal % 3 == 0)
		send_bots() // (a carrier moves)
	for (new team = 1; team <= 2; team++)
	{
		new Float:top[3]
		top = g_at[team]
		top[2] += 240.0
		beam(0, g_at[team], top, COLORS[team], 11, 25, 140)
		circle(0, g_home[team], TOUCH, COLORS[team], 8)
		for (new id = 1; id <= MaxClients; id++)
		{
			if (!is_user_connected(id) || is_user_bot(id))
				continue
			new bool:mine = get_user_team(id) == team, who = g_carrier[team]
			if (who == id)
				unmark(id, team - 1)
			else if (who)
				mark_player(id, team - 1, who, COLORS[team], 3, mine ? "Your flag: stop them" : "Your carrier")
			else
				mark(id, team - 1, top, COLORS[team], 3, mine ? "Your flag" : "Take it")
		}
	}
	show()
}

where(team, id, out[], len)
{
	new way[8], Float:me[3]
	if (g_carrier[team] == id)
		copy(out, len, "YOU have it!")
	else
	{
		way_to(id, g_at[team], way, charsmax(way))
		pev(id, pev_origin, me)
		formatex(out, len, "%s (%s, %d m)", g_carrier[team] ? "taken" : g_wait[team] ? "on the ground" : "at home", way, floatround(get_distance_f(me, g_at[team]) / 40.0))
	}
}

show()
{
	new mine[48], theirs[48]
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		new team = get_user_team(id) == 1 ? 1 : 2
		where(team, id, mine, charsmax(mine))
		where(3 - team, id, theirs, charsmax(theirs))
		tell(id, COLORS[team][0], COLORS[team][1], COLORS[team][2], 0.08, 1.2, "Their flag: %s^nYours: %s", theirs, mine)
	}
}
