// Domination: three circles, A, B and C. A side takes one by standing in it, and each one it has gives it points for as long as
// it's theirs. The points are the match's own score, so the room's kill limit is what it takes to win.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

const FLAGS = 3
const Float:RADIUS = 170.0
const TAKE = 5   // seconds one player needs; two or more are faster
const PAYS = 3   // seconds for a point, for each circle
new const COLORS[3][3] = { { 220, 220, 220 }, { 255, 70, 40 }, { 60, 130, 255 } }
new const SIDES[3][] = { "nobody", "the Terrorists", "the Counter-Terrorists" }
new const LETTER[FLAGS][] = { "A", "B", "C" }

new Float:g_flag[FLAGS][3], g_num, g_owner[FLAGS], g_taker[FLAGS], g_taken[FLAGS], bool:g_fight[FLAGS]
new g_points[3], g_goes[33], g_ticks

public plugin_precache()
	precache_beam()

public plugin_init()
{
	register_plugin("Other: Domination", "1.0", "Counter-Strike Nexon: Revived")
	ask_places()
	bots_ready()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	set_task(1.0, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

public spawned(id)
{
	g_goes[id] = -1
	if (is_user_alive(id))
		rules(id, "Domination", "Three circles: A, B and C. Stand in one to take it. Each one gives your side points while it's yours.")
}

public killed()
	put_scores() // (the game has just added the kill)

// (half way the game changes everybody's side and swaps the two scores: ours are swapped too, with the circles)
put_scores()
{
	new a = team_score(1), b = team_score(2)
	if (abs(a - g_points[2]) + abs(b - g_points[1]) < abs(a - g_points[1]) + abs(b - g_points[2]))
	{
		new other = g_points[1]
		g_points[1] = g_points[2]
		g_points[2] = other
		for (new i = 0; i < FLAGS; i++)
			g_owner[i] = g_taker[i] = g_taken[i] = 0
	}
	set_team_scores(g_points[1], g_points[2])
}

// the first is the best place for both sides; each of the others, the one farthest from those there are
bool:place_flags()
{
	new Float:at[MAX_PLACES][3], num = get_places(at)
	if (num < 0)
		return false
	if (num < FLAGS) // (a map nobody knows: where people walk, far from each other)
	{
		new Float:here[3]
		if (!walked_place(here))
			return false
		for (new i = 0; i < g_num; i++)
			if (get_distance_f(here, g_flag[i]) < 700.0 - g_ticks * 5.0)
				return false
		g_flag[g_num++] = here
		return g_num == FLAGS
	}
	g_flag[0] = at[0]
	for (g_num = 1; g_num < FLAGS; g_num++)
	{
		new best, Float:most = -1.0
		for (new i = 1; i < num; i++)
		{
			new Float:least = 1.0e9
			for (new k = 0; k < g_num; k++)
				least = floatmin(least, get_distance_f(at[i], g_flag[k]))
			if (least > most)
				most = least, best = i
		}
		g_flag[g_num] = at[best]
	}
	return true
}

bool:inside(id, i)
{
	new Float:at[3]
	pev(id, pev_origin, at)
	if (floatabs(at[2] - g_flag[i][2]) > 100.0)
		return false
	at[2] = g_flag[i][2]
	return get_distance_f(at, g_flag[i]) < RADIUS
}

public watch()
{
	g_ticks++
	if (g_num < FLAGS && !place_flags())
		return
	put_scores()
	new most = score_limit(), pays[3]
	for (new i = 0; i < FLAGS; i++)
	{
		flag(i)
		if (g_owner[i] && !g_fight[i])
			pays[g_owner[i]]++
		draw(i)
	}
	if (g_ticks % PAYS == 0)
		for (new side = 1; side <= 2; side++)
			if (pays[side])
				g_points[side] = most > 0 ? min(most, g_points[side] + pays[side]) : g_points[side] + pays[side]
	set_team_scores(g_points[1], g_points[2])
	bots()
	show()
}

flag(i)
{
	new in[3], bool:there[33]
	FOR_ALIVE(id)
	{
		new team = get_user_team(id)
		if (1 <= team <= 2 && inside(id, i))
			in[team]++, there[id] = true
	}
	g_fight[i] = in[1] && in[2]
	new side = g_fight[i] ? 0 : in[1] ? 1 : in[2] ? 2 : 0
	if (!side || side == g_owner[i])
	{
		if (g_taken[i] && !g_fight[i])
			g_taken[i]--
		return
	}
	if (g_taker[i] != side)
		g_taker[i] = side, g_taken[i] = 0
	g_taken[i] += min(in[side], 3)
	if (g_taken[i] < TAKE)
		return
	g_owner[i] = side
	g_taker[i] = g_taken[i] = 0
	FOR_ALIVE(id)
		if (there[id])
			add_frags(id, 1)
	tell(0, COLORS[side][0], COLORS[side][1], COLORS[side][2], 0.24, 2.5, "%s is for %s!", LETTER[i], SIDES[side])
	client_cmd(0, "spk buttons/bell1")
}

draw(i)
{
	new Float:at[3], Float:top[3]
	at = g_flag[i]
	at[2] -= 24.0
	circle(0, at, RADIUS, COLORS[g_owner[i]], 10)
	mark(0, i, at, COLORS[g_owner[i]], 4, LETTER[i])
	top = g_flag[i]
	top[2] += 200.0
	beam(0, at, top, COLORS[g_owner[i]], 11, 26, 120)
}

// each AI player goes to one: the nearest that isn't theirs, or to keep one that is. It changes when that one is done with
bots()
{
	new going[3][FLAGS]
	FOR_ALIVE(id)
		if (is_user_bot(id) && g_goes[id] >= 0 && 1 <= get_user_team(id) <= 2)
			going[get_user_team(id)][g_goes[id]]++
	FOR_ALIVE(id)
	{
		new team = get_user_team(id), now = g_goes[id]
		if (!is_user_bot(id) || !(1 <= team <= 2))
			continue
		if (now >= 0 && (g_owner[now] != team || g_taken[now]) || now >= 0 && (id + g_ticks) % 12)
			continue // (on its way, or keeping it for a while)
		new Float:at[3], Float:best = 1.0e9, which
		pev(id, pev_origin, at)
		for (new i = 0; i < FLAGS; i++)
		{
			new Float:cost = get_distance_f(at, g_flag[i]) + going[team][i] * 350.0 + (g_owner[i] == team ? 1100.0 : 0.0) + random_float(0.0, 500.0)
			if (cost < best)
				best = cost, which = i
		}
		if (now >= 0)
			going[team][now]--
		going[team][which]++
		g_goes[id] = which
		bot_goal(id, g_flag[which], RADIUS, 1)
	}
}

show()
{
	new line[96], one[24]
	for (new i = 0; i < FLAGS; i++)
	{
		formatex(one, charsmax(one), "%s%s: %s", i ? "   " : "", LETTER[i], g_fight[i] ? "fight!" : g_taken[i] ? "changing" : g_owner[i] == 1 ? "T" : g_owner[i] == 2 ? "CT" : "free")
		add(line, charsmax(line), one)
	}
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		new team = get_user_team(id), Float:at[3], Float:best = 1.0e9, which = -1, way[8], where[40]
		pev(id, pev_origin, at)
		for (new i = 0; i < FLAGS; i++)
			if (g_owner[i] != team && get_distance_f(at, g_flag[i]) < best)
				best = get_distance_f(at, g_flag[i]), which = i
		if (which >= 0 && is_user_alive(id))
		{
			way_to(id, g_flag[which], way, charsmax(way))
			formatex(where, charsmax(where), "   Nearest to take: %s, %s (%d m)", LETTER[which], way, floatround(best / 40.0))
		}
		tell(id, 255, 220, 80, 0.08, 1.2, "%s^nTerrorists %d - %d Counter-Terrorists%s", line, g_points[1], g_points[2], where)
	}
}
