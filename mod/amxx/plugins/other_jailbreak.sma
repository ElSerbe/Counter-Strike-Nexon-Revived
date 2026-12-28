// Jailbreak: a few guards with guns, and prisoners with their fists, on the jb_ and jail_ maps. One of the guards is the warden and
// gives the orders from a menu; the guards only shoot whoever rebels. Who attacks a guard or takes a gun is a rebel, and glows red.
// Who doesn't obey an order glows orange, and can be shot until they do. Once every three rounds the warden can make it a special day:
// the prisoners as zombies, a hide and seek, or guns for everybody. The last prisoner chooses how it ends. The AI players play both sides: as prisoners they obey, until one thinks nobody is looking.
// The rules are the community's; this is written from scratch.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <csnz_rounds>
#include <csnz_zombie>

new const GUARD[][] = { "weapon_knife", "weapon_deagle", "weapon_m4a1" }
new const PRISONER[][] = { "weapon_knife" }
new const WAR[][] = { "weapon_ak47", "weapon_galil", "weapon_mp5", "weapon_m3", "weapon_famas" }
new const DUEL[][] = { "weapon_knife", "weapon_deagle" }
const KEYS = MENU_KEY_1 | MENU_KEY_2 | MENU_KEY_3 | MENU_KEY_4 | MENU_KEY_5 | MENU_KEY_6 | MENU_KEY_7 | MENU_KEY_0
const DAY_KEYS = MENU_KEY_1 | MENU_KEY_2 | MENU_KEY_3 | MENU_KEY_0
const LAST_KEYS = MENU_KEY_1 | MENU_KEY_2 | MENU_KEY_3 | MENU_KEY_4
const HIDE_TIME = 45
const SEEK_TIME = 150
enum { NOTHING, COME, STAY, FREE_DAY, BOX }
enum { NO_DUEL, KNIVES, DEAGLES, ONE_ROUND }
enum { NO_DAY, ZOMBIES, HIDING, WARS }

new g_warden, g_order, Float:g_orderAt[3], bool:g_rebel[33], bool:g_guard[33], bool:g_open, g_wrong[33]
new g_duel, g_duelists[2], g_last, bool:g_asked, Float:g_plot[33], g_beamTime
new g_day, g_dayRound = 2, g_dayLeft, bool:g_seeking, bool:g_loose[33], g_late[33], Float:g_orderTime, Float:g_stood[33][3], bool:g_turn[2]
new Float:g_corners[24][3], g_ncorners

public plugin_precache()
{
	precache_beam()
	zombies_precache()
}

