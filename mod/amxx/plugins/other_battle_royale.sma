// Battle Royale: everyone against everyone with one life, a pistol, and a zone that closes. Outside it hurts. Crates fall with
// better weapons, and who kills somebody keeps theirs. The last one alive wins the round.
// The idea and the zone's stages come from Loner-Strike (https://github.com/jamesontucker/Loner-Strike, GPL 3).
// Counter-Strike Nexon: Revived, GPL 3 or later.
// other_squads.sma is this same mode with SQUADS defined: two, three or four play together, and the last squad wins.
#include <csnz_modes>
#include <csnz_loot>

enum { WAITING, PLAYING, OVER }
// how much of the first zone is left, seconds until it closes to that, seconds it takes, and what a second outside costs
new const Float:STAGES[][4] = { { 0.65, 25.0, 25.0, 1.0 }, { 0.38, 20.0, 25.0, 2.0 }, { 0.18, 20.0, 20.0, 4.0 }, { 0.07, 15.0, 15.0, 8.0 }, { 0.0, 15.0, 20.0, 15.0 } }
new const START[][] = { "weapon_knife", "weapon_usp" }
new const GOLD[3] = { 255, 200, 60 }
new const PINK[3] = { 255, 60, 200 }
const CRATE = 5520 // pev_iuser4 of ours

new g_state, g_ticks, g_time, g_stage, bool:g_closing, g_round
new Float:g_places[MAX_PLACES][3], g_num = -1, g_asked
new Float:g_center[3], Float:g_first, Float:g_radius, Float:g_from, Float:g_to

public plugin_precache()
{
	precache_beam()
	precache_box()
}

new g_dead[33] // seconds
new g_with[33] // the squad somebody asked for (A is 1), 0 any (other_squads.sma)

public plugin_init()
{
#if defined SQUADS
	register_plugin("Other: Battle Royale: Squads", "1.0", "Counter-Strike Nexon: Revived")
	squads_begin()
#else
	register_plugin("Other: Battle Royale", "1.0", "Counter-Strike Nexon: Revived")
#endif
	create_cvar("csnz_goals", "")
	own_weapons()
	ask_places()
	RegisterHam(Ham_Spawn, "player", "back", 0, true)
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Killed, "player", "dying", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_forward(FM_Touch, "touched")
	set_task(0.5, "hold", 0, "", 0, "b")
	set_task(1.0, "watch", 0, "", 0, "b")
}

public client_putinserver(id)
{
	g_held[id] = g_state == PLAYING
	g_with[id] = 0
}

public client_disconnected(id)
	g_held[id] = false

public spawned(id)
{
	if (!is_user_alive(id))
		return
#if defined SQUADS
	rules(id, "Battle Royale: Squads", "One life each. Stay inside the zone, open the crates, and be the last squad alive. The marks over the heads are your mates. /squad chooses them.")
#else
	rules(id, "Battle Royale", "One life. Stay inside the zone, open the crates, and be the last one alive.")
#endif
	if (g_held[id] && g_state == PLAYING) // (somebody new, or the game let them in)
		set_task(0.1, "leave", id)
	else
		set_task(0.2, "arm", id)
}

public leave(id)
	if (is_user_alive(id) && g_held[id] && g_state == PLAYING)
	{
		user_silentkill(id)
		client_print_color(id, print_team_default, "^4[Battle Royale]^1 You play from the next round.")
	}

public arm(id)
{
	if (!is_user_alive(id))
		return
	keep_weapons(id, START, sizeof START)
	cs_set_user_armor(id, 0, CS_ARMOR_NONE) // (the armor of the last set they bought: the game buys it again by itself)
	cs_set_user_bpammo(id, CSW_USP, 48)
	engclient_cmd(id, "weapon_usp")
}

// nobody hurts anybody between two rounds: the next one begins with everybody
public hurt(id, with, who)
{
#if defined SQUADS
	if (1 <= who <= MaxClients && who != id && same_squad(id, who))
		return HAM_SUPERCEDE
#endif
	return g_state == PLAYING ? HAM_IGNORED : HAM_SUPERCEDE
}

// nobody comes back before the round ends. The game has several rules for it (one for the people, others for the AI players), and
// all of them end here
public back(id)
	return g_state == PLAYING && g_held[id] && pev(id, pev_deadflag) != DEAD_NO ? HAM_SUPERCEDE : HAM_IGNORED

