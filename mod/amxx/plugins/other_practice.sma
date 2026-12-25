// Practice: nobody dies and nobody counts points. The way each grenade goes is drawn, you come back to where you threw it from,
// the AI players stand where you put them, and each shot says what it did.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>

enum { B_STILL, B_WALK, B_FIGHT }
new const BOTS[][] = { "stand still", "walk about, in peace", "fight" }
new const Float:NOWHERE[3] = { 0.0, 0.0, 0.0 }
const MAX_FLYING = 24

new g_part[33] // where the last shot went in
new g_bots, bool:g_hurt[33], bool:g_ammo[33], bool:g_lines[33], bool:g_fly[33]
new Float:g_saved[33][3], Float:g_view[33][3], bool:g_has[33]
new Float:g_thrown[33][3], Float:g_thrown_view[33][3], Float:g_landed[33][3], bool:g_threw[33]
new g_flying[MAX_FLYING], g_owner[MAX_FLYING], Float:g_last[MAX_FLYING][3], Float:g_since[MAX_FLYING], Float:g_way[MAX_FLYING]
new Float:g_put[33][3], Float:g_put_turn[33], bool:g_low[33], bool:g_is_put[33]
new g_total[33], g_shots[33], Float:g_lastHit[33], g_grenade[33], Float:g_again[33]

public plugin_precache()
	precache_beam()

public plugin_init()
{
	register_plugin("Other: Practice", "1.0", "Counter-Strike Nexon: Revived")
	one_side()
	create_cvar("csnz_peace", "")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TraceAttack, "player", "struck", 0, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt_after", 1, true)
	register_forward(FM_SetModel, "model_set", 1)
	register_forward(FM_PlayerPreThink, "think")
	static const SAY[][] = { "say /practice", "say /menu", "say_team /practice", "say_team /menu", "practice" }
	for (new i = 0; i < sizeof SAY; i++)
		register_clcmd(SAY[i], "menu")
	register_clcmd("say /save", "save")
	register_clcmd("say /go", "go")
	register_clcmd("say /back", "back")
	register_clcmd("say /bot", "put_bot")
	register_clcmd("say /fly", "fly")
	set_task(0.1, "follow", 0, "", 0, "b")
	set_task(0.5, "watch", 0, "", 0, "b")
	new names[][] = { "practice_save", "practice_go", "practice_back", "practice_bot", "practice_fly" }
	new what[][] = { "save", "go", "back", "put_bot", "fly" }
	for (new i = 0; i < sizeof names; i++) // (for a key: bind f5 practice_back)
		register_clcmd(names[i], what[i])
	bots_do(B_STILL)
}

public client_putinserver(id)
{
	g_hurt[id] = g_fly[id] = g_has[id] = g_threw[id] = g_is_put[id] = false
	g_ammo[id] = g_lines[id] = true
	g_total[id] = g_shots[id] = g_grenade[id] = 0
}

bots_do(what)
{
	g_bots = what
	set_cvar_string("csnz_peace", what == B_FIGHT ? "" : "4294967295 4294967295")
}

public spawned(id)
{
	if (!is_user_alive(id))
		return
	g_fly[id] = false
	rules(id, "Practice", "Nobody dies here. Write /menu for everything you can do, or /save, /go, /back, /bot and /fly.")
	if (g_is_put[id])
		stand(id)
}

// ---- the menu

public menu(id)
{
	new m = menu_create("Practice", "chosen"), line[80]
	menu_additem(m, "Save this place")
	menu_additem(m, g_has[id] ? "Go to the saved place" : "\dGo to the saved place")
	menu_additem(m, g_threw[id] ? "Back to where I threw the last grenade" : "\dBack to where I threw the last grenade")
	menu_additem(m, g_threw[id] ? "Go to where it ended" : "\dGo to where it ended")
	menu_additem(m, "Put an AI player where I'm looking")
	formatex(line, charsmax(line), "The AI players: %s", BOTS[g_bots])
	menu_additem(m, line)
	formatex(line, charsmax(line), "Fly: %s", g_fly[id] ? "yes" : "no")
	menu_additem(m, line)
	formatex(line, charsmax(line), "Endless ammo and grenades: %s", g_ammo[id] ? "yes" : "no")
	menu_additem(m, line)
	formatex(line, charsmax(line), "Draw the way of the grenades: %s", g_lines[id] ? "yes" : "no")
	menu_additem(m, line)
	formatex(line, charsmax(line), "I can be hurt: %s", g_hurt[id] ? "yes" : "no")
	menu_additem(m, line)
	menu_display(id, m)
	return PLUGIN_HANDLED
}

