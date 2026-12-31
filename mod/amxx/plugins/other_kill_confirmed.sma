// Kill Confirmed: whoever dies leaves a coin. A kill is worth nothing until somebody of the killer's side takes the coin; if the
// dead one's side gets to it first, there's no point for anybody.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

const Float:TOUCH = 60.0
const Float:LASTS = 30.0
const TAG = 5535 // pev_iuser4 of ours; iuser3: the side of the one who died, iuser2: who
const MAX_TAGS = 40
new const COLORS[3][3] = { { 220, 220, 220 }, { 255, 70, 40 }, { 60, 130, 255 } }
new const g_model[] = "models/voxel/common/common_a_coin01.mdl" // (Studio's)
new bool:g_hasModel, g_tag[MAX_TAGS], Float:g_until[MAX_TAGS], g_points[3], g_class, g_confirmed[33], g_ticks

public plugin_precache()
{
	g_hasModel = file_exists(g_model, true) != 0
	precache_model(g_hasModel ? g_model : "sprites/dot.spr")
}

public plugin_init()
{
	register_plugin("Other: Kill Confirmed", "1.0", "Counter-Strike Nexon: Revived")
	bots_ready()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	g_class = engfunc(EngFunc_AllocString, "info_target")
	set_task(0.1, "look", 0, "", 0, "b")
	set_task(1.0, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

public client_putinserver(id)
	g_confirmed[id] = 0

public spawned(id)
	if (is_user_alive(id))
		rules(id, "Kill Confirmed", "Take the coin of who you kill: that's the point. Take your side's coins too, and the enemy gets nothing.")

public killed(victim, killer)
{
	put_scores()
	new team = get_user_team(victim)
	if (!(1 <= killer <= MaxClients) || killer == victim || !(1 <= team <= 2) || get_user_team(killer) == team)
		return
	new Float:at[3], slot, Float:oldest = 1.0e9
	pev(victim, pev_origin, at)
	for (new i = 0; i < MAX_TAGS; i++)
	{
		new Float:t = g_tag[i] ? g_until[i] : 0.0
		if (t < oldest)
			oldest = t, slot = i
	}
	remove_tag(slot)
	new e = engfunc(EngFunc_CreateNamedEntity, g_class)
	if (!pev_valid(e))
		return
	engfunc(EngFunc_SetModel, e, g_hasModel ? g_model : "sprites/dot.spr")
	set_pev(e, pev_solid, SOLID_NOT)
	set_pev(e, pev_movetype, MOVETYPE_NOCLIP)
	set_pev(e, pev_avelocity, Float:{ 0.0, 140.0, 0.0 })
	set_pev(e, pev_iuser4, TAG)
	set_pev(e, pev_iuser3, team)
	set_pev(e, pev_iuser2, victim)
	// (it falls to the ground: they may have died in the air)
	new Float:down[3]
	down = at
	down[2] -= 600.0
	engfunc(EngFunc_TraceLine, at, down, IGNORE_MONSTERS, e, 0)
	get_tr2(0, TR_vecEndPos, down)
	down[2] += g_hasModel ? 6.0 : 30.0
	engfunc(EngFunc_SetOrigin, e, down)
	look_of(e, kRenderFxGlowShell, COLORS[team], g_hasModel ? kRenderNormal : kRenderTransAdd, g_hasModel ? 16 : 255)
	g_tag[slot] = e
	g_until[slot] = get_gametime() + LASTS
}

remove_tag(i)
{
	new e = g_tag[i]
	g_tag[i] = 0
	if (e && pev_valid(e) && pev(e, pev_iuser4) == TAG)
		set_pev(e, pev_flags, pev(e, pev_flags) | FL_KILLME)
}

put_scores()
{
	new a = team_score(1), b = team_score(2)
	if (abs(a - g_points[2]) + abs(b - g_points[1]) < abs(a - g_points[1]) + abs(b - g_points[2])) // (they have changed sides)
	{
		new other = g_points[1]
		g_points[1] = g_points[2]
		g_points[2] = other
		for (new i = 0; i < MAX_TAGS; i++)
			remove_tag(i)
	}
	set_team_scores(g_points[1], g_points[2])
}

bool:at_tag(const Float:me[3], const Float:at[3])
	return floatabs(me[2] - at[2]) < 80.0 && (me[0] - at[0]) * (me[0] - at[0]) + (me[1] - at[1]) * (me[1] - at[1]) < TOUCH * TOUCH

public look()
{
	new Float:now = get_gametime(), Float:at[3], Float:me[3]
	for (new i = 0; i < MAX_TAGS; i++)
	{
		if (!g_tag[i])
			continue
		if (now > g_until[i] || !pev_valid(g_tag[i]))
		{
			remove_tag(i)
			continue
		}
		pev(g_tag[i], pev_origin, at)
		FOR_ALIVE(id)
		{
			pev(id, pev_origin, me)
			if (at_tag(me, at))
			{
				taken(i, id)
				break
			}
		}
	}
}

taken(i, id)
{
	new team = get_user_team(id), side = pev(g_tag[i], pev_iuser3), who = pev(g_tag[i], pev_iuser2)
	if (!(1 <= team <= 2))
		return
	remove_tag(i)
	if (team == side)
	{
		tell(id, 120, 200, 255, 0.62, 1.4, id == who ? "Your own coin!" : "Denied!")
		client_cmd(id, "spk buttons/blip1")
		add_frags(id, 1)
		return
	}
	g_points[team]++
	g_confirmed[id]++
	add_frags(id, 1)
	tell(id, 255, 220, 80, 0.62, 1.4, "Kill confirmed! +1")
	client_cmd(id, "spk buttons/bell1")
	set_team_scores(g_points[1], g_points[2])
}

public watch()
{
	g_ticks++
	put_scores()
	new Float:at[3], Float:me[3], going[3][MAX_TAGS]
	FOR_ALIVE(id)
	{
		pev(id, pev_origin, me)
		new Float:best = 1300.0, which = -1, team = get_user_team(id), near
		for (new i = 0; i < MAX_TAGS; i++)
			if (g_tag[i] && pev_valid(g_tag[i]))
			{
				pev(g_tag[i], pev_origin, at)
				near++
				// (the other side's first: those are points)
				new Float:cost = get_distance_f(me, at) + floatabs(me[2] - at[2]) * 2.0 + (pev(g_tag[i], pev_iuser3) == team ? 250.0 : 0.0)
				if (is_user_bot(id) && 1 <= team <= 2)
					cost += going[team][i] * 600.0 // (a mate is on the way to that one)
				if (cost < best)
					best = cost, which = i
			}
		if (is_user_bot(id))
		{
			if (which < 0)
				bot_free(id)
			else
			{
				pev(g_tag[which], pev_origin, at)
				at[2] += 30.0
				bot_goal(id, at, 50.0, get_distance_f(me, at) < 300.0 ? 2 : 0) // (that near, they take it even under fire)
				if (1 <= team <= 2)
					going[team][which]++
			}
			continue
		}
		new line[64], way[8]
		if (which >= 0)
		{
			pev(g_tag[which], pev_origin, at)
			way_to(id, at, way, charsmax(way))
			formatex(line, charsmax(line), "   Coins: %d, the nearest %s (%d m)", near, way, floatround(get_distance_f(me, at) / 40.0))
		}
		tell(id, 255, 220, 80, 0.08, 1.2, "Terrorists %d - %d Counter-Terrorists^nYou have confirmed %d%s", g_points[1], g_points[2], g_confirmed[id], line)
	}
}