// and for the game they are about to die, so that it doesn't try. (With "now", who had their weapons chosen came back at once: it
// only asks for the time of death to be past)
public hold()
{
	if (g_state != PLAYING)
		return
	for (new id = 1; id <= MaxClients; id++)
		if (g_held[id] && is_user_connected(id) && !is_user_alive(id))
			put_off(id)
	open_near()
}

put_off(id)
{
	set_ent_data_float(id, "CBasePlayer", "csnz_flDiedAt", get_gametime() + 1.0)
	set_ent_data_float(id, "CBasePlayer", "m_fDeadTime", get_gametime() + 1.0)
}

public dying(victim, killer)
{
	if (g_state != PLAYING || !(1 <= killer <= MaxClients) || killer == victim || !is_user_alive(killer))
		return
	// what they carried is for who killed them
	new ids[32], num, name[32]
	get_user_weapons(victim, ids, num)
	for (new i = 0; i < num; i++)
	{
		get_weaponname(ids[i], name, charsmax(name))
		if (is_loot(name) && !carries_loot(killer))
			loot(killer, name)
	}
	cs_set_user_armor(killer, min(100, cs_get_user_armor(killer) + 35), CS_ARMOR_VESTHELM)
	set_user_health(killer, min(100, get_user_health(killer) + 25))
}

public killed(victim)
	if (g_state == PLAYING)
	{
		g_held[victim] = true
		g_dead[victim] = 0
		put_off(victim)
		set_task(0.1, "count")
	}

// ---- crates

drop_crate()
{
	new found, which = -1, num = min(g_nspots, sizeof g_spots)
	find_crates()
	for (new i = 0; i < num; i++)
		if (flat(g_spots[i], g_center) < g_radius * 0.8 && !crate_near(g_spots[i]) && !random(++found))
			which = i
	if (which < 0)
		return
	new e = box_at(g_spots[which], CRATE, GOLD)
	if (!e)
		return
	new Float:top[3]
	top = g_spots[which]
	top[2] += 400.0
	beam(0, g_spots[which], top, GOLD, 60, 25, 150)
}

// where they are now
const MAX_CRATES = 32
new Float:g_crate[MAX_CRATES][3], g_crates

find_crates()
{
	new e = -1
	g_crates = 0
	while (g_crates < MAX_CRATES && (e = engfunc(EngFunc_FindEntityByString, e, "classname", "info_target")) > 0)
		if (pev(e, pev_iuser4) == CRATE && !(pev(e, pev_flags) & FL_KILLME))
			pev(e, pev_origin, g_crate[g_crates++])
}

bool:crate_near(const Float:at[3])
{
	for (new i = 0; i < g_crates; i++)
		if (get_distance_f(at, g_crate[i]) < 220.0)
			return true
	return false
}

// for an AI player with nothing better than the pistol: the nearest crate nobody else is on the way to, that the zone won't reach first
crate_for(const Float:me[3], Float:reach, bool:taken[MAX_CRATES])
{
	new which = -1
	for (new i = 0; i < g_crates; i++)
	{
		new Float:cost = get_distance_f(me, g_crate[i]) + floatabs(me[2] - g_crate[i][2]) * 2.0
		if (!taken[i] && cost < reach && flat(g_crate[i], g_center) < (g_closing ? g_radius * 0.85 : g_radius * 0.95))
			reach = cost, which = i
	}
	if (which >= 0)
		taken[which] = true
	return which
}

public touched(e, id)
{
	if (1 <= id <= MaxClients && pev_valid(e) && pev(e, pev_iuser4) == CRATE && is_user_alive(id))
		open_crate(e, id)
}

// (next to it is enough: the AI players stop a step before)
open_near()
{
	new e = -1, Float:at[3], Float:me[3]
	while ((e = engfunc(EngFunc_FindEntityByString, e, "classname", "info_target")) > 0)
	{
		if (pev(e, pev_iuser4) != CRATE || (pev(e, pev_flags) & FL_KILLME))
			continue
		pev(e, pev_origin, at)
		FOR_ALIVE(id)
		{
			pev(id, pev_origin, me)
			if (flat(me, at) < 52.0 && floatabs(me[2] - at[2] - 24.0) < 50.0)
			{
				open_crate(e, id)
				break
			}
		}
	}
}

