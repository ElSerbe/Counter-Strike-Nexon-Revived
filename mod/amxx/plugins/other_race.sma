// Race: the first to get to the end of the course wins, on foot or in the map's karts. The points to go through are in
// configs/courses/<map>.txt; who falls or dies comes back at the last one.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_course>

new const KNIFE[][] = { "weapon_knife" }
enum { WAITING, COUNTING, RACING, DONE }
new g_state, g_time, g_at[33], Float:g_when[33], bool:g_in[33], g_first, g_place, Float:g_from, g_race

public plugin_precache()
	precache_beam()

public plugin_init()
{
	register_plugin("Other: Race", "1.0", "Counter-Strike Nexon: Revived")
	one_side()
	own_weapons()
	nobody_fights()
	create_cvar("csnz_goals", "")
	read_course()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	register_clcmd("say back", "back_there")
	register_clcmd("say /back", "back_there")
	set_task(0.2, "look", 0, "", 0, "b")
	set_task(1.0, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	close_course()
	forget_all()
}

public client_putinserver(id)
{
	g_at[id] = 0
	g_in[id] = false
}

public hurt(id, by, who)
	return 1 <= who <= MaxClients && who != id ? HAM_SUPERCEDE : HAM_IGNORED

public spawned(id)
{
	if (!is_user_alive(id))
		return
	rules(id, "Race", "Get to the end first. Use (E) gets you in and out of a kart. Say back if you are stuck.")
	set_task(0.3, "arm", id)
}

public arm(id)
{
	if (!is_user_alive(id))
		return
	keep_weapons(id, KNIFE, sizeof KNIFE)
	if (g_state == RACING && g_in[id] && g_at[id] > 0)
		put_back(id)
}

public back_there(id)
{
	if (is_user_alive(id) && g_state == RACING)
		put_back(id)
	return PLUGIN_HANDLED
}

put_back(id)
{
	new i = g_at[id] - 1
	if (i < 0 || !g_points_num)
	{
		ExecuteHamB(Ham_CS_RoundRespawn, id)
		return
	}
	new Float:at[3], Float:view[3]
	at = g_way[i]
	at[0] += random_float(-60.0, 60.0)
	at[1] += random_float(-60.0, 60.0)
	engfunc(EngFunc_TraceHull, g_way[i], at, IGNORE_MONSTERS, HULL_HUMAN, id, 0)
	get_tr2(0, TR_vecEndPos, at)
	engfunc(EngFunc_SetOrigin, id, at)
	set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
	if (i + 1 < g_points_num)
	{
		view[1] = floatatan2(g_way[i + 1][1] - at[1], g_way[i + 1][0] - at[0], degrees)
		set_pev(id, pev_angles, view)
		set_pev(id, pev_v_angle, view)
		set_pev(id, pev_fixangle, 1)
	}
}

start()
{
	match_rounds(5, 21, true)
	g_race++
	g_state = COUNTING
	g_time = max(8, g_course_wait)
	g_place = g_first = 0
	set_cvar_string("csnz_goals", "")
	for (new id = 1; id <= MaxClients; id++)
	{
		g_at[id] = 0
		g_in[id] = is_user_connected(id) && 1 <= get_user_team(id) <= 2
		if (g_in[id])
			ExecuteHamB(Ham_CS_RoundRespawn, id)
	}
	new e = -1
	while ((e = engfunc(EngFunc_FindEntityByString, e, "classname", "func_vehicle")) > 0) // (the karts go back to the line)
		ExecuteHamB(Ham_CS_Restart, e)
}

public watch()
{
	switch (g_state)
	{
		case WAITING:
		{
			new here
			FOR_ALIVE(id)
				here++
			if (!here) // (everybody is still choosing a character)
				g_time = min(g_time, 0)
			else if (++g_time > 3)
			{
				if (g_points_num < 2)
				{
					tell(0, 255, 120, 80, 0.3, 5.0, "This map has no course (configs/courses/%s.txt).", g_mapname)
					g_time = -20
				}
				else
					start()
			}
		}
		case COUNTING:
		{
			if (--g_time <= 0)
			{
				g_state = RACING
				g_from = get_gametime()
				tell(0, 120, 255, 120, 0.3, 2.0, "GO!")
				client_cmd(0, "spk buttons/bell1")
			}
			else if (g_time <= 3)
			{
				tell(0, 255, 220, 80, 0.3, 1.0, "%d", g_time)
				client_cmd(0, "spk buttons/blip1")
			}
		}
		case RACING:
		{
			if (g_first && --g_time <= 0) // (a minute for the rest, once somebody is there)
			{
				g_state = DONE
				g_time = 8
				if (match_decided(g_race))
					tell(0, 255, 220, 80, 0.24, 6.0, "That was the last race!")
				else
					tell(0, 255, 220, 80, 0.24, 6.0, "The race is over. The next one starts soon!")
			}
		}
		case DONE:
		{
			if (--g_time <= 0)
				start()
		}
	}
	show()
}

place_of(id)
{
	new place = 1, Float:mine = left_for(id)
	for (new o = 1; o <= MaxClients; o++)
		if (o != id && g_in[o] && is_user_connected(o) && (g_at[o] > g_at[id] || g_at[o] == g_at[id] && left_for(o) < mine))
			place++
	return place
}

Float:left_for(id)
{
	if (g_at[id] >= g_points_num)
		return 0.0
	new Float:me[3]
	pev(id, pev_origin, me)
	return get_distance_f(me, g_way[g_at[id]])
}

show()
{
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		new line[128], took[16], best[16], Float:record = record_of("race")
		time_text(record, best, charsmax(best))
		if (g_state == RACING && g_in[id] && g_at[id] < g_points_num)
		{
			new way[8]
			time_text(get_gametime() - g_from, took, charsmax(took))
			way_to(id, g_way[g_at[id]], way, charsmax(way))
			formatex(line, charsmax(line), "%s   Place %d   Point %d of %d^nThe next one is %s, %d m", took, place_of(id), g_at[id] + 1, g_points_num, way,
				floatround(left_for(id) / 39.4))
			new Float:top[3]
			top = g_way[g_at[id]]
			top[2] += 260.0
			beam(id, g_way[g_at[id]], top, { 255, 220, 60 }, 11, 30)
		}
		else if (g_state == COUNTING)
			formatex(line, charsmax(line), "Race %d of %d starts in %d. Get in a kart!", g_race, max(g_race, g_matchRounds), g_time)
		else
			copy(line, charsmax(line), g_state == RACING ? "You're there!" : "")
		set_hudmessage(255, 200, 60, -1.0, 0.08, 0, 0.0, 1.2, 0.1, 0.3, TEXT_TOP)
		show_hudmessage(id, "%s^nBest: %s", line, record > 0.0 ? best : "--")
	}
}

