// Retakes: the bomb is already planted. The Terrorists hold the site and the Counter-Terrorists, one or two more, come from
// everywhere around it to take it back. Rounds of half a minute with the best part of a round of the bomb.
// When they do, the sides change; also when the Terrorists hold three in a row.
// The idea is the retakes servers' of Counter-Strike. Written from scratch.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>

enum { R_NONE, R_SETUP, R_PLANT, R_LIVE }
enum { PISTOLS, SMALL, FULL }
new const TYPES[][] = { "Pistols", "Light weapons", "Rifles" }
new const RIFLES_T[][] = { "weapon_ak47", "weapon_galil", "weapon_sg552" }
new const RIFLES_CT[][] = { "weapon_m4a1", "weapon_famas", "weapon_aug" }
new const LIGHT[][] = { "weapon_mp5", "weapon_ump45", "weapon_p90", "weapon_m3", "weapon_xm1014", "weapon_scout", "weapon_mac10" }
new const PISTOL[][] = { "weapon_glock18", "weapon_usp", "weapon_p228", "weapon_deagle" }
const MAX_SITES = 3
const SPOTS = 16

new g_site[MAX_SITES], Float:g_middle[MAX_SITES][3], g_sites
new Float:g_in[MAX_SITES][SPOTS][3], g_nin[MAX_SITES], Float:g_out[MAX_SITES][SPOTS][3], g_nout[MAX_SITES]
new g_asking = -1 // which list: a site's places inside, then the ones around it
new g_state, Float:g_began, Float:g_due, g_round, g_type, g_now, g_planter, g_tries, Float:g_plantedAt, Float:g_bomb[3], g_timer, g_balance
new g_won[3], g_held_in_a_row
new g_gun[33][3], bool:g_sniper[33], bool:g_noMap