open_crate(e, id)
{
	set_pev(e, pev_iuser4, 0)
	set_pev(e, pev_solid, SOLID_NOT)
	set_pev(e, pev_flags, pev(e, pev_flags) | FL_KILLME)
	loot(id, LOOT[random(sizeof LOOT)])
	cs_set_user_armor(id, 100, CS_ARMOR_VESTHELM)
	set_user_health(id, min(100, get_user_health(id) + 40))
	client_cmd(id, "spk items/gunpickup2")
}

clear_crates()
{
	new e = -1
	while ((e = engfunc(EngFunc_FindEntityByString, e, "classname", "info_target")) > 0)
		if (pev(e, pev_iuser4) == CRATE)
			set_pev(e, pev_flags, pev(e, pev_flags) | FL_KILLME)
}

// ---- the round

Float:flat(const Float:a[3], const Float:b[3])
	return floatsqroot((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]))

alive(&last = 0)
{
	new num
	FOR_ALIVE(id)
		num++, last = id
	return num
}

// where crates can fall: all over the map, from the first round on. (Only where somebody had walked by, there were two or three at the
// beginning, and most fought a whole round with the pistol.) Without an answer, where people walk
places_known()
{
	if (g_num < 0)
	{
		g_num = get_places(g_places)
		if (g_num < 0)
			return false
		g_nspots = 0
		ask_spread()
		g_asked = 3
		return false
	}
	if (g_asked > 0)
	{
		new text[8]
		get_cvar_string("csnz_places", text, charsmax(text))
		if (text[0] == '?' && --g_asked > 0)
			return false
		g_asked = 0
		g_nspots = corners(g_spots, sizeof g_spots)
	}
	return true
}

begin()
{
	if (!places_known() || alive() < 2)
		return
	if (g_num)
		g_center = g_places[random(g_num)]
	else if (!walked_place(g_center))
		return
	g_round++
#if defined SQUADS
	squads_make() // (it moves them)
#endif
	// the first zone holds everybody
	new Float:at[3]
	g_first = 900.0
	FOR_ALIVE(id)
	{
		pev(id, pev_origin, at)
		g_first = floatmax(g_first, flat(at, g_center) + 200.0)
	}
	g_first = floatmin(g_first, 3500.0)
	g_radius = g_from = g_to = g_first
	g_state = PLAYING
	g_stage = -1
	g_closing = true
	g_time = 0
	arrayset(g_held, false, sizeof g_held)
#if !defined SQUADS
	new number[40]
	round_number(g_round, number, charsmax(number))
	tell(0, 255, 220, 80, 0.24, 3.0, "%s. The last one alive wins!", number)
#endif
	for (new i = 0; i < alive(); i++) // (one each: whoever gets there first)
		drop_crate()
	client_cmd(0, "spk radio/moveout")
}

public count()
{
	new last
	if (g_state != PLAYING)
		return
#if defined SQUADS
	if (squads_left(last) > 1)
		return
#else
	if (alive(last) > 1)
		return
#endif
	g_state = OVER
	g_time = 6
	clear_goal()
	set_cvar_string("csnz_goals", "")
	clear_crates()
	if (last)
	{
#if defined SQUADS
		squads_won(last)
#else
		new name[32]
		get_user_name(last, name, charsmax(name))
		add_frags(last, 5)
		tell(0, 120, 255, 120, 0.24, 5.0, "%s wins round %d!", name, g_round)
#endif
	}
	else
		tell(0, 220, 220, 220, 0.24, 5.0, "Nobody is left in round %d.", g_round)
	match_decided(g_round)
}

public watch()
{
	remember()
	if (g_state == WAITING)
	{
		if (g_time++ > 4)
		{
			match_rounds(5, 15, true)
			begin()
		}
		return
	}
	if (g_state == OVER)
	{
		if (--g_time > 0)
			return
		arrayset(g_held, false, sizeof g_held)
		for (new id = 1; id <= MaxClients; id++)
			if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
			{
				strip_if_alive(id)
				ExecuteHamB(Ham_CS_RoundRespawn, id)
			}
		g_state = WAITING
		g_time = 1
		return
	}
	zone()
	if (g_state != PLAYING)
		return
	if (!(g_ticks++ % max(7, 16 - alive() / 2)))
		drop_crate()
#if !defined SQUADS
	loot_bots()
#endif
	for (new id = 1; id <= MaxClients; id++)
		if (g_held[id] && is_user_connected(id) && !is_user_bot(id) && !is_user_alive(id) && ++g_dead[id] > 3)
#if defined SQUADS
			watch_mate(id)
	squads_second()
#else
			watch_another(id)
#endif
	draw()
	count()
}
strip_if_alive(id)
	if (is_user_alive(id))
		strip_user_weapons(id)