public chosen(id, m, item)
{
	menu_destroy(m)
	if (item < 0)
		return PLUGIN_HANDLED
	switch (item)
	{
		case 0: save(id)
		case 1: go(id)
		case 2: back(id)
		case 3: if (g_threw[id]) move(id, g_landed[id], NOWHERE)
		case 4: put_bot(id)
		case 5: bots_do((g_bots + 1) % sizeof BOTS)
		case 6: fly(id)
		case 7: g_ammo[id] = !g_ammo[id]
		case 8: g_lines[id] = !g_lines[id]
		case 9: g_hurt[id] = !g_hurt[id]
	}
	new page = item / 7
	menu(id)
	if (page)
		engclient_cmd(id, "menuselect", "9")
	return PLUGIN_HANDLED
}

public save(id)
{
	if (!is_user_alive(id))
		return PLUGIN_HANDLED
	pev(id, pev_origin, g_saved[id])
	pev(id, pev_v_angle, g_view[id])
	g_has[id] = true
	client_print_color(id, print_team_default, "^4[Practice]^1 Saved. /go brings you back here.")
	return PLUGIN_HANDLED
}

public go(id)
{
	if (g_has[id])
		move(id, g_saved[id], g_view[id])
	else
		client_print_color(id, print_team_default, "^4[Practice]^1 Save a place first, with /save.")
	return PLUGIN_HANDLED
}

public back(id)
{
	if (g_threw[id])
		move(id, g_thrown[id], g_thrown_view[id])
	return PLUGIN_HANDLED
}

move(id, const Float:to[3], const Float:view[3])
{
	if (!is_user_alive(id))
		return
	new Float:at[3], Float:look[3]
	at = to
	look = view
	if (look[0] == 0.0 && look[1] == 0.0) // (where a grenade ended: on the floor)
		at[2] += 38.0
	else
	{
		set_pev(id, pev_angles, look)
		set_pev(id, pev_v_angle, look)
		set_pev(id, pev_fixangle, 1)
	}
	for (new i = 0; i < 6; i++) // (somebody there, or a low ceiling)
	{
		engfunc(EngFunc_TraceHull, at, at, DONT_IGNORE_MONSTERS, pev(id, pev_flags) & FL_DUCKING ? HULL_HEAD : HULL_HUMAN, id, 0)
		if (!get_tr2(0, TR_StartSolid))
			break
		at[2] += 12.0
	}
	engfunc(EngFunc_SetOrigin, id, at)
	set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
}

public fly(id)
{
	if (is_user_alive(id))
	{
		g_fly[id] = !g_fly[id]
		set_user_noclip(id, g_fly[id])
	}
	return PLUGIN_HANDLED
}

// ---- the AI players

