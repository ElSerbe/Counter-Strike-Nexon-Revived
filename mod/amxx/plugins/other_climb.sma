// Climb: up to the end of a climbing map (kz_, bkz_, bhop_...), against the clock. Nobody hurts anybody. A checkpoint can be left
// anywhere on the ground, and a fall that would kill takes you back to the last one. The best times are remembered. The AI players
// climb the way the people have found (csnz_trail.inc): on a map where nobody has climbed yet they wait until somebody shows them.
// The rules are those the climbing community has played by since Kreedz; this is written from scratch.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_course>
#include <csnz_trail>

new const ONES[][] = { "weapon_knife", "weapon_usp" }
const KEYS = MENU_KEY_1 | MENU_KEY_2 | MENU_KEY_3 | MENU_KEY_4 | MENU_KEY_0
const MAX_SPOTS = 8 // checkpoints that are remembered

new Float:g_spot[33][MAX_SPOTS][3], Float:g_view[33][MAX_SPOTS][3], g_spots[33], g_used[33], g_backs[33]
new g_menu, Float:g_from[33], bool:g_on[33], bool:g_shown[33], Float:g_begin[33][3], bool:g_hasBegin[33]
new bool:g_buttons, bool:g_hop
new Float:g_menuAt[33] // when it goes on the screen again (0.0: it's there)

public plugin_init()
{
	register_plugin("Other: Climb", "1.0", "Counter-Strike Nexon: Revived")
	one_side()
	own_weapons()
	nobody_fights()
	read_course()
	trail_begin()
	g_hop = containi(g_mapname, "bhop") >= 0
	new e = -1
	while (!g_buttons && (e = engfunc(EngFunc_FindEntityByString, e, "classname", "func_button")) > 0)
		g_buttons = clock_button(e) == 1
	RegisterHam(Ham_Spawn, "player", "back", 0, true)
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Use, "func_button", "pressed", 0)
	register_forward(FM_PlayerPreThink, "think")
	register_menucmd(g_menu = register_menuid("CsnzClimb"), KEYS, "chosen")
	new const SAY[][][] = { { "menu", "say_menu" }, { "cp", "say_leave" }, { "checkpoint", "say_leave" }, { "tp", "say_back" }, { "gc", "say_back" }, { "gocheck", "say_back" },
		{ "stuck", "say_before" }, { "start", "say_again" } }
	new line[32]
	for (new i = 0; i < sizeof SAY; i++)
		for (new k = 0; k < 3; k++) // (in the chat, and "climb_cp" for a key: bind mouse4 climb_cp)
		{
			formatex(line, charsmax(line), "%s%s", k == 0 ? "say /" : k == 1 ? "say_team /" : "climb_", SAY[i][0])
			register_clcmd(line, SAY[i][1])
		}
	new const RADIO[][] = { "radio1", "radio2", "radio3" }
	for (new i = 0; i < sizeof RADIO; i++)
		register_clcmd(RADIO[i], "radio")
	register_clcmd("menuselect", "picked")
	set_task(0.5, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	trail_end()
	close_course()
	forget_all()
}

public client_putinserver(id)
{
	g_spots[id] = g_used[id] = g_backs[id] = 0
	g_on[id] = g_hasBegin[id] = false
	g_shown[id] = true
	g_menuAt[id] = 0.0
	g_held[id] = is_user_bot(id) && !trail_known() // (the AI players wait for somebody to show them the way)
	trail_new(id)
}

public back(id)
	return g_held[id] ? HAM_SUPERCEDE : HAM_IGNORED

public spawned(id)
{
	if (!is_user_alive(id))
		return
	if (is_user_bot(id))
	{
		trail_start(id)
		set_task(0.3, "arm_bot", id)
		return
	}
	rules(id, "Climb", g_buttons ? "Press the button of the clock at the start, and the one at the end." : "The clock starts when you move. Get to the end!")
	set_task(0.3, "arm", id)
}

public arm_bot(id)
	if (is_user_alive(id))
	{
		keep_weapons(id, ONES, sizeof ONES)
		engclient_cmd(id, "weapon_knife")
	}

// an AI player at the end of the way, and off again from the start
public trail_there(id, Float:seconds)
{
	new took[16], name[32]
	time_text(seconds, took, charsmax(took))
	get_user_name(id, name, charsmax(name))
	client_print_color(0, print_team_default, "^4[Climb]^1 %s got to the end in ^4%s^1.", name, took)
	add_frags(id, 1)
}