#if !defined SQUADS
// who has only the pistol goes for a crate (the rest, wherever the zone lets them)
loot_bots()
{
	static text[1400], one[64]
	new Float:at[3], bool:taken[MAX_CRATES], which
	text[0] = 0
	find_crates()
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id) || carries_loot(id))
			continue
		pev(id, pev_origin, at)
		if (flat(at, g_center) > g_radius * 0.95 || (which = crate_for(at, 2200.0, taken)) < 0)
			continue
		formatex(one, charsmax(one), "%d %.0f %.0f %.0f 30 %d;", id, g_crate[which][0], g_crate[which][1], g_crate[which][2] + 36.0, get_distance_f(at, g_crate[which]) < 300.0 ? 2 : 0)
		add(text, charsmax(text), one)
	}
	set_cvar_string("csnz_goals", text)
}
#endif

zone()
{
	if (--g_time <= 0)
	{
		if (g_closing && g_stage + 1 < sizeof STAGES) // closed: wait for the next
		{
			g_closing = false
			g_radius = g_from = g_to
			g_time = floatround(STAGES[++g_stage][1])
			g_to = g_first * STAGES[g_stage][0]
		}
		else if (!g_closing)
		{
			g_closing = true
			g_time = floatround(STAGES[g_stage][2])
			tell(0, 255, 90, 90, 0.24, 2.5, "The zone is closing!")
			client_cmd(0, "spk buttons/button2")
		}
	}
	if (g_closing && g_stage >= 0 && g_time > 0)
		g_radius = g_to + (g_from - g_to) * g_time / STAGES[g_stage][2]
	// (they go in a bit before it reaches them)
	set_goal(g_center, floatmax(g_closing ? g_radius * 0.8 : g_radius * 0.92, 60.0), 2)
	new Float:at[3], Float:hurt = STAGES[max(g_stage, 0)][3]
	FOR_ALIVE(id)
	{
		pev(id, pev_origin, at)
		if (flat(at, g_center) <= g_radius)
			continue
		if (!is_user_bot(id))
			fade(id)
		if (get_user_health(id) > hurt)
			set_user_health(id, get_user_health(id) - floatround(hurt))
		else
			user_kill(id, 1)
	}
}

fade(id)
{
	message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, id)
	write_short(1 << 12)
	write_short(0)
	write_short(0)
	write_byte(255)
	write_byte(0)
	write_byte(120)
	write_byte(70)
	message_end()
}

draw()
{
	new left = alive(), Float:me[3], Float:a[3], Float:b[3], Float:turn, way[8], zone_is[32]
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		pev(id, pev_origin, me)
		new Float:off = flat(me, g_center)
		// the wall, where it's nearest to them
		if (floatabs(off - g_radius) < 1300.0 && g_radius > 20.0)
		{
			new Float:mid = floatatan2(me[1] - g_center[1], me[0] - g_center[0], degrees), Float:step = floatmin(30.0, 110.0 / g_radius * 57.3)
			for (new i = -5; i <= 5; i++)
			{
				turn = mid + step * i
				a[0] = b[0] = g_center[0] + g_radius * floatcos(turn, degrees)
				a[1] = b[1] = g_center[1] + g_radius * floatsin(turn, degrees)
				a[2] = me[2] - 60.0
				b[2] = me[2] + 200.0
				beam(id, a, b, PINK, 11, 20, 130)
			}
		}
		way_to(id, g_center, way, charsmax(way))
		if (g_closing && g_time > 0)
			formatex(zone_is, charsmax(zone_is), "closing, %d", g_time)
		else if (!g_closing)
			formatex(zone_is, charsmax(zone_is), "closes in %d", g_time)
		else
			copy(zone_is, charsmax(zone_is), "closed")
		if (off > g_radius && is_user_alive(id))
			tell(id, 255, 60, 60, 0.08, 1.2, "OUTSIDE THE ZONE! It is %s, %d m   %d alive", way, floatround((off - g_radius) / 40.0) + 1, left)
		else
			tell(id, 255, 170, 230, 0.08, 1.2, "%d alive   Zone: %s   Its middle: %s", left, zone_is, way)
#if defined SQUADS
		squads_show(id)
#endif
	}
}