public put_bot(id)
{
	new Float:eye[3], Float:to[3], Float:view[3], Float:ahead[3], best, Float:oldest = 9999999.0
	static Float:put_at[33]
	for (new mates = 0; mates < 2 && !best; mates++) // (an enemy; of them, the one who has been where they are for the longest)
		for (new o = 1; o <= MaxClients; o++)
			if (is_user_alive(o) && is_user_bot(o) && (get_user_team(o) == get_user_team(id)) == bool:mates && put_at[o] < oldest)
				best = o, oldest = put_at[o]
	if (!best)
	{
		client_print_color(id, print_team_default, "^4[Practice]^1 There are no AI players here. Add them in the room.")
		return PLUGIN_HANDLED
	}
	pev(id, pev_origin, eye)
	pev(id, pev_view_ofs, to)
	add_to(eye, to)
	pev(id, pev_v_angle, view)
	angle_vector(view, ANGLEVECTOR_FORWARD, ahead)
	for (new i = 0; i < 3; i++)
		to[i] = eye[i] + ahead[i] * 4000.0
	engfunc(EngFunc_TraceLine, eye, to, IGNORE_MONSTERS, id, 0)
	new Float:hit[3], Float:face[3]
	get_tr2(0, TR_vecEndPos, hit)
	get_tr2(0, TR_vecPlaneNormal, face)
	for (new i = 0; i < 3; i++)
		hit[i] += face[i] * 18.0
	to = hit
	to[2] -= 300.0
	engfunc(EngFunc_TraceHull, hit, to, IGNORE_MONSTERS, HULL_HEAD, best, 0) // (down to the floor)
	get_tr2(0, TR_vecEndPos, hit)
	if (get_tr2(0, TR_StartSolid))
	{
		client_print_color(id, print_team_default, "^4[Practice]^1 Nobody fits there.")
		return PLUGIN_HANDLED
	}
	new Float:high[3]
	high = hit
	high[2] += 18.0
	engfunc(EngFunc_TraceHull, high, high, IGNORE_MONSTERS, HULL_HUMAN, best, 0)
	g_low[best] = bool:get_tr2(0, TR_StartSolid)
	g_put[best] = g_low[best] ? hit : high
	g_put_turn[best] = view[1] + 180.0
	g_is_put[best] = true
	put_at[best] = get_gametime()
	if (g_bots != B_STILL)
		bots_do(B_STILL)
	stand(best)
	return PLUGIN_HANDLED
}

stand(id)
{
	new Float:view[3]
	view[1] = g_put_turn[id]
	engfunc(EngFunc_SetOrigin, id, g_put[id])
	set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
	set_pev(id, pev_angles, view)
	set_pev(id, pev_v_angle, view)
	set_pev(id, pev_fixangle, 1)
}

public think(id)
{
	if (g_bots != B_STILL || !is_user_alive(id) || !is_user_bot(id))
		return FMRES_IGNORED
	new Float:still[3]
	pev(id, pev_velocity, still)
	still[0] = still[1] = 0.0
	set_pev(id, pev_velocity, still)
	set_pev(id, pev_maxspeed, 1.0)
	if (g_is_put[id])
	{
		new Float:at[3]
		pev(id, pev_origin, at)
		if (get_distance_f(at, g_put[id]) > 40.0)
			stand(id)
	}
	set_pev(id, pev_button, g_is_put[id] && g_low[id] ? IN_DUCK : 0) // (no shots nor grenades either)
	return FMRES_IGNORED
}

// ---- what a shot does

public struck(victim, attacker, Float:damage, Float:way[3], trace, bits)
	g_part[victim] = get_tr2(trace, TR_iHitgroup)

public hurt(victim, with, attacker, Float:damage, bits)
{
	if (!is_user_bot(victim) && !g_hurt[victim])
	{
		SetHamParamFloat(4, 0.0)
		return HAM_SUPERCEDE
	}
	// (more health than any shot takes away; it goes back to 100 afterwards)
	set_pev(victim, pev_health, 5000.0)
	return HAM_IGNORED
}

public hurt_after(victim, with, attacker, Float:damage, bits)
{
	if (!is_user_bot(victim) && !g_hurt[victim])
		return
	new Float:left
	pev(victim, pev_health, left)
	set_pev(victim, pev_health, 100.0)
	new done = floatround(5000.0 - left)
	if (!(1 <= attacker <= MaxClients) || attacker == victim || is_user_bot(attacker) || done <= 0)
		return
	new Float:now = get_gametime(), Float:a[3], Float:b[3]
	if (now - g_lastHit[attacker] > 2.5)
		g_total[attacker] = g_shots[attacker] = 0
	g_lastHit[attacker] = now
	g_total[attacker] += done
	g_shots[attacker]++
	pev(attacker, pev_origin, a)
	pev(victim, pev_origin, b)
	static const PARTS[][] = { "body", "head", "chest", "stomach", "left arm", "right arm", "left leg", "right leg" }
	new part = 0 <= g_part[victim] <= 7 ? g_part[victim] : 0 // (0: a grenade, a knife)
	g_part[victim] = 0
	tell(attacker, done >= 100 ? 255 : 240, done >= 100 ? 90 : 220, 90, 0.6, 1.8, "%d   %s   %d m^n%d in %d hits%s", done, PARTS[part], floatround(get_distance_f(a, b) / 40.0), g_total[attacker], g_shots[attacker], g_total[attacker] >= 100 ? ": enough to kill" : "")
}

