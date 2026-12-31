// Harvester (from Quake III: Team Arena): whoever dies leaves a skull. Take the other side's and carry them to its base: each one is
// worth more the more you bring together. Whoever dies on the way loses them all, and one's own skulls are taken out of play by touching them.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

const Float:TOUCH = 65.0
const Float:BASE = 110.0
const Float:LASTS = 40.0
const SKULL = 5541 // pev_iuser4 of ours; iuser3: the side of the one who died
const MAX_SKULLS = 40
const MOST = 5 // carried at once that count more
new const COLORS[3][3] = { { 220, 220, 220 }, { 255, 70, 40 }, { 60, 130, 255 } }
new const SIDES[3][] = { "nobody", "Terrorists", "Counter-Terrorists" }
new const g_models[][] = { "models/bskull_template1.mdl", "models/gibs/hgibs.mdl", "models/hgibs.mdl", "models/voxel/common/common_a_coin01.mdl" }
new g_model = -1, g_class, g_skull[MAX_SKULLS], Float:g_until[MAX_SKULLS], g_has[33], g_points[3], g_brought[33]
new Float:g_home[3][3], bool:g_on

public plugin_precache()
{
	precache_beam()
	for (new i = 0; i < sizeof g_models && g_model < 0; i++)
		if (file_exists(g_models[i], true))
			g_model = i
	precache_model(g_model >= 0 ? g_models[g_model] : "sprites/dot.spr")
}