#if defined SQUADS
// ---- squads

new g_squad[33], g_squads, Float:g_sent[33][3], bool:g_following[33]

squads_begin()
{
	create_cvar("csnz_squads", "")
	create_cvar("csnz_goals", "")
	set_task(0.1, "squads_mark", 0, "", 0, "b")
	register_clcmd("chooseteam", "squad_ask")
	register_clcmd("say /squad", "squad_ask")
	register_clcmd("say_team /squad", "squad_ask")
}

// with whom: those who choose the same letter begin the next round together
public squad_ask(id)
{
	new m = menu_create("Your squad from the next round", "squad_said"), line[96], name[32]
	menu_additem(m, g_with[id] ? "Any" : "Any *")
	for (new q = 1; q <= 6; q++)
	{
		new len = formatex(line, charsmax(line), "%c%s", 'A' + q - 1, g_with[id] == q ? " *" : "")
		for (new o = 1; o <= MaxClients; o++)
			if (g_with[o] == q && o != id && is_user_connected(o))
			{
				get_user_name(o, name, charsmax(name))
				len += formatex(line[len], charsmax(line) - len, "  %s", name)
			}
		menu_additem(m, line)
	}
	menu_setprop(m, MPROP_EXIT, MEXIT_NEVER)
	menu_setprop(m, MPROP_PERPAGE, 0)
	menu_for(id, m, 15)
	return PLUGIN_HANDLED
}

public squad_said(id, menu, item)
{
	if (0 <= item <= 6 && is_user_connected(id))
	{
		g_with[id] = item
		if (item)
		{
			new name[32]
			get_user_name(id, name, charsmax(name))
			client_print_color(0, print_team_default, "^4[Battle Royale]^1 %s wants to be in squad %c. ^4/squad^1 to go with them.", name, 'A' + item - 1)
		}
	}
	menu_destroy(menu)
	return PLUGIN_HANDLED
}

// a small V over each mate, that only their squad sees
public squads_mark()
{
	new Float:a[3], Float:b[3], Float:c[3], Float:side[3]
	for (new id = 1; id <= MaxClients; id++)
	{
		if (g_state != PLAYING || !g_squad[id] || !is_user_connected(id) || is_user_bot(id))
			continue
		pev(id, pev_origin, a)
		FOR_ALIVE(o)
		{
			if (o == id || !same_squad(id, o) || (!is_user_alive(id) && pev(id, pev_iuser2) == o))
				continue
			pev(o, pev_origin, b)
			new Float:far_ = floatmax(get_distance_f(a, b), 1.0), Float:size = floatclamp(far_ * 0.018, 5.0, 40.0)
			side[0] = (b[1] - a[1]) / far_ * size
			side[1] = (a[0] - b[0]) / far_ * size
			b[2] += pev(o, pev_flags) & FL_DUCKING ? 30.0 : 46.0
			for (new k = -1; k <= 1; k += 2)
			{
				c[0] = b[0] + side[0] * k
				c[1] = b[1] + side[1] * k
				c[2] = b[2] + size
				beam(id, b, c, { 80, 220, 255 }, 2, clamp(floatround(size * 2.0), 10, 60), 230)
			}
		}
	}
}

smallest_squad()
{
	new best = 1, least = 99
	for (new q = 1; q <= g_squads; q++)
	{
		new n
		for (new id = 1; id <= MaxClients; id++)
			if (g_squad[id] == q)
				n++
		if (n < least)
			least = n, best = q
	}
	return best
}

squads_tell()
{
	new text[33]
	for (new id = 1; id <= MaxClients && id < sizeof text; id++)
		text[id - 1] = g_squad[id] ? 'a' + g_squad[id] - 1 : '0'
	set_cvar_string("csnz_squads", text)
}

bool:same_squad(a, b)
	return g_squad[a] && g_squad[a] == g_squad[b]