public plugin_init()
{
	register_plugin("Other: Jailbreak", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	bots_ready()
	zombies_ready()
	ask_corners()
	rounds_begin("Jailbreak", 3, 420, 5)
	roles_wished("Prisoner", "Guard")
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_menucmd(register_menuid("CsnzWarden"), KEYS, "ordered")
	register_menucmd(register_menuid("CsnzDay"), DAY_KEYS, "day_chosen")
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
	arrayset(g_loose, false, sizeof g_loose)
	arrayset(g_late, 0, sizeof g_late)
	g_day = NO_DAY
	g_seeking = false
	g_dayRound++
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
	not_zombie(id)
	rules(id, "Jailbreak", "Guards give orders and shoot only rebels (red) and who doesn't obey (orange). Prisoners obey... or don't. Say menu for the warden's orders.")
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
	if (1 <= killer <= MaxClients && killer != victim && g_guard[killer] && !g_guard[victim] && !g_rebel[victim] && !g_loose[victim] && !g_day && !g_duel && g_order != BOX)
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
	if (g_day)
	{
		day_second()
		return
	}
	watch_guns()
	watch_orders()
	if (g_duel == ONE_ROUND)
		watch_turns()
	if (prisoners == 1 && !g_asked && g_roundTime - left > 15)
		ask_last()
	if (is_user_bot(g_warden) && g_open && !g_duel && g_dayRound >= 3 && prisoners > 2 && random(12) == 0)
	{
		start_day(random_num(ZOMBIES, WARS))
		return
	}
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
	if (g_day)
	{
		static const DAYS[][] = { "", "ZOMBIE DAY", "HIDE AND SEEK", "WAR DAY" }
		new count = formatex(line, len, "%s   Prisoners: %d   Guards: %d", DAYS[g_day], count_side(1, true), count_side(2, true))
		if (g_day == HIDING)
			formatex(line[count], len - count, g_seeking ? "^nThe guards look for them: %d" : "^nThe guards come in %d", g_dayLeft)
		return
	}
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
	g_loose[id] = false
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
	if (g_day)
		return g_guard[who] == g_guard[id] || (g_day == HIDING && !g_seeking) ? HAM_SUPERCEDE : HAM_IGNORED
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
		show_menu(id, KEYS, "The warden's orders^n^n1. Open the cells^n2. Everybody, go where I look^n3. Nobody moves^n4. Free day^n5. Prisoners, fight each other^n6. Pardon the rebels^n7. A special day...^n^n0. Close^n^n(say menu: again)", -1, "CsnzWarden")

public ordered(id, key)
{
	if (id != g_warden || !is_user_alive(id) || g_roundState != R_PLAY || key == 9)
		return
	if (key == 6)
	{
		if (g_dayRound < 3 || g_day || g_duel)
			client_print(id, print_center, g_day ? "It's already a special day." : "A special day, once every three rounds.")
		else
		{
			show_menu(id, DAY_KEYS, "A special day^n^n1. Zombie day: the prisoners are zombies^n2. Hide and seek: they hide, the guards look for them^n3. War day: guns for everybody^n^n0. Back", -1, "CsnzDay")
			return
		}
	}
	else if (key == 5)
		pardon()
	else if (key == 0)
		open_cells()
	else if (!g_day)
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
	g_orderTime = get_gametime()
	arrayset(g_late, 0, sizeof g_late)
	FOR_ALIVE(id)
		if (g_loose[id])
			obeys(id)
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

// ---- who obeys

// an order takes them some seconds; who doesn't follow it is told, and then is fair game until they do
watch_orders()
{
	new Float:at[3], Float:since = get_gametime() - g_orderTime
	if (g_order == COME)
		mark(0, 0, g_orderAt, { 60, 160, 255 }, 2, "Warden: come here")
	new slot = 1
	FOR_ALIVE(id)
		if ((g_rebel[id] || g_loose[id]) && slot < 6)
		{
			for (new o = 1; o <= MaxClients; o++)
			{
				if (!is_user_connected(o) || !g_guard[o])
					continue
				if (g_rebel[id])
					mark_player(o, slot, id, { 255, 50, 40 }, 2, "Rebel")
				else
					mark_player(o, slot, id, { 255, 150, 30 }, 2, "Doesn't obey")
			}
			slot++
		}
	if ((g_order != COME && g_order != STAY) || g_duel || !g_open)
		return
	FOR_ALIVE(id)
	{
		if (g_guard[id] || g_rebel[id])
			continue
		pev(id, pev_origin, at)
		if (g_order == STAY && since < 4.0)
		{
			g_stood[id] = at
			continue
		}
		if (g_order == COME && since < 25.0 && get_distance_f(at, g_orderAt) > 260.0)
			let_through(id, at)
		new bool:fine = g_order == STAY ? get_distance_f(at, g_stood[id]) < 160.0 : (since < 25.0 && !g_loose[id]) || get_distance_f(at, g_orderAt) < 260.0
		if (fine)
		{
			g_late[id] = 0
			if (g_loose[id])
				obeys(id)
			continue
		}
		if (g_order == COME && since >= 25.0 && let_through(id, at))
			g_late[id] = 0
		if (is_user_bot(id)) // (theirs is the way that's long)
			continue
		if (++g_late[id] == 1)
			tell(id, 255, 150, 30, 0.3, 4.0, g_order == STAY ? "The warden said nobody moves: go back!" : "The warden is waiting: go to the blue circle!")
		else if (g_late[id] == 8)
		{
			new name[32]
			get_user_name(id, name, charsmax(name))
			g_loose[id] = true
			leave_alone(id, false)
			set_user_rendering(id, kRenderFxGlowShell, 255, 140, 20, kRenderNormal, 14)
			client_print_color(0, print_team_default, "^4[Jailbreak]^1 ^4%s^1 doesn't obey: the guards can shoot.", name)
		}
	}
}

// a shut door between a prisoner and where the warden called: the guards' own have a button on their side only, and whoever obeyed
// stood in front of it for the rest of the day. It's opened for who has waited there two seconds
bool:let_through(id, const Float:at[3])
{
	static Float:last[33][3], waited[33], Float:used
	new bool:still = get_distance_f(at, last[id]) < 40.0
	last[id] = at
	waited[id] = still ? waited[id] + 1 : 0
	if (waited[id] < 2)
		return false
	new Float:there[3], name[32], door = -1
	while ((door = engfunc(EngFunc_FindEntityByString, door, "classname", "func_door")) > 0)
	{
		pev(door, pev_targetname, name, charsmax(name))
		middle_of(door, there)
		if (!name[0] || get_distance_f(at, there) > 120.0)
			continue
		if (get_gametime() - used > 5.0 || get_gametime() < used)
		{
			used = get_gametime()
			set_pev(door, pev_dmg, 0.0)
			ExecuteHamB(Ham_Use, door, g_warden, g_warden, 3, 0.0)
			server_print("[Jailbreak] the door '%s' lets a prisoner through", name)
		}
		return true
	}
	return false
}

obeys(id)
{
	g_loose[id] = false
	g_late[id] = 0
	leave_alone(id, true)
	set_user_rendering(id)
}

pardon()
{
	new count
	FOR_ALIVE(id)
		if (!g_guard[id] && (g_rebel[id] || g_loose[id]))
		{
			g_rebel[id] = false
			calm(id, true)
			obeys(id)
			keep_weapons(id, PRISONER, sizeof PRISONER) // (without the gun)
			count++
		}
	if (count)
		tell(0, 60, 160, 255, 0.24, 4.0, "Warden: the rebels are pardoned.")
}

// ---- special days

public day_chosen(id, key)
{
	if (id != g_warden || !is_user_alive(id) || g_roundState != R_PLAY)
		return
	if (key == 9 || g_day || g_duel || g_dayRound < 3)
		menu(id)
	else
		start_day(key + 1)
}

start_day(what)
{
	static const SAID[][] = { "", "ZOMBIE DAY!^nThe prisoners are zombies: guards, hold out.", "HIDE AND SEEK!^nPrisoners, hide: the guards come in 45 seconds.", "WAR DAY!^nGuns for everybody. The side that's left wins." }
	open_cells()
	g_day = what
	g_dayRound = 0
	g_order = NOTHING
	g_seeking = false
	g_dayLeft = HIDE_TIME
	g_ncorners = what == HIDING ? corners(g_corners, sizeof g_corners) : 0
	new count
	FOR_ALIVE(id)
	{
		set_user_rendering(id)
		g_rebel[id] = g_loose[id] = false
		bot_free(id)
		if (g_guard[id])
		{
			cs_set_user_bpammo(id, CSW_M4A1, 180)
			calm(id, what == HIDING)
			leave_alone(id, what == HIDING)
			if (what == ZOMBIES)
				set_user_health(id, 200)
			continue
		}
		calm(id, what == HIDING)
		leave_alone(id, what == HIDING)
		if (what == ZOMBIES)
			make_zombie(id, 700)
		else if (what == WARS)
		{
			give_item(id, WAR[random(sizeof WAR)])
			for (new w = CSW_P228; w <= CSW_P90; w++)
				if (user_has_weapon(id, w) && w != CSW_KNIFE && w != CSW_C4 && w != CSW_HEGRENADE && w != CSW_SMOKEGRENADE && w != CSW_FLASHBANG)
					cs_set_user_bpammo(id, w, 90)
		}
		else if (is_user_bot(id) && g_ncorners)
			bot_goal(id, g_corners[(count++ * 5 + random(3)) % g_ncorners], 50.0, 3)
	}
	tell(0, 255, 220, 80, 0.24, 6.0, "%s", SAID[what])
}

day_second()
{
	if (g_day == ZOMBIES)
		FOR_ALIVE(id)
		{
			if (g_guard[id])
				cs_set_user_bpammo(id, CSW_M4A1, 180) // (few against many: they don't run out)
			else if (is_zombie(id) && get_user_maxspeed(id) != zombie_speed(id))
				set_user_maxspeed(id, zombie_speed(id))
		}
	if (g_day != HIDING)
		return
	g_dayLeft--
	if (!g_seeking)
	{
		FOR_ALIVE(id)
			if (g_guard[id]) // (they wait, with their eyes shut)
			{
				set_user_maxspeed(id, 1.0)
				shut_eyes(id, g_dayLeft > 0)
			}
		if (g_dayLeft > 0)
			return
		g_seeking = true
		g_dayLeft = SEEK_TIME
		FOR_ALIVE(id)
		{
			leave_alone(id, false)
			if (g_guard[id])
			{
				calm(id, false)
				set_user_maxspeed(id, 250.0)
			}
		}
		tell(0, 255, 80, 60, 0.24, 4.0, "The guards are coming!")
	}
	else if (g_dayLeft <= 0)
		round_over(1, "Nobody found the last of them: the prisoners win!")
}

shut_eyes(id, bool:shut)
{
	if (is_user_bot(id))
		return
	message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, id)
	write_short(1 << 11)
	write_short(shut ? 1 << 13 : 0) // (two seconds: it's told again every one)
	write_short(0)
	write_byte(0)
	write_byte(0)
	write_byte(0)
	write_byte(shut ? 252 : 0)
	message_end()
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
		set_pev(opened[i], pev_dmg, 0.0) // (who stood in the doorway was crushed by it)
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
		duel(random_num(KNIVES, ONE_ROUND))
		return
	}
	show_menu(g_last, LAST_KEYS, "You're the last one. Your last wish:^n^n1. A knife fight with a guard^n2. A duel with Deagles^n3. One round each: a Deagle with a single round, by turns^n4. I'd rather rebel", -1, "CsnzLast")
}

public last_wish(id, key)
{
	if (id != g_last || !is_user_alive(id) || g_roundState != R_PLAY || g_duel)
		return
	if (key == 3)
	{
		give_item(id, "weapon_deagle")
		cs_set_user_bpammo(id, CSW_DEAGLE, 35)
		rebel(id, "it's all or nothing!")
	}
	else
		duel(key + 1)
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
		if (what != KNIVES)
		{
			cs_set_user_bpammo(id, CSW_DEAGLE, what == DEAGLES ? 35 : 0)
			if (what == ONE_ROUND)
				one_round(id, i == 0)
			engclient_cmd(id, "weapon_deagle")
		}
		leave_alone(id, false)
		calm(id, false)
		bot_free(id)
	}
	FOR_ALIVE(id)
		if (id != g_last && id != guard)
			calm(id, true)
	tell(0, 255, 220, 80, 0.24, 4.0, "Last wish: %s!", what == KNIVES ? "a knife fight" : what == DEAGLES ? "a duel with Deagles" : "one round each, by turns")
}

// the turn passes when the Deagle has fired
one_round(id, bool:his)
{
	new gun = weapon_of(id, "weapon_deagle")
	if (gun > 0)
		cs_set_weapon_ammo(gun, his ? 1 : 0)
	g_turn[id == g_duelists[0] ? 0 : 1] = his
	if (his)
		tell(id, 255, 220, 80, 0.3, 2.0, "Your round!")
}

watch_turns()
	for (new i = 0; i < 2; i++)
	{
		new gun = g_turn[i] && is_user_alive(g_duelists[i]) ? weapon_of(g_duelists[i], "weapon_deagle") : 0
		if (gun > 0 && !cs_get_weapon_ammo(gun) && is_user_alive(g_duelists[1 - i]))
		{
			g_turn[i] = false
			one_round(g_duelists[1 - i], true)
			return
		}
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