public arm(id)
{
	if (!is_user_alive(id))
		return
	keep_weapons(id, ONES, sizeof ONES)
	engclient_cmd(id, "weapon_knife")
	if (!g_hasBegin[id])
	{
		pev(id, pev_origin, g_begin[id])
		g_hasBegin[id] = true
	}
	menu(id)
}

// ---- the menu, and the checkpoints

// The game's own menus (the radio's) go over this one, and when they're over there was nothing left on the screen: it comes back
// when they have chosen something there, or when the game takes its menu away
public radio(id)
{
	g_menuAt[id] = get_gametime() + 5.0
	return PLUGIN_CONTINUE
}

public picked(id)
{
	if (g_menuAt[id] > 0.0)
		g_menuAt[id] = get_gametime() + 0.3
	return PLUGIN_CONTINUE
}

bool:menu_there(id)
{
	new now, keys
	get_user_menu(id, now, keys)
	return now == g_menu
}

public say_menu(id)
	return asked(id, -1)
public say_leave(id)
	return asked(id, 0)
public say_back(id)
	return asked(id, 1)
public say_before(id)
	return asked(id, 2)
public say_again(id)
	return asked(id, 3)

asked(id, what)
{
	if (what < 0)
		g_shown[id] = true
	if (is_user_alive(id))
		act(id, what)
	menu(id)
	return PLUGIN_HANDLED
}

menu(id)
{
	g_menuAt[id] = 0.0
	new text[256]
	if (g_shown[id])
		formatex(text, charsmax(text), "Climb^n^n1. Checkpoint (%d)^n2. Back to it^n3. The one before^n4. From the start^n^n0. Hide this", g_used[id])
	else
		copy(text, charsmax(text), "1-4: Climb^n0. Show the menu")
	show_menu(id, KEYS, text, -1, "CsnzClimb")
}

public chosen(id, key)
{
	if (key == 9)
		g_shown[id] = !g_shown[id]
	else if (is_user_alive(id))
		act(id, key)
	menu(id)
}

act(id, what)
	switch (what)
	{
		case 0: leave_spot(id)
		case 1: go_back(id, 1)
		case 2: go_back(id, 2)
		case 3: again(id)
	}

leave_spot(id)
{
	if (!(pev(id, pev_flags) & FL_ONGROUND))
	{
		say_to(id, "Only standing on the ground.")
		return
	}
	new Float:at[3], e = pev(id, pev_groundentity)
	pev(id, pev_origin, at)
	if (e > 0 && pev_valid(e)) // (a block that moves away)
	{
		static name[24]
		pev(e, pev_classname, name, charsmax(name))
		if (equal(name, "func_door") || equal(name, "func_train"))
		{
			say_to(id, "Not on something that moves.")
			return
		}
	}
	if (g_spots[id] == MAX_SPOTS)
	{
		for (new i = 1; i < MAX_SPOTS; i++)
			g_spot[id][i - 1] = g_spot[id][i], g_view[id][i - 1] = g_view[id][i]
		g_spots[id]--
	}
	g_spot[id][g_spots[id]] = at
	pev(id, pev_v_angle, g_view[id][g_spots[id]])
	g_spots[id]++
	g_used[id]++
	client_cmd(id, "spk buttons/blip1")
}

go_back(id, which)
{
	if (g_spots[id] < which)
	{
		say_to(id, which == 1 ? "You haven't left a checkpoint yet." : "There's no other one before.")
		return
	}
	if (which == 2)
		g_spots[id]--
	new i = g_spots[id] - 1
	put_at(id, g_spot[id][i], g_view[id][i])
	trail_back(id)
	if (g_on[id])
		g_backs[id]++
}

again(id)
{
	g_on[id] = false
	g_spots[id] = g_used[id] = g_backs[id] = 0
	if (g_hasBegin[id])
		put_at(id, g_begin[id], Float:{ 0.0, 0.0, 0.0 })
	else
		ExecuteHamB(Ham_CS_RoundRespawn, id)
	trail_back(id)
}

put_at(id, const Float:at[3], const Float:view[3])
{
	set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
	set_pev(id, pev_flags, pev(id, pev_flags) | FL_DUCKING) // (one left crouching fits)
	engfunc(EngFunc_SetSize, id, Float:{ -16.0, -16.0, -18.0 }, Float:{ 16.0, 16.0, 32.0 })
	engfunc(EngFunc_SetOrigin, id, at)
	set_pev(id, pev_angles, view)
	set_pev(id, pev_v_angle, view)
	set_pev(id, pev_fixangle, 1)
	set_pev(id, pev_view_ofs, Float:{ 0.0, 0.0, 12.0 })
	set_pev(id, pev_fuser2, 0.0) // (rested: with what was left of the jump before, the next one was lower)
	set_user_health(id, 100)
}