// the people together, the AI players with whoever is short. Two each up to eight players, three up to fourteen, four from there
squads_make()
{
	new order[32], num, size
	for (new bots = 0; bots < 2; bots++)
	{
		new from = num
		FOR_ALIVE(id)
			if (is_user_bot(id) == bots)
				order[num++] = id
		for (new i = num - 1; i > from; i--)
		{
			new k = from + random(i - from + 1), was = order[i]
			order[i] = order[k]
			order[k] = was
		}
	}
	size = num <= 8 ? 2 : num <= 14 ? 3 : 4
	g_squads = max(2, (num + size - 1) / size)
	arrayset(g_squad, 0, sizeof g_squad)
	// (those who asked for the same letter together, then the other people in whole squads; the AI players go one by one to the smallest)
	new squad
	for (new q = 1; q <= 7; q++)
	{
		new in = size
		for (new i = 0; i < num; i++)
		{
			new id = order[i]
			if (is_user_bot(id) || (q == 7 ? g_with[id] != 0 : g_with[id] != q))
				continue
			if (in == size && squad < g_squads)
				squad++, in = 0
			g_squad[id] = in < size ? squad : smallest_squad()
			in = min(in + 1, size)
		}
	}
	for (new i = 0; i < num; i++)
		if (is_user_bot(order[i]))
			g_squad[order[i]] = smallest_squad()
	new bool:rivals
	for (new i = 1; i < num; i++)
		rivals = rivals || g_squad[order[i]] != g_squad[order[0]]
	for (new i = 0; !rivals && i < num; i++) // (everybody asked for the same one, and there is nobody else to play against)
		g_squad[order[i]] = 1 + i % g_squads
	squads_tell()
	arrayset(g_following, false, sizeof g_following)
	new number[40]
	round_number(g_round, number, charsmax(number))
	tell(0, 255, 220, 80, 0.24, 3.0, "%s. %d squads of up to %d: the last one wins!", number, g_squads, size)
	squads_apart(order, num)
	// each squad begins together: next to the first of it
	for (new i = 0; i < num; i++)
	{
		new id = order[i], first
		for (new k = 0; k < i && !first; k++)
			if (g_squad[order[k]] == g_squad[id])
				first = order[k]
		if (first)
			next_to(id, first)
	}
}

// the first of each squad, as far from the other squads as the map allows: the open places botassist knows, and where the game
// put everybody
squads_apart(const order[], num)
{
	new Float:where[MAX_PLACES + 32][3], Float:taken[34][3], many, squads
	for (new i = 0; i < g_num; i++)
		where[many++] = g_places[i]
	for (new i = 0; i < num; i++)
		pev(order[i], pev_origin, where[many++])
	for (new squad = 1; squad <= g_squads; squad++)
	{
		new first
		for (new i = 0; i < num && !first; i++)
			if (g_squad[order[i]] == squad)
				first = order[i]
		if (!first)
			continue
		new best = -1, Float:best_far = -1.0
		for (new i = 0; i < many; i++)
		{
			new Float:far_ = squads ? 99999.0 : random_float(0.0, 1.0) // (the first squad: anywhere)
			for (new k = 0; k < squads; k++)
				far_ = floatmin(far_, get_distance_f(where[i], taken[k]))
			if (far_ <= best_far)
				continue
			engfunc(EngFunc_TraceHull, where[i], where[i], DONT_IGNORE_MONSTERS, HULL_HUMAN, first, 0)
			if (get_tr2(0, TR_StartSolid) || get_tr2(0, TR_AllSolid))
				continue
			best = i
			best_far = far_
		}
		if (best < 0)
			continue
		taken[squads++] = where[best]
		engfunc(EngFunc_SetOrigin, first, where[best])
		set_pev(first, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
	}
}

next_to(id, mate)
{
	new Float:at[3], Float:to[3]
	pev(mate, pev_origin, at)
	at[2] += 4.0
	for (new i = 0; i < 12; i++)
	{
		new Float:turn = 45.0 * i + 20.0, Float:far_ = i < 8 ? 70.0 : 120.0
		to[0] = at[0] + floatcos(turn, degrees) * far_
		to[1] = at[1] + floatsin(turn, degrees) * far_
		to[2] = at[2]
		engfunc(EngFunc_TraceHull, at, to, IGNORE_MONSTERS, HULL_HUMAN, mate, 0)
		new Float:part
		get_tr2(0, TR_flFraction, part)
		if (part < 1.0)
			continue
		engfunc(EngFunc_TraceHull, to, to, DONT_IGNORE_MONSTERS, HULL_HUMAN, id, 0)
		if (get_tr2(0, TR_StartSolid) || get_tr2(0, TR_AllSolid))
			continue
		new Float:low[3]
		low = to
		low[2] -= 80.0
		engfunc(EngFunc_TraceHull, to, low, IGNORE_MONSTERS, HULL_HUMAN, id, 0)
		get_tr2(0, TR_flFraction, part)
		if (part >= 1.0) // (nothing under it)
			continue
		engfunc(EngFunc_SetOrigin, id, to)
		set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
		return
	}
}

squads_left(&last)
{
	new num, bool:seen[34]
	FOR_ALIVE(id)
		if (g_squad[id] && !seen[g_squad[id]])
			seen[g_squad[id]] = true, num++, last = id
	return num
}

squads_won(who)
{
	new names[128], name[32]
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && same_squad(id, who))
		{
			add_frags(id, is_user_alive(id) ? 5 : 3)
			get_user_name(id, name, charsmax(name))
			format(names, charsmax(names), "%s%s%s", names, names[0] ? ", " : "", name)
		}
	tell(0, 120, 255, 120, 0.24, 5.0, "Round %d is for^n%s", g_round, names)
	set_cvar_string("csnz_goals", "")
	set_cvar_string("csnz_squads", "")
}

