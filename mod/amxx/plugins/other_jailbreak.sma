// Jailbreak: a few guards with guns, and prisoners with their fists, on the jb_ and jail_ maps. One of the guards is the warden and
// gives the orders from a menu; the guards only shoot whoever rebels. Who attacks a guard or takes a gun is a rebel, and glows red.
// The last prisoner chooses how it ends. The AI players play both sides: as prisoners they obey, until one thinks nobody is looking.
// The rules are the community's; this is written from scratch.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <csnz_rounds>

new const GUARD[][] = { "weapon_knife", "weapon_deagle", "weapon_m4a1" }
new const PRISONER[][] = { "weapon_knife" }
new const DUEL[][] = { "weapon_knife", "weapon_deagle" }
const KEYS = MENU_KEY_1 | MENU_KEY_2 | MENU_KEY_3 | MENU_KEY_4 | MENU_KEY_5 | MENU_KEY_0
const LAST_KEYS = MENU_KEY_1 | MENU_KEY_2 | MENU_KEY_3
enum { NOTHING, COME, STAY, FREE_DAY, BOX }
enum { NO_DUEL, KNIVES, DEAGLES }

new g_warden, g_order, Float:g_orderAt[3], bool:g_rebel[33], bool:g_guard[33], bool:g_open, g_wrong[33]
new g_duel, g_duelists[2], g_last, bool:g_asked, Float:g_plot[33], g_beamTime

public plugin_precache()
	precache_beam()