public look()
{
	if (g_state == COUNTING) // nobody leaves before the start
	{
		FOR_ALIVE(id)
			if (g_time > 0 && g_time <= 3)
				set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
		return
	}
	if (g_state != RACING)
		return
	out_of_karts()
	FOR_ALIVE(id)
	{
		if (!g_in[id] || g_at[id] >= g_points_num)
			continue
		if (!at_point(id, g_at[id]))
			continue
		if (++g_at[id] == g_points_num)
			arrived(id)
		else if (!is_user_bot(id))
			client_cmd(id, "spk buttons/blip1")
	}
	static Float:next
	if (next < get_gametime()) // each AI player to its next point
	{
		next = get_gametime() + 0.6
		static text[1400], one[64]
		text[0] = 0
		FOR_ALIVE(id)
		{
			new i = g_at[id]
			if (!is_user_bot(id) || !g_in[id] || i >= g_points_num)
				continue
			formatex(one, charsmax(one), "%d %.0f %.0f %.0f %.0f 0;", id, g_way[i][0], g_way[i][1], g_way[i][2], floatmax(80.0, g_reach[i] * 0.7))
			add(text, charsmax(text), one)
		}
		set_cvar_string("csnz_goals", text)
	}
}

// The AI players race on foot, faster than a man and slower than a kart: who starts sitting in one gets out of it
out_of_karts()
{
	static Float:sat[33]
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id))
			continue
		set_user_maxspeed(id, 320.0)
		new on = pev(id, pev_groundentity), kind[16]
		if (on > MaxClients)
			pev(on, pev_classname, kind, charsmax(kind))
		if (!equal(kind, "func_vehicle"))
		{
			sat[id] = 0.0
			continue
		}
		if (sat[id] == 0.0)
			sat[id] = get_gametime() + random_float(0.0, 0.8)
		if (sat[id] > get_gametime())
			continue
		new Float:from[3], Float:to[3], Float:best[3], Float:nearest = 1.0e9, Float:feet
		pev(id, pev_origin, from)
		feet = from[2] - (pev(id, pev_flags) & FL_DUCKING ? 18.0 : 36.0)
		// the clear place around it that is nearest to the next point. Over the side of the kart, and crouching: there may be little
		// room above it (ka_kart-race's tubes end 44 units over the karts)
		for (new k = 0; k < 16 * 6 && (k % 16 || nearest >= 1.0e9); k++)
		{
			new i = k % 16
			from[2] = feet + 18.0 + 9.0 * (k / 16)
			new Float:turn = i * 22.5, Float:far = i % 2 ? 80.0 : 110.0
			to[0] = from[0] + floatcos(turn, degrees) * far
			to[1] = from[1] + floatsin(turn, degrees) * far
			to[2] = from[2]
			engfunc(EngFunc_TraceHull, from, to, DONT_IGNORE_MONSTERS, HULL_HEAD, id, 0)
			new Float:part
			get_tr2(0, TR_flFraction, part)
			if (part < 1.0 || get_tr2(0, TR_StartSolid))
				continue
			new Float:down[3]
			down = to
			down[2] -= 160.0
			engfunc(EngFunc_TraceHull, to, down, DONT_IGNORE_MONSTERS, HULL_HEAD, id, 0)
			get_tr2(0, TR_flFraction, part)
			if (part >= 1.0 || get_tr2(0, TR_pHit) > 0) // (nothing under it, or another kart)
				continue
			get_tr2(0, TR_vecEndPos, down)
			down[2] += 18.5
			engfunc(EngFunc_TraceHull, down, down, DONT_IGNORE_MONSTERS, HULL_HUMAN, id, 0)
			if (get_tr2(0, TR_StartSolid))
				continue
			new Float:left = get_distance_f(down, g_way[min(g_at[id], g_points_num - 1)])
			if (left < nearest)
			{
				nearest = left
				best = down
			}
		}
		if (nearest < 1.0e9)
		{
			engfunc(EngFunc_SetOrigin, id, best)
			set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
		}
		sat[id] = get_gametime() + 0.6
	}
}

arrived(id)
{
	new Float:t = get_gametime() - g_from, took[16], name[32]
	time_text(t, took, charsmax(took))
	get_user_name(id, name, charsmax(name))
	g_place++
	new bool:best = keep_record(t, "race")
	client_print_color(0, print_team_default, "^4[Race]^1 %d. %s, ^4%s^1.%s", g_place, name, took, best ? " ^4The best of the map!" : "")
	add_frags(id, max(1, 6 - g_place))
	if (g_first)
		return
	g_first = id
	g_time = 60
	tell(0, 255, 220, 80, 0.24, 5.0, "%s wins the race!^n%s", name, took)
	client_cmd(0, "spk buttons/bell1")
}