public plugin_init()
{
	register_plugin("Other: Retakes", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	for (new i = 0; i < sizeof GOALS; i++)
		create_cvar(GOALS[i], "")
	create_cvar("csnz_places", "")
	g_timer = get_cvar_num("mp_c4timer")
	set_cvar_num("mp_c4timer", 40)
	if (cvar_exists("mp_autoteambalance")) // (one side is smaller on purpose)
	{
		g_balance = get_cvar_num("mp_autoteambalance")
		set_cvar_num("mp_autoteambalance", 0)
	}
	register_clcmd("say /guns", "choose")
	register_clcmd("say_team /guns", "choose")
	set_task(1.0, "find_sites")
	set_task(0.1, "tick", 0, "", 0, "b")
	set_task(1.0, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	set_cvar_num("mp_c4timer", g_timer)
	if (cvar_exists("mp_autoteambalance"))
		set_cvar_num("mp_autoteambalance", g_balance)
	forget_all()
}

public client_putinserver(id)
{
	g_held[id] = g_state != R_NONE
	g_gun[id][1] = g_gun[id][2] = 0
	g_sniper[id] = false
}

public client_disconnected(id)
	g_held[id] = false

// ---- the sites, and where to stand

public find_sites()
{
	static const KINDS[][] = { "func_bomb_target", "info_bomb_target" }
	for (new k = 0; k < sizeof KINDS; k++)
	{
		new e = -1
		while (g_sites < MAX_SITES && (e = engfunc(EngFunc_FindEntityByString, e, "classname", KINDS[k])) > 0)
		{
			new Float:a[3], Float:b[3]
			pev(e, pev_absmin, a)
			pev(e, pev_absmax, b)
			for (new i = 0; i < 3; i++)
				g_middle[g_sites][i] = (a[i] + b[i]) / 2.0
			g_site[g_sites++] = e
		}
	}
	if (!g_sites)
	{
		g_noMap = true
		log_amx("Retakes: this map has no bomb site")
		return
	}
	g_asking = 0
	ask()
	set_task(0.2, "answers", 7, "", 0, "b")
}

ask()
{
	new text[80], s = g_asking / 2
	if (g_asking % 2)
		formatex(text, charsmax(text), "?near %.0f %.0f %.0f 1000 2300", g_middle[s][0], g_middle[s][1], g_middle[s][2])
	else
		formatex(text, charsmax(text), "?near %.0f %.0f %.0f 0 520", g_middle[s][0], g_middle[s][1], g_middle[s][2])
	set_cvar_string("csnz_places", text)
}

public answers()
{
	static text[900]
	new one[48], x[12], y[12], z[12], Float:at[3], s = g_asking / 2, num
	get_cvar_string("csnz_places", text, charsmax(text))
	if (text[0] == '?')
		return
	while (num < SPOTS && text[0])
	{
		strtok(text, one, charsmax(one), text, charsmax(text), ';')
		if (parse(one, x, charsmax(x), y, charsmax(y), z, charsmax(z)) < 3)
			break
		at[0] = str_to_float(x)
		at[1] = str_to_float(y)
		at[2] = str_to_float(z)
		if (!fits(at))
			continue
		if (g_asking % 2)
			g_out[s][num++] = at
		else
			g_in[s][num++] = at
	}
	if (g_asking % 2)
		g_nout[s] = num
	else
		g_nin[s] = num
	if (++g_asking < g_sites * 2)
	{
		ask()
		return
	}
	remove_task(7)
	g_asking = -1
	new good
	for (s = 0; s < g_sites; s++) // (a site nobody can stand in, or without anything around, isn't used)
		if (g_nin[s] >= 3 && g_nout[s] >= 3)
		{
			if (good != s)
			{
				g_site[good] = g_site[s]
				g_middle[good] = g_middle[s]
				g_nin[good] = g_nin[s]
				g_nout[good] = g_nout[s]
				for (new i = 0; i < SPOTS; i++)
					g_in[good][i] = g_in[s][i], g_out[good][i] = g_out[s][i]
			}
			good++
		}
	log_amx("Retakes: %d bomb sites, %d of them with places to stand", g_sites, good)
	g_sites = good
	g_noMap = !good
}

bool:fits(const Float:at[3])
{
	engfunc(EngFunc_TraceHull, at, at, IGNORE_MONSTERS, HULL_HUMAN, 0, 0)
	return !get_tr2(0, TR_StartSolid) && !get_tr2(0, TR_AllSolid)
}

bool:in_site(s, const Float:at[3])
{
	new Float:a[3], Float:b[3]
	pev(g_site[s], pev_absmin, a)
	pev(g_site[s], pev_absmax, b)
	return a[0] + 8.0 < at[0] < b[0] - 8.0 && a[1] + 8.0 < at[1] < b[1] - 8.0 && a[2] - 40.0 < at[2] < b[2] + 40.0
}

// ---- the round. It's Original's: it begins, ends and counts by itself

public tick()
{
	if (g_noMap || g_asking >= 0 || !g_sites)
		return
	new Float:began = get_gamerules_float("CHalfLifeMultiplay", "csnz_round_start"), Float:now = get_gametime()
	if (began != g_began)
	{
		g_began = began
		new_round(now)
	}
	else if (g_state == R_SETUP && now >= g_due)
		setup(now)
	else if (g_state == R_PLANT && now >= g_due)
		plant(now)
}

new_round(Float:now)
{
	arrayset(g_held, false, sizeof g_held)
	clear_goal(1)
	clear_goal(2)
	new t = rounds_won(1), ct = rounds_won(2)
	new bool:retook = ct > g_won[2], bool:kept = t > g_won[1]
	g_won[1] = t
	g_won[2] = ct
	if (kept)
		g_held_in_a_row++
	if (g_round && (retook || g_held_in_a_row >= 3))
	{
		client_print_color(0, print_team_default, "^4[Retakes]^1 %s", retook ? "The site was taken back: the sides change." : "Three in a row: the sides change.")
		for (new id = 1; id <= MaxClients; id++)
			if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
				put_in(id, 3 - get_user_team(id))
		g_held_in_a_row = 0
	}
	even_out()
	g_state = R_SETUP
	g_due = now + 0.4
}

put_in(id, side)
	if (get_user_team(id) != side)
		cs_set_user_team(id, side == 1 ? CS_TEAM_T : CS_TEAM_CT, CS_NORESET)

count_side(side)
{
	new num
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && get_user_team(id) == side)
			num++
	return num
}

// a few less to hold it than to take it back
even_out()
{
	new t = count_side(1), all = t + count_side(2), want = max(1, all * 45 / 100)
	while (t != want && all > 1)
	{
		new from = t > want ? 1 : 2, found, who
		for (new bots = 1; bots >= 0 && !who; bots--) // (the AI players first)
			for (new id = 1; id <= MaxClients; id++)
				if (is_user_connected(id) && get_user_team(id) == from && is_user_bot(id) == bots && !random(++found))
					who = id
		if (!who)
			break
		put_in(who, 3 - from)
		t += from == 1 ? -1 : 1
	}
}

setup(Float:now)
{
	if (count_side(1) < 1 || count_side(2) < 1)
	{
		g_state = R_NONE
		return
	}
	g_round++
	g_now = random(g_sites)
	g_type = g_round <= 2 ? PISTOLS : random(100) < 62 ? FULL : random(100) < 60 ? SMALL : PISTOLS
	new awps[3], order[32], num, place
	FOR_ALIVE(id)
		order[num++] = id
	SortIntegers(order, num, Sort_Random)
	// who plants: a place of the site where it can be done
	g_planter = 0
	new bool:used[2][SPOTS]
	for (new i = 0; i < num && !g_planter; i++)
		if (get_user_team(order[i]) == 1)
			g_planter = order[i]
	for (new i = 0; i < num; i++)
	{
		new id = order[i], side = get_user_team(id)
		if (side == 1)
		{
			place = -1
			for (new k = 0; k < g_nin[g_now]; k++)
				if (!used[0][k] && (place < 0 || id == g_planter) && (id != g_planter || in_site(g_now, g_in[g_now][k])))
				{
					place = k
					if (id != g_planter || !random(3))
						break
				}
			if (place < 0 && id == g_planter)
				move_to(id, g_middle[g_now], g_out[g_now][0])
			else
			{
				if (place < 0)
					place = random(g_nin[g_now])
				used[0][place] = true
				move_to(id, g_in[g_now][place], g_out[g_now][random(g_nout[g_now])])
			}
		}
		else
		{
			place = random(g_nout[g_now])
			for (new k = 0; k < g_nout[g_now] && used[1][place]; k++)
				place = (place + 1) % g_nout[g_now]
			used[1][place] = true
			move_to(id, g_out[g_now][place], g_middle[g_now])
		}
		arm(id, side, awps)
		rules(id, "Retakes", "The bomb is planted! Terrorists hold the site, Counter-Terrorists take it back. /guns: your rifle.")
	}
	give_item(g_planter, "weapon_c4")
	cs_set_user_plant(g_planter, 1, 0) // (only who carries it is "in the bomb zone" for the game)
	engclient_cmd(g_planter, "weapon_c4")
	g_tries = 0
	g_state = R_PLANT
	g_due = floatmax(now + 0.5, g_began)
}

move_to(id, const Float:at[3], const Float:look[3])
{
	new Float:to[3], Float:view[3]
	to = at
	engfunc(EngFunc_SetOrigin, id, to)
	set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
	view[1] = floatatan2(look[1] - at[1], look[0] - at[0], degrees)
	if (free_way(id, at, view[1]) < 260.0) // (not with the nose to a wall or a box)
	{
		new Float:best = 0.0, Float:turn = view[1]
		for (new i = 0; i < 12; i++)
		{
			new Float:way = turn + 30.0 * i, Float:far_ = free_way(id, at, way)
			if (far_ > best)
				best = far_, view[1] = way
		}
	}
	set_pev(id, pev_angles, view)
	set_pev(id, pev_v_angle, view)
	set_pev(id, pev_fixangle, 1)
}

Float:free_way(id, const Float:at[3], Float:way)
{
	new Float:from[3], Float:to[3], Float:part
	from = at
	from[2] += 17.0
	to[0] = from[0] + floatcos(way, degrees) * 1200.0
	to[1] = from[1] + floatsin(way, degrees) * 1200.0
	to[2] = from[2]
	engfunc(EngFunc_TraceLine, from, to, IGNORE_MONSTERS, id, 0)
	get_tr2(0, TR_flFraction, part)
	return part * 1200.0
}

arm(id, side, awps[3])
{
	new names[4][24], num = 2
	copy(names[0], charsmax(names[]), "weapon_knife")
	copy(names[1], charsmax(names[]), g_type == PISTOLS && is_user_bot(id) ? PISTOL[random(sizeof PISTOL)] : side == 1 ? PISTOL[0] : PISTOL[1])
	if (g_type == SMALL)
		copy(names[num++], charsmax(names[]), LIGHT[random(sizeof LIGHT)])
	else if (g_type == FULL)
	{
		if (!awps[side] && (is_user_bot(id) ? !random(4) : g_sniper[id]))
			copy(names[num++], charsmax(names[]), "weapon_awp"), awps[side]++
		else
		{
			new gun = is_user_bot(id) ? random(3) : g_gun[id][side]
			copy(names[num++], charsmax(names[]), side == 1 ? RIFLES_T[gun] : RIFLES_CT[gun])
		}
	}
	strip_user_weapons(id)
	for (new i = 0; i < num; i++)
	{
		give_item(id, names[i])
		new w = get_weaponid(names[i])
		if (w && w != CSW_KNIFE)
			cs_set_user_bpammo(id, w, w == CSW_AWP || w == CSW_SCOUT ? 20 : w == CSW_M3 || w == CSW_XM1014 ? 24 : i == 1 ? 60 : 90)
	}
	if (g_type != PISTOLS && random(100) < 60)
		give_item(id, "weapon_hegrenade")
	if (random(100) < 55)
		give_item(id, "weapon_flashbang")
	if (g_type == FULL && random(100) < 30)
		give_item(id, "weapon_smokegrenade")
	set_user_health(id, 100)
	cs_set_user_armor(id, g_type == PISTOLS ? 50 : 100, g_type == PISTOLS ? CS_ARMOR_KEVLAR : CS_ARMOR_VESTHELM)
	if (side == 2 && (g_type != PISTOLS || random(2)))
		cs_set_user_defuse(id, 1)
	engclient_cmd(id, names[num - 1])
}

// the game's own planting, without its three seconds
plant(Float:now)
{
	g_due = now + 0.3
	if (!is_user_alive(g_planter) || !user_has_weapon(g_planter, CSW_C4))
	{
		if (g_tries && is_user_connected(g_planter)) // (it's down)
			planted(now)
		else
			g_state = R_NONE
		return
	}
	new c4 = weapon_of(g_planter, "weapon_c4")
	if (++g_tries > 8 || !c4)
	{
		log_amx("Retakes: the bomb couldn't be planted (%d)", c4)
		g_state = R_NONE
		return
	}
	if (g_tries == 4) // (not a place for it: another)
		for (new k = 0; k < g_nin[g_now]; k++)
			if (in_site(g_now, g_in[g_now][k]) && !random(2))
			{
				move_to(g_planter, g_in[g_now][k], g_out[g_now][0])
				return
			}
	set_ent_data(c4, "CC4", "m_bBombPlacedAnimation", true)
	set_ent_data(c4, "CC4", "m_bStartedArming", true)
	set_ent_data_float(c4, "CC4", "m_fArmedTime", 0.0)
	pev(g_planter, pev_origin, g_bomb)
	ExecuteHamB(Ham_Weapon_PrimaryAttack, c4)
	if (!user_has_weapon(g_planter, CSW_C4))
		planted(now)
}

planted(Float:now)
{
	g_state = R_LIVE
	g_plantedAt = now
	set_goal(g_bomb, 420.0, 1, 1)
	set_goal(g_bomb, 160.0, 0, 2)
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id))
			continue
		if (!is_user_alive(id))
			g_held[id] = true
		else if (get_user_team(id) == 1)
			tell(id, 255, 120, 80, 0.22, 3.0, "HOLD THE SITE^n%s", TYPES[g_type])
		else
			tell(id, 110, 170, 255, 0.22, 3.0, "TAKE IT BACK^n%s", TYPES[g_type])
	}
}

