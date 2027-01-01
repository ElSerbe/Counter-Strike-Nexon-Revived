// King of the Hill: a circle somewhere in the middle of the map. The side that takes it scores while it's theirs; it moves on
// every now and then. The points are the match's own score, so the room's kill limit is what it takes to win.
// The idea and its numbers come from Loner-Strike (https://github.com/jamesontucker/Loner-Strike, GPL 3).
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

const Float:RADIUS = 220.0
const TAKE = 6   // seconds one player needs to take it; two or more are faster
const STAYS = 75 // seconds it's in a place
new const COLORS[3][3] = { { 220, 220, 220 }, { 255, 70, 40 }, { 60, 130, 255 } }
new const SIDES[3][] = { "nobody", "the Terrorists", "the Counter-Terrorists" }

new Float:g_places[MAX_PLACES][3], g_num = -1, g_place = -1, g_left
new Float:g_hill[3], bool:g_on
new g_owner, g_taker, g_taken, g_points[3]

public plugin_precache()
	precache_beam()

public plugin_init()
{
	register_plugin("Other: King of the Hill", "1.0", "Counter-Strike Nexon: Revived")
	ask_places()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	bots_ready()
	set_task(1.0, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

// everybody to the circle (set_goal), but one of four, when their side has it or a mate is in it, keeps the ways to it
outside(const in[3])
	FOR_ALIVE(id)
		if (is_user_bot(id))
		{
			new team = get_user_team(id)
			if (1 <= team <= 2 && id % 4 == 0 && in[team])
				bot_goal(id, g_hill, 750.0, 0)
			else
				bot_free(id)
		}

public spawned(id)
	if (is_user_alive(id))
		rules(id, "King of the Hill", "Take the circle and hold it: it gives your side a point a second. Kills give none.")

public killed()
	put_scores() // (the game has just added the kill)

// Half way, the game changes everybody's side and swaps the two scores, so that they stay with the people: ours are swapped too
put_scores()
{
	new a = team_score(1), b = team_score(2)
	if (abs(a - g_points[2]) + abs(b - g_points[1]) < abs(a - g_points[1]) + abs(b - g_points[2]))
	{
		new other = g_points[1]
		g_points[1] = g_points[2]
		g_points[2] = other
		g_owner = g_taker = g_taken = 0 // (everybody goes back to the beginning)
	}
	set_team_scores(g_points[1], g_points[2])
}

next_hill()
{
	if (g_num < 0)
		g_num = get_places(g_places)
	if (g_num < 0)
		return
	if (g_num)
	{
		new next = g_on ? random(g_num) : 0 // (the first one is the most even of them)
		if (next == g_place)
			next = (next + 1) % g_num
		g_place = next
		g_hill = g_places[next]
	}
	else if (!walked_place(g_hill))
		return
	new bool:first = !g_on
	g_on = true
	g_left = STAYS
	g_owner = g_taker = g_taken = 0
	set_goal(g_hill, RADIUS, 1)
	tell(0, 255, 220, 80, 0.24, 3.0, first ? "Take the hill!" : "The hill has moved!")
	client_cmd(0, "spk buttons/bell1")
}

bool:inside(id)
{
	new Float:at[3]
	pev(id, pev_origin, at)
	if (floatabs(at[2] - g_hill[2]) > 110.0)
		return false
	at[2] = g_hill[2]
	return get_distance_f(at, g_hill) < RADIUS
}

public watch()
{
	if (!g_on || --g_left <= 0)
	{
		next_hill()
		if (!g_on)
			return
	}
	put_scores()
	new in[3], bool:there[33]
	FOR_ALIVE(id)
	{
		new team = get_user_team(id)
		if (1 <= team <= 2 && inside(id))
			in[team]++, there[id] = true
	}
	outside(in)
	new side = in[1] && in[2] ? 0 : in[1] ? 1 : in[2] ? 2 : 0
	if (side && side != g_owner)
	{
		if (g_taker != side)
			g_taker = side, g_taken = 0
		g_taken += min(in[side], 3)
		if (g_taken >= TAKE)
		{
			g_owner = side
			g_taker = g_taken = 0
			FOR_ALIVE(id)
				if (there[id])
					add_frags(id, 1)
			tell(0, COLORS[side][0], COLORS[side][1], COLORS[side][2], 0.24, 2.5, "The hill is for %s!", SIDES[side])
			client_cmd(0, "spk buttons/bell1")
		}
	}
	else if (g_taken && !(in[1] && in[2]))
		g_taken--
	new most = score_limit()
	if (g_owner && !(in[1] && in[2]) && (most <= 0 || g_points[g_owner] < most)) // (at the limit the match is over)
	{
		g_points[g_owner]++
		set_team_scores(g_points[1], g_points[2])
	}
	draw()
	show(in[1] && in[2], there)
}

draw()
{
	new Float:at[3], Float:top[3]
	at = g_hill
	at[2] -= 24.0
	circle(0, at, RADIUS, COLORS[g_owner])
	mark(0, 0, at, COLORS[g_owner], 3, "Hill")
	top = g_hill
	top[2] += 220.0
	beam(0, at, top, COLORS[g_owner], 11, 30, 120) // a post, to see it from further away
}

show(bool:fight, const bool:there[33])
{
	new now[48], way[8], Float:at[3]
	if (fight)
		copy(now, charsmax(now), "Both sides are in it!")
	else if (g_taken)
		formatex(now, charsmax(now), "%s: taking it %d/%d", g_taker == 1 ? "Terrorists" : "Counter-Terrorists", min(g_taken, TAKE), TAKE)
	else
		formatex(now, charsmax(now), "It belongs to %s", SIDES[g_owner])
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		if (there[id])
			copy(way, charsmax(way), "here")
		else
			way_to(id, g_hill, way, charsmax(way))
		pev(id, pev_origin, at)
		tell(id, COLORS[g_owner][0], COLORS[g_owner][1], COLORS[g_owner][2], 0.08, 1.2, "Hill: %s (%d m)   %s^nTerrorists %d - %d Counter-Terrorists   moves in %d",
			way, floatround(get_distance_f(at, g_hill) / 40.0), now, g_points[1], g_points[2], g_left)
	}
}