public plugin_init()
{
	register_plugin("Other: Jailbreak", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	bots_ready()
	rounds_begin("Jailbreak", 3, 420, 5)
	roles_wished("Prisoner", "Guard")
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_menucmd(register_menuid("CsnzWarden"), KEYS, "ordered")
	register_menucmd(register_menuid("CsnzLast"), LAST_KEYS, "last_wish")
	register_clcmd("say menu", "ask_menu")
	register_clcmd("say /menu", "ask_menu")
}

// ---- the rounds

public round_roles()
{
	new bool:taken[33], guards = max(1, (count_side(0, false) + 1) / 4), id
	bots_forget()
	arrayset(g_guard, false, sizeof g_guard)
	arrayset(g_rebel, false, sizeof g_rebel)
	arrayset(g_wrong, 0, sizeof g_wrong)
	g_warden = g_last = g_duelists[0] = g_duelists[1] = 0
	g_order = NOTHING
	g_duel = NO_DUEL
	g_open = g_asked = false
	for (new i = 0; i < guards; i++)
		if ((id = next_of(taken, 2)))
			g_guard[id] = true
	for (id = 1; id <= MaxClients; id++)
		if (playing(id))
			put_in_side(id, g_guard[id] ? 2 : 1)
}

public round_arm(id)
{
	set_user_rendering(id)
	rules(id, "Jailbreak", "Guards give orders and shoot only rebels. Prisoners obey... or don't. Say menu for the warden's orders.")
	if (g_guard[id])
	{
		keep_weapons(id, GUARD, sizeof GUARD)
		cs_set_user_bpammo(id, CSW_M4A1, 180)
		cs_set_user_bpammo(id, CSW_DEAGLE, 70)
		cs_set_user_armor(id, 100, CS_ARMOR_VESTHELM)
		set_user_health(id, 150)
		return
	}
	keep_weapons(id, PRISONER, sizeof PRISONER)
	cs_set_user_armor(id, 0, CS_ARMOR_NONE)
	leave_alone(id, true)
	calm(id, true)
	g_plot[id] = get_gametime() + random_float(40.0, 150.0)
}

public round_go()
{
	new_warden()
	tell(0, 255, 200, 60, 0.24, 4.0, "The day begins. The warden opens the cells.")
}

new_warden()
{
	g_warden = 0
	for (new pass = 0; pass < 2 && !g_warden; pass++) // (a person first)
		FOR_ALIVE(id)
			if (g_guard[id] && is_user_bot(id) == pass)
			{
				g_warden = id
				break
			}
	if (!g_warden)
		return
	new name[32]
	get_user_name(g_warden, name, charsmax(name))
	client_print_color(0, print_team_default, "^4[Jailbreak]^1 The warden is ^4%s^1.", name)
	set_user_rendering(g_warden, kRenderFxGlowShell, 40, 120, 255, kRenderNormal, 12)
	menu(g_warden)
}

public killed(victim, killer)
{
	set_user_rendering(victim)
	leave_alone(victim, false)
	bot_free(victim)
	if (g_roundState != R_PLAY)
		return
	if (1 <= killer <= MaxClients && killer != victim && g_guard[killer] && !g_guard[victim] && !g_rebel[victim] && !g_duel && g_order != BOX)
	{
		if (++g_wrong[killer] >= 2 && is_user_alive(killer))
		{
			keep_weapons(killer, PRISONER, sizeof PRISONER)
			tell(killer, 255, 60, 40, 0.3, 4.0, "Two prisoners who had done nothing: you lose your guns.")
		}
		else
			tell(killer, 255, 120, 60, 0.3, 3.0, "That prisoner had done nothing!")
	}
	if (victim == g_warden)
		set_task(1.0, "next_warden")
	if (g_duel && (victim == g_duelists[0] || victim == g_duelists[1]))
		g_duel = NO_DUEL
}

public next_warden()
	if (g_roundState == R_PLAY)
		new_warden()

public round_second(left)
{
	new prisoners = count_side(1, true), guards = count_side(2, true)
	if (!prisoners)
	{
		round_over(2, "The guards keep the order: no prisoners left.")
		return
	}
	if (!guards)
	{
		round_over(1, "The prisoners are free!")
		return
	}
	if (!g_open && left < g_roundTime - (is_user_bot(g_warden) ? 4 : 40))
		open_cells()
	watch_guns()
	if (prisoners == 1 && !g_asked && g_roundTime - left > 15)
		ask_last()
	if (is_user_bot(g_warden) && g_open && !g_duel && left % 25 == 0)
	{
		new dice = random(10)
		if (dice < 5)
			order(COME)
		else if (dice < 7)
			order(STAY)
		else if (dice < 9)
			order(FREE_DAY)
		else
			order(BOX)
	}
	if (g_order == COME && !g_beamTime--)
	{
		g_beamTime = 1
		circle(0, g_orderAt, 110.0, { 60, 160, 255 }, 10, 21)
	}
	send_bots()
}

public round_late()
	round_over(2, "The day is over: the guards win.")

public round_look(id, line[], len)
{
	static const ORDERS[][] = { "No orders", "Go to the circle!", "Nobody moves!", "Free day", "Prisoners, fight!" }
	new name[32] = "nobody"
	if (g_warden && is_user_connected(g_warden))
		get_user_name(g_warden, name, charsmax(name))
	formatex(line, len, "%s   Warden: %s^nPrisoners: %d   Guards: %d", ORDERS[g_order], name, count_side(1, true), count_side(2, true))
}

// ---- the rebels

rebel(id, const why[])
{
	if (g_rebel[id] || g_guard[id])
		return
	g_rebel[id] = true
	leave_alone(id, false)
	calm(id, false)
	bot_free(id)
	set_user_rendering(id, kRenderFxGlowShell, 255, 30, 30, kRenderNormal, 14)
	new name[32]
	get_user_name(id, name, charsmax(name))
	client_print_color(0, print_team_default, "^4[Jailbreak]^1 ^4%s^1 is a rebel: %s", name, why)
}

// a gun in a prisoner's hands
watch_guns()
{
	new ids[32], num, name[32]
	FOR_ALIVE(id)
	{
		if (g_guard[id] || g_rebel[id] || (g_duel && (id == g_duelists[0] || id == g_duelists[1])))
			continue
		num = 0
		get_user_weapons(id, ids, num)
		for (new i = 0; i < num; i++)
			if (get_weaponname(ids[i], name, charsmax(name)) && !equal(name, "weapon_knife") && !equal(name, "weapon_c4"))
			{
				rebel(id, "they have a gun!")
				break
			}
	}
}

public hurt(id, by, who, Float:damage)
{
	if (g_roundState != R_PLAY)
		return HAM_SUPERCEDE
	if (!(1 <= who <= MaxClients) || who == id)
		return HAM_IGNORED
	if (g_duel) // (theirs is only between them)
		return (id == g_duelists[0] && who == g_duelists[1]) || (id == g_duelists[1] && who == g_duelists[0]) ? HAM_IGNORED : HAM_SUPERCEDE
	if (g_guard[who] == g_guard[id])
		return g_guard[id] || g_order != BOX ? HAM_SUPERCEDE : HAM_IGNORED
	if (g_guard[id])
		rebel(who, "they attacked a guard!")
	return HAM_IGNORED
}

// ---- the warden's orders

public ask_menu(id)
{
	if (id == g_warden)
		menu(id)
	else
		client_print(id, print_center, "Only the warden gives orders.")
	return PLUGIN_HANDLED
}

menu(id)
	if (is_user_alive(id) && !is_user_bot(id))
		show_menu(id, KEYS, "The warden's orders^n^n1. Open the cells^n2. Everybody, go where I look^n3. Nobody moves^n4. Free day^n5. Prisoners, fight each other^n^n0. Close^n^n(say menu: again)", -1, "CsnzWarden")

public ordered(id, key)
{
	if (id != g_warden || !is_user_alive(id) || g_roundState != R_PLAY || key == 9)
		return
	if (key == 0)
		open_cells()
	else
		order(key)
	menu(id)
}

order(what)
{
	static const SAID[][] = { "", "Go to the blue circle!", "Nobody moves!", "Free day: do as you like.", "Prisoners, fight each other! No guns." }
	if (g_duel)
		return
	g_order = what
	g_beamTime = 0
	if (what == COME)
	{
		new Float:eye[3], Float:to[3], Float:view[3]
		pev(g_warden, pev_origin, eye)
		pev(g_warden, pev_view_ofs, view)
		add_to(eye, view)
		pev(g_warden, pev_v_angle, view)
		if (is_user_bot(g_warden))
			view[0] = 0.0
		engfunc(EngFunc_MakeVectors, view)
		global_get(glb_v_forward, view)
		for (new i = 0; i < 3; i++)
			to[i] = eye[i] + view[i] * (is_user_bot(g_warden) ? 260.0 : 1500.0)
		engfunc(EngFunc_TraceLine, eye, to, IGNORE_MONSTERS, g_warden, 0)
		get_tr2(0, TR_vecEndPos, to)
		for (new i = 0; i < 3; i++)
			to[i] -= view[i] * 30.0
		eye = to
		eye[2] -= 600.0
		engfunc(EngFunc_TraceLine, to, eye, IGNORE_MONSTERS, g_warden, 0)
		get_tr2(0, TR_vecEndPos, g_orderAt)
		g_orderAt[2] += 10.0
	}
	FOR_ALIVE(id)
		if (!g_guard[id] && !g_rebel[id])
		{
			calm(id, what != BOX)
			bot_free(id)
		}
	tell(0, 60, 160, 255, 0.24, 4.0, "Warden: %s", SAID[what])
	client_cmd(0, "spk buttons/blip1")
}

// what opens the cells: the doors around where the prisoners start, and the buttons that move them
open_cells()
{
	if (g_open)
		return
	g_open = true
	new e, door, count, Float:at[3], Float:there[3], name[32], target[32], bool:pressed
	new spawn = -1
	static opened[24]
	while ((spawn = engfunc(EngFunc_FindEntityByString, spawn, "classname", "info_player_deathmatch")) > 0)
	{
		pev(spawn, pev_origin, at)
		static const KINDS[][] = { "func_door", "func_door_rotating", "func_wall_toggle", "func_breakable" }
		for (new k = 0; k < sizeof KINDS; k++)
		{
			door = -1
			while (count < sizeof opened && (door = engfunc(EngFunc_FindEntityByString, door, "classname", KINDS[k])) > 0)
			{
				middle_of(door, there)
				pev(door, pev_targetname, name, charsmax(name))
				if (!name[0] || get_distance_f(at, there) > 260.0)
					continue
				new bool:known = false
				for (new i = 0; i < count; i++)
					known = known || opened[i] == door
				if (!known)
					opened[count++] = door
			}
		}
	}
	for (new i = 0; i < count; i++)
	{
		pev(opened[i], pev_targetname, name, charsmax(name))
		pressed = false
		for (new k = 0; k < i && !pressed; k++) // (one with the same name moved it)
		{
			pev(opened[k], pev_targetname, target, charsmax(target))
			pressed = bool:equal(target, name)
		}
		if (pressed)
			continue
		e = -1
		while ((e = engfunc(EngFunc_FindEntityByString, e, "targetname", name)) > 0)
			ExecuteHamB(Ham_Use, e, g_warden, g_warden, 3, 0.0)
	}
	tell(0, 255, 220, 80, 0.24, 3.0, "The cells are open!")
	server_print("[Jailbreak] %d doors of cells", count)
}

// ---- the last prisoner

ask_last()
{
	g_asked = true
	FOR_ALIVE(id)
		if (!g_guard[id])
			g_last = id
	if (g_rebel[g_last])
		return
	if (is_user_bot(g_last))
	{
		duel(random(2) ? KNIVES : DEAGLES)
		return
	}
	show_menu(g_last, LAST_KEYS, "You're the last one. Your last wish:^n^n1. A knife fight with a guard^n2. A duel with Deagles^n3. I'd rather rebel", -1, "CsnzLast")
}

public last_wish(id, key)
{
	if (id != g_last || !is_user_alive(id) || g_roundState != R_PLAY || g_duel)
		return
	if (key == 2)
	{
		give_item(id, "weapon_deagle")
		cs_set_user_bpammo(id, CSW_DEAGLE, 35)
		rebel(id, "it's all or nothing!")
	}
	else
		duel(key == 0 ? KNIVES : DEAGLES)
}

duel(what)
{
	new guard = g_warden, Float:me[3], Float:at[3], Float:view[3], Float:to[3], Float:part
	if (!is_user_alive(guard))
		FOR_ALIVE(id)
			if (g_guard[id])
				guard = id
	if (!is_user_alive(guard) || !is_user_alive(g_last))
		return
	g_duel = what
	g_duelists[0] = g_last
	g_duelists[1] = guard
	// the guard goes to them
	pev(g_last, pev_origin, me)
	for (new i = 0; i < 8; i++)
	{
		view[1] = i * 45.0
		to[0] = me[0] + floatcos(view[1], degrees) * 220.0
		to[1] = me[1] + floatsin(view[1], degrees) * 220.0
		to[2] = me[2] + 2.0
		engfunc(EngFunc_TraceHull, me, to, IGNORE_MONSTERS, HULL_HUMAN, g_last, 0)
		get_tr2(0, TR_flFraction, part)
		if (part < 0.6)
			continue
		get_tr2(0, TR_vecEndPos, at)
		engfunc(EngFunc_SetOrigin, guard, at)
		break
	}
	for (new i = 0; i < 2; i++)
	{
		new id = g_duelists[i]
		keep_weapons(id, DUEL, what == KNIVES ? 1 : 2)
		set_user_health(id, 100)
		cs_set_user_armor(id, 0, CS_ARMOR_NONE)
		if (what == DEAGLES)
		{
			cs_set_user_bpammo(id, CSW_DEAGLE, 35)
			engclient_cmd(id, "weapon_deagle")
		}
		leave_alone(id, false)
		calm(id, false)
		bot_free(id)
	}
	FOR_ALIVE(id)
		if (id != g_last && id != guard)
			calm(id, true)
	tell(0, 255, 220, 80, 0.24, 4.0, "Last wish: %s!", what == KNIVES ? "a knife fight" : "a duel with Deagles")
}

// ---- the AI players

send_bots()
{
	new Float:me[3], Float:at[3], Float:boss[3], now = floatround(get_gametime()), bool:boxing = g_order == BOX
	if (g_duel)
		return
	if (is_user_alive(g_warden))
		pev(g_warden, pev_origin, boss)
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id))
			continue
		pev(id, pev_origin, me)
		if (g_guard[id])
		{
			// around the prisoners: where the order is, or by the warden
			new bool:rebels = false
			FOR_ALIVE(o)
				rebels = rebels || g_rebel[o]
			if (rebels || !g_open)
				bot_free(id)
			else if (g_order == COME)
				bot_goal(id, g_orderAt, 420.0, 0)
			else if (id != g_warden && is_user_alive(g_warden))
				bot_goal(id, boss, 350.0, 0)
			continue
		}
		if (g_rebel[id] || !g_open)
			continue
		switch (g_order)
		{
			case COME:
			{
				at = g_orderAt
				at[0] += floatcos(id * 51.0, degrees) * 70.0
				at[1] += floatsin(id * 51.0, degrees) * 70.0
				bot_goal(id, at, 40.0, 3)
			}
			case STAY: bot_goal(id, me, 60.0, 3)
			default: bot_free(id)
		}
		if (boxing || get_gametime() < g_plot[id])
			continue
		// nobody looks, and a guard is close: now
		g_plot[id] = get_gametime() + random_float(20.0, 60.0)
		FOR_ALIVE(o)
			if (g_guard[o])
			{
				pev(o, pev_origin, at)
				if (get_distance_f(me, at) < 500.0 && !looks_at(o, me) && random(3))
				{
					rebel(id, "they lost their patience!")
					break
				}
			}
	}
	if (boxing && now % 20 == 0)
		order(STAY)
}

bool:looks_at(id, const Float:at[3])
{
	new Float:me[3], Float:view[3]
	pev(id, pev_origin, me)
	pev(id, pev_v_angle, view)
	new Float:turn = floatatan2(at[1] - me[1], at[0] - me[0], degrees) - view[1]
	while (turn > 180.0) turn -= 360.0
	while (turn < -180.0) turn += 360.0
	return floatabs(turn) < 60.0
}