// ---- grenades

public model_set(e, const model[])
{
	if (!pev_valid(e) || !equal(model, "models/w_", 9))
		return
	static kind[32]
	pev(e, pev_classname, kind, charsmax(kind))
	new id = pev(e, pev_owner)
	if (!equal(kind, "grenade") || !(1 <= id <= MaxClients) || !is_user_connected(id) || is_user_bot(id) || containi(model, "c4") >= 0)
		return
	for (new i = 0; i < MAX_FLYING; i++)
		if (!g_flying[i])
		{
			g_flying[i] = e
			g_owner[i] = id
			g_since[i] = get_gametime()
			g_way[i] = 0.0
			pev(e, pev_origin, g_last[i])
			break
		}
	pev(id, pev_origin, g_thrown[id])
	pev(id, pev_v_angle, g_thrown_view[id])
	g_landed[id] = g_thrown[id]
	g_threw[id] = true
	g_grenade[id] = containi(model, "flash") >= 0 ? CSW_FLASHBANG : containi(model, "smoke") >= 0 ? CSW_SMOKEGRENADE : CSW_HEGRENADE
	g_again[id] = get_gametime() + 0.8
}

public follow()
{
	new Float:now = get_gametime(), Float:at[3], kind[32]
	for (new i = 0; i < MAX_FLYING; i++)
	{
		if (!g_flying[i])
			continue
		new id = g_owner[i], bool:there = bool:pev_valid(g_flying[i])
		if (there)
		{
			pev(g_flying[i], pev_classname, kind, charsmax(kind))
			there = bool:equal(kind, "grenade")
		}
		if (!there || now - g_since[i] > 6.0 || !is_user_connected(id))
		{
			if (is_user_connected(id))
				client_print_color(id, print_team_default, "^4[Practice]^1 %.1f seconds, %d metres. /back: where you threw it from.", now - g_since[i], floatround(g_way[i] / 40.0))
			g_flying[i] = 0
			continue
		}
		pev(g_flying[i], pev_origin, at)
		new Float:step = get_distance_f(at, g_last[i])
		if (step < 3.0)
			continue
		if (g_lines[id])
			beam(id, g_last[i], at, { 255, 210, 60 }, 80, 14, 220)
		g_way[i] += step
		g_last[i] = at
		g_landed[id] = at
	}
}

public watch()
{
	new Float:now = get_gametime()
	set_team_scores(0, 0)
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_alive(id) || is_user_bot(id) || !g_ammo[id])
			continue
		if (g_grenade[id] && now > g_again[id])
		{
			static const NAMES[][] = { "weapon_hegrenade", "weapon_flashbang", "weapon_smokegrenade" }
			new const NUMS[] = { CSW_HEGRENADE, CSW_FLASHBANG, CSW_SMOKEGRENADE }
			for (new k = 0; k < sizeof NUMS; k++)
				if (NUMS[k] == g_grenade[id] && !user_has_weapon(id, NUMS[k]))
				{
					give_item(id, NAMES[k])
					engclient_cmd(id, NAMES[k])
				}
			g_grenade[id] = 0
		}
		new w = get_user_weapon(id)
		if (w && w != CSW_KNIFE && w != CSW_HEGRENADE && w != CSW_FLASHBANG && w != CSW_SMOKEGRENADE && w != CSW_C4 && cs_get_user_bpammo(id, w) < 60)
			cs_set_user_bpammo(id, w, 120)
	}
}