say_to(id, const text[])
	client_print(id, print_center, "%s", text)

// ---- nobody hurts anybody, and a fall that kills takes you back

public hurt(id, by, who, Float:damage)
{
	if (is_user_bot(id) || (1 <= who <= MaxClients && who != id))
		return HAM_SUPERCEDE
	new Float:health
	pev(id, pev_health, health)
	if (damage < health)
		return HAM_IGNORED
	set_task(0.05, "fallen", id)
	return HAM_SUPERCEDE
}

public fallen(id)
	if (is_user_alive(id))
	{
		if (g_spots[id])
			go_back(id, 1)
		else if (g_hasBegin[id])
		{
			put_at(id, g_begin[id], Float:{ 0.0, 0.0, 0.0 })
			trail_back(id)
		}
	}

// on the maps of jumps one after the other, holding the key is enough
public think(id)
{
	if (!g_hop || !is_user_alive(id) || !(pev(id, pev_button) & IN_JUMP) || !(pev(id, pev_flags) & FL_ONGROUND))
		return
	set_pev(id, pev_oldbuttons, pev(id, pev_oldbuttons) & ~IN_JUMP)
	set_pev(id, pev_fuser2, 0.0)
}

// ---- the clock

public pressed(e, id)
{
	if (!(1 <= id <= MaxClients) || !is_user_alive(id))
		return
	switch (clock_button(e))
	{
		case 1: start(id)
		case 2: finish(id)
	}
}

start(id)
{
	static Float:last[33]
	if (g_on[id] && get_gametime() - last[id] < 1.0)
		return
	last[id] = get_gametime()
	g_from[id] = get_gametime()
	g_on[id] = true
	g_spots[id] = g_used[id] = g_backs[id] = 0
	pev(id, pev_origin, g_begin[id])
	g_hasBegin[id] = true
	set_user_health(id, 100)
	tell(id, 120, 255, 120, 0.3, 1.5, "Go!")
	menu(id)
}

finish(id)
{
	if (!g_on[id])
		return
	g_on[id] = false
	new Float:t = get_gametime() - g_from[id], took[16], name[32], kind[8]
	time_text(t, took, charsmax(took))
	get_user_name(id, name, charsmax(name))
	copy(kind, charsmax(kind), g_backs[id] ? "climb" : "pro") // (without going back, a list apart)
	trail_done(id)
	new bool:best = keep_record(t, kind)
	keep_record(t, kind, name)
	client_print_color(0, print_team_default, "^4[Climb]^1 %s got to the end in ^4%s^1, with %d checkpoints and %d returns.%s", name, took, g_used[id], g_backs[id],
		best ? " ^4The best of the map!" : "")
	tell(id, 255, 220, 80, 0.26, 6.0, "The end! %s%s", took, best ? "^nThe best time of the map!" : "")
	add_frags(id, 1)
	client_cmd(0, "spk buttons/bell1")
}

public watch()
{
	if (trail_known())
		for (new id = 1; id <= MaxClients; id++)
			if (g_held[id] && is_user_connected(id) && is_user_bot(id)) // (somebody has shown the way)
			{
				g_held[id] = false
				if (!is_user_alive(id) && 1 <= get_user_team(id) <= 2)
					ExecuteHamB(Ham_CS_RoundRespawn, id)
			}
	FOR_ALIVE(id)
	{
		if (is_user_bot(id))
			continue
		if (g_menuAt[id] > 0.0 ? get_gametime() >= g_menuAt[id] : !menu_there(id)) // (taken away by something else)
			menu(id)
		if (!g_on[id] && !g_buttons && g_hasBegin[id])
		{
			new Float:at[3]
			pev(id, pev_origin, at)
			if (get_distance_f(at, g_begin[id]) > 40.0 && !g_used[id])
				g_on[id] = true, g_from[id] = get_gametime()
		}
		if (g_on[id] && g_points_num && at_point(id, g_points_num - 1))
			finish(id)
		new now[16], pro[16], all[16], Float:best = record_of("pro"), Float:any = record_of("climb")
		time_text(g_on[id] ? get_gametime() - g_from[id] : 0.0, now, charsmax(now))
		time_text(best, pro, charsmax(pro))
		time_text(any, all, charsmax(all))
		set_hudmessage(255, 200, 60, -1.0, 0.08, 0, 0.0, 0.7, 0.0, 0.1, TEXT_TOP)
		show_hudmessage(id, "%s^nBest: %s   with returns: %s", now, best > 0.0 ? pro : "--", any > 0.0 ? all : "--")
	}
}