leader_of(id)
{
	new bot
	FOR_ALIVE(o)
		if (same_squad(id, o))
		{
			if (!is_user_bot(o))
				return o
			if (!bot)
				bot = o
		}
	return bot
}

// who is left of the squad: and the AI players stay with the person, or with the first of them
squads_second()
{
	static text[1400], one[64]
	text[0] = 0
	new Float:at[3], bool:taken[MAX_CRATES], which
	find_crates()
	FOR_ALIVE(id)
	{
		if (!g_squad[id] && g_state == PLAYING && g_squads) // (who came in after the beginning)
		{
			g_squad[id] = smallest_squad()
			squads_tell()
		}
		if (!is_user_bot(id))
			continue
		// (a weapon first, when there's one near; the first of the squad looks for it farther)
		new boss = leader_of(id)
		pev(id, pev_origin, at)
		if (!carries_loot(id) && (which = crate_for(at, !boss || boss == id ? 2200.0 : 900.0, taken)) >= 0)
		{
			g_following[id] = false
			formatex(one, charsmax(one), "%d %.0f %.0f %.0f 30 %d;", id, g_crate[which][0], g_crate[which][1], g_crate[which][2] + 36.0, get_distance_f(at, g_crate[which]) < 300.0 ? 2 : 0)
			add(text, charsmax(text), one)
			continue
		}
		if (!boss || boss == id)
			continue
		pev(boss, pev_origin, at)
		if (flat(at, g_center) > g_radius * 0.9) // (not behind them out of the zone)
		{
			g_following[id] = false
			continue
		}
		if (!g_following[id] || get_distance_f(at, g_sent[id]) > 220.0)
			g_sent[id] = at, g_following[id] = true
		formatex(one, charsmax(one), "%d %.0f %.0f %.0f 330 0;", id, g_sent[id][0], g_sent[id][1], g_sent[id][2])
		add(text, charsmax(text), one)
	}
	set_cvar_string("csnz_goals", text)
}

squads_show(id)
{
	new text[160], name[32], num
	for (new o = 1; o <= MaxClients; o++)
		if (o != id && is_user_connected(o) && same_squad(id, o))
		{
			get_user_name(o, name, charsmax(name))
			if (is_user_alive(o))
				format(text, charsmax(text), "%s%s: %d^n", text, name, get_user_health(o))
			else
				format(text, charsmax(text), "%s%s: dead^n", text, name)
			num++
		}
	if (!num)
		return
	if (reading_rules(id))
		return
	set_hudmessage(120, 220, 255, 0.02, 0.32, 0, 0.0, 1.3, 0.0, 0.2, TEXT_LEFT)
	show_hudmessage(id, "Your squad^n%s", text)
}

// through the eyes of the squad while somebody of it is left
watch_mate(id)
{
	new boss = leader_of(id), who = pev(id, pev_iuser2)
	if (!boss || (1 <= who <= MaxClients && is_user_alive(who) && same_squad(id, who)))
	{
		watch_another(id)
		return
	}
	watch_another(id)
	for (new i = 0; i < 32; i++)
	{
		who = pev(id, pev_iuser2)
		if (1 <= who <= MaxClients && same_squad(id, who))
			break
		engclient_cmd(id, "follownext", "0")
	}
}
#endif