public plugin_init()
{
	register_plugin("Other: Harvester", "1.0", "Counter-Strike Nexon: Revived")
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
	g_has[id] = g_brought[id] = 0

public client_disconnected(id)
	g_has[id] = 0

public spawned(id)
	if (is_user_alive(id))
	{
		carry(id, 0)
		rules(id, "Harvester", "The enemies you kill leave skulls. Carry them to THEIR base: 1, 3, 6, 10... points, the more you bring together.")
	}

carry(id, count)
{
	g_has[id] = count
	new team = 3 - get_user_team(id)
	if (count && 1 <= team <= 2)
		set_user_rendering(id, kRenderFxGlowShell, COLORS[team][0], COLORS[team][1], COLORS[team][2], kRenderNormal, 5 + 5 * min(count, MOST))
	else
		set_user_rendering(id)
}

public killed(victim, killer)
{
	put_scores()
	new team = get_user_team(victim), bool:lost = g_has[victim] > 0
	if (lost)
		carry(victim, 0)
	if (!(1 <= killer <= MaxClients) || killer == victim || !(1 <= team <= 2) || get_user_team(killer) == team)
		return
	new Float:at[3], Float:down[3], slot, Float:oldest = 1.0e9
	pev(victim, pev_origin, at)
	for (new i = 0; i < MAX_SKULLS; i++)
	{
		new Float:until = g_skull[i] ? g_until[i] : 0.0
		if (until < oldest)
			oldest = until, slot = i
	}
	remove_skull(slot)
	new e = engfunc(EngFunc_CreateNamedEntity, g_class)
	if (!pev_valid(e))
		return
	engfunc(EngFunc_SetModel, e, g_model >= 0 ? g_models[g_model] : "sprites/dot.spr")
	set_pev(e, pev_solid, SOLID_NOT)
	set_pev(e, pev_movetype, MOVETYPE_NOCLIP)
	set_pev(e, pev_avelocity, Float:{ 0.0, 120.0, 0.0 })
	set_pev(e, pev_iuser4, SKULL)
	set_pev(e, pev_iuser3, team)
	// (they may have died in the air: down to the ground)
	down = at
	down[2] -= 600.0
	engfunc(EngFunc_TraceLine, at, down, IGNORE_MONSTERS, e, 0)
	get_tr2(0, TR_vecEndPos, down)
	down[2] += g_model >= 0 ? 12.0 : 30.0
	engfunc(EngFunc_SetOrigin, e, down)
	look_of(e, kRenderFxGlowShell, COLORS[team], g_model >= 0 ? kRenderNormal : kRenderTransAdd, g_model >= 0 ? 16 : 255)
	g_skull[slot] = e
	g_until[slot] = get_gametime() + LASTS
}

remove_skull(i)
{
	new e = g_skull[i]
	g_skull[i] = 0
	if (e && pev_valid(e) && pev(e, pev_iuser4) == SKULL)
		set_pev(e, pev_flags, pev(e, pev_flags) | FL_KILLME)
}

// (half way the game changes everybody's side and swaps the two scores: ours are swapped too, and nothing is carried any more)
put_scores()
{
	new a = team_score(1), b = team_score(2)
	if (abs(a - g_points[2]) + abs(b - g_points[1]) < abs(a - g_points[1]) + abs(b - g_points[2]))
	{
		new other = g_points[1]
		g_points[1] = g_points[2]
		g_points[2] = other
		for (new i = 0; i < MAX_SKULLS; i++)
			remove_skull(i)
		for (new id = 1; id <= MaxClients; id++)
			if (g_has[id] && is_user_connected(id))
				carry(id, 0)
	}
	set_team_scores(g_points[1], g_points[2])
}

// a side's base is where it comes in: the middle one of its starting points, or where the first of them stand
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

bool:beside(const Float:me[3], const Float:at[3], Float:reach)
	return floatabs(me[2] - at[2]) < 90.0 && (me[0] - at[0]) * (me[0] - at[0]) + (me[1] - at[1]) * (me[1] - at[1]) < reach * reach

public look()
{
	new Float:now = get_gametime(), Float:at[3], Float:me[3]
	for (new i = 0; i < MAX_SKULLS; i++)
	{
		if (!g_skull[i])
			continue
		if (now > g_until[i] || !pev_valid(g_skull[i]))
		{
			remove_skull(i)
			continue
		}
		pev(g_skull[i], pev_origin, at)
		new side = pev(g_skull[i], pev_iuser3)
		FOR_ALIVE(id)
		{
			new team = get_user_team(id)
			pev(id, pev_origin, me)
			if (!(1 <= team <= 2) || !beside(me, at, TOUCH))
				continue
			remove_skull(i)
			if (team == side)
				tell(id, 120, 200, 255, 0.62, 1.4, "One less for them")
			else
			{
				carry(id, g_has[id] + 1)
				tell(id, 255, 220, 80, 0.62, 1.4, "You carry %d %s", g_has[id], g_has[id] == 1 ? "skull" : "skulls")
			}
			client_cmd(id, "spk buttons/blip1")
			break
		}
	}
	if (!g_on)
		return
	FOR_ALIVE(id)
	{
		new team = get_user_team(id)
		if (!g_has[id] || !(1 <= team <= 2))
			continue
		pev(id, pev_origin, me)
		if (beside(me, g_home[3 - team], BASE))
			brings(id, team)
	}
}

brings(id, team)
{
	new count = g_has[id], worth, name[32]
	for (new i = 1; i <= count; i++)
		worth += min(i, MOST)
	carry(id, 0)
	g_points[team] += worth
	new most = score_limit()
	if (most > 0)
		g_points[team] = min(g_points[team], most)
	g_brought[id] += count
	set_team_scores(g_points[1], g_points[2])
	add_frags(id, worth)
	get_user_name(id, name, charsmax(name))
	tell(0, COLORS[team][0], COLORS[team][1], COLORS[team][2], 0.24, 2.5, "%s brings %d %s: %d points for the %s!", name, count, count == 1 ? "skull" : "skulls", worth, SIDES[team])
	client_cmd(0, "spk buttons/bell1")
}

public watch()
{
	if (!g_on)
	{
		if (get_gametime() < 3.0 || !find_home(1) || !find_home(2))
			return
		g_on = true
	}
	put_scores()
	new Float:at[3], Float:me[3], Float:top[3], going[3][MAX_SKULLS]
	for (new team = 1; team <= 2; team++)
	{
		top = g_home[team]
		top[2] += 240.0
		beam(0, g_home[team], top, COLORS[team], 11, 25, 140)
		circle(0, g_home[team], BASE, COLORS[team], 12)
	}
	FOR_ALIVE(id)
	{
		new team = get_user_team(id)
		if (!(1 <= team <= 2))
			continue
		pev(id, pev_origin, me)
		new Float:best = 1400.0, which = -1
		for (new i = 0; i < MAX_SKULLS; i++)
			if (g_skull[i] && pev_valid(g_skull[i]))
			{
				pev(g_skull[i], pev_origin, at)
				new Float:cost = get_distance_f(me, at) + floatabs(me[2] - at[2]) * 2.0 + (pev(g_skull[i], pev_iuser3) == team ? 500.0 : 0.0)
				if (is_user_bot(id))
					cost += going[team][i] * 600.0 // (a mate is on the way to that one)
				if (cost < best)
					best = cost, which = i
			}
		if (is_user_bot(id))
		{
			// (with some in hand: one more only when it's close by, and then to the other side's base)
			if (which >= 0 && (!g_has[id] || (g_has[id] < MOST && best < 450.0)))
			{
				pev(g_skull[which], pev_origin, at)
				at[2] += 25.0
				bot_goal(id, at, 50.0, best < 300.0 ? 2 : 0)
				going[team][which]++
			}
			else if (g_has[id]) // (the last steps, whatever happens)
				bot_goal(id, g_home[3 - team], BASE - 40.0, g_has[id] > 2 || get_distance_f(me, g_home[3 - team]) < 700.0 ? 2 : 0)
			else if (id % 5 == 0) // (one of five keeps the skulls out of their own base)
				bot_goal(id, g_home[team], 650.0, 0)
			else
				bot_free(id)
			continue
		}
		new line[64], way[8]
		if (g_has[id])
		{
			way_to(id, g_home[3 - team], way, charsmax(way))
			formatex(line, charsmax(line), "^nYou carry %d: to their base, %s (%d m)", g_has[id], way, floatround(get_distance_f(me, g_home[3 - team]) / 40.0))
			mark(id, 0, g_home[3 - team], COLORS[3 - team], 3, "Bring them here")
		}
		else
		{
			unmark(id, 0)
			if (which >= 0)
			{
				pev(g_skull[which], pev_origin, at)
				way_to(id, at, way, charsmax(way))
				formatex(line, charsmax(line), "^nThe nearest skull: %s (%d m)", way, floatround(get_distance_f(me, at) / 40.0))
			}
		}
		tell(id, 255, 220, 80, 0.08, 1.2, "Terrorists %d - %d Counter-Terrorists   You have brought %d%s", g_points[1], g_points[2], g_brought[id], line)
	}
}