public watch()
{
	if (g_noMap)
	{
		tell(0, 255, 90, 90, 0.1, 1.2, "This map has no bomb sites. Retakes is for the de_ maps.")
		return
	}
	if (g_state != R_LIVE)
		return
	new left = max(0, floatround(40.0 - (get_gametime() - g_plantedAt))), way[8], Float:at[3]
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		pev(id, pev_origin, at)
		way_to(id, g_bomb, way, charsmax(way))
		mark(id, 0, g_bomb, { 255, 120, 40 }, 2, "Bomb")
		set_hudmessage(left > 10 ? 255 : 255, left > 10 ? 200 : 60, 60, -1.0, 0.1, 0, 0.0, 1.2, 0.1, 0.3, TEXT_TOP)
		show_hudmessage(id, "Bomb: %d s   %s, %d m", left, way, floatround(get_distance_f(at, g_bomb) / 40.0))
	}
}

// ---- the rifle each one likes

public choose(id)
{
	new m = menu_create("Retakes: your weapons in the rounds with rifles", "chosen"), line[48]
	for (new i = 0; i < 3; i++)
	{
		formatex(line, charsmax(line), "Terrorist: %s%s", RIFLES_T[i][7], g_gun[id][1] == i ? " *" : "")
		menu_additem(m, line)
	}
	for (new i = 0; i < 3; i++)
	{
		formatex(line, charsmax(line), "Counter-Terrorist: %s%s", RIFLES_CT[i][7], g_gun[id][2] == i ? " *" : "")
		menu_additem(m, line)
	}
	formatex(line, charsmax(line), "The AWP, when nobody else has it: %s", g_sniper[id] ? "yes" : "no")
	menu_additem(m, line)
	menu_display(id, m)
	return PLUGIN_HANDLED
}

public chosen(id, menu, item)
{
	menu_destroy(menu)
	if (item < 0)
		return PLUGIN_HANDLED
	if (item < 3)
		g_gun[id][1] = item
	else if (item < 6)
		g_gun[id][2] = item - 3
	else
		g_sniper[id] = !g_sniper[id]
	choose(id)
	return PLUGIN_HANDLED
}
