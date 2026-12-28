// Death Race: everybody has a lane with boxes in the way. Break them, with whatever comes out of them good or bad, and be the first
// to press the button at the end. For the deathrace_ maps.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <csnz_rounds>

new const ONES[][] = { "weapon_knife" }
new const GUNS[][] = { "weapon_glock18", "weapon_deagle", "weapon_mp5", "weapon_m3", "weapon_scout", "weapon_ak47", "weapon_hegrenade" }
new Float:g_end[3], bool:g_hasEnd, bool:g_fast[33], g_end_button, g_blast

public plugin_precache()
	g_blast = precache_model("sprites/zerogxplode.spr")

public plugin_init()
{
	register_plugin("Other: Death Race", "1.0", "Counter-Strike Nexon: Revived")
	one_side()
	own_weapons()
	bots_ready()
	for (new i = 0; i < sizeof GOALS; i++)
		create_cvar(GOALS[i], "")
	rounds_begin("Death Race", 5, 180, 7, true)
	RegisterHam(Ham_Use, "func_button", "pressed", 0)
	RegisterHam(Ham_TakeDamage, "func_breakable", "box_hit", 1)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_CS_Player_ResetMaxSpeed, "player", "speed", 1, true)
	set_task(1.0, "find_end")
}

// the button that is farthest from where they start
public find_end()
{
	new e = engfunc(EngFunc_FindEntityByString, -1, "classname", "info_player_start"), Float:from[3], Float:at[3], Float:best
	if (e > 0)
		pev(e, pev_origin, from)
	e = -1
	while ((e = engfunc(EngFunc_FindEntityByString, e, "classname", "func_button")) > 0)
	{
		middle_of(e, at)
		if (get_distance_f(from, at) > best)
		{
			best = get_distance_f(from, at)
			g_end = at
			g_end_button = e
			g_hasEnd = true
		}
	}
}

public round_roles()
	arrayset(g_fast, false, sizeof g_fast)

public round_arm(id)
{
	rules(id, "Death Race", "Break the boxes in your way and be the first to press the switch at the end.")
	keep_weapons(id, ONES, sizeof ONES)
	cs_set_user_armor(id, 0, CS_ARMOR_NONE)
	set_user_gravity(id, 1.0)
	calm(id, true)
	if (g_roundState == R_READY)
		set_user_maxspeed(id, 1.0)
	if (is_user_bot(id) && g_hasEnd)
		bot_goal(id, g_end, 60.0, 3)
}

public round_go()
{
	// (the button of the start opens the lanes, if the map has one)
	new e = -1
	while ((e = engfunc(EngFunc_FindEntityByString, e, "classname", "func_button")) > 0)
	{
		new target[32]
		pev(e, pev_target, target, charsmax(target))
		if (e != g_end_button && containi(target, "start") >= 0)
			ExecuteHamB(Ham_Use, e, 0, 0, 2, 1.0)
	}
	FOR_ALIVE(id)
		ExecuteHamB(Ham_CS_Player_ResetMaxSpeed, id)
	tell(0, 120, 255, 120, 0.3, 2.0, "GO!")
}

public speed(id)
	if (is_user_alive(id) && g_fast[id])
		set_user_maxspeed(id, get_user_maxspeed(id) * 1.5)

public hurt(id, by, who, Float:damage)
	return g_roundState != R_PLAY ? HAM_SUPERCEDE : HAM_IGNORED

public box_hit(e, by, who)
{
	if (!(1 <= who <= MaxClients) || !is_user_alive(who) || pev(e, pev_solid) != SOLID_NOT && pev(e, pev_health) > 0.0)
		return
	static Float:last[33]
	if (get_gametime() - last[who] < 0.3)
		return
	last[who] = get_gametime()
	prize(who, e)
}

prize(id, e)
{
	new Float:at[3], text[64]
	middle_of(e, at)
	switch (random(12))
	{
		case 0, 1, 2:
		{
			new i = random(sizeof GUNS)
			give_item(id, GUNS[i])
			copy(text, charsmax(text), GUNS[i][7])
			strtoupper(text)
			format(text, charsmax(text), "A %s!", text)
		}
		case 3:
		{
			set_user_health(id, get_user_health(id) + 50)
			copy(text, charsmax(text), "+50 health!")
		}
		case 4:
		{
			g_fast[id] = true
			ExecuteHamB(Ham_CS_Player_ResetMaxSpeed, id)
			copy(text, charsmax(text), "You run faster!")
		}
		case 5:
		{
			set_user_gravity(id, 0.5)
			copy(text, charsmax(text), "You weigh half!")
		}
		case 6:
		{
			cs_set_user_armor(id, 100, CS_ARMOR_VESTHELM)
			copy(text, charsmax(text), "Armor!")
		}
		case 7:
		{
			copy(text, charsmax(text), "It was a bomb!")
			effect_at(at, TE_EXPLOSION)
			write_short(g_blast)
			write_byte(20)
			write_byte(15)
			write_byte(TE_EXPLFLAG_NONE)
			message_end()
			ExecuteHamB(Ham_TakeDamage, id, id, id, 45.0, DMG_BLAST) // (with nobody as the attacker it does nothing)
		}
		case 8:
		{
			copy(text, charsmax(text), "Back a bit!")
			new Float:v[3]
			pev(id, pev_v_angle, v)
			engfunc(EngFunc_MakeVectors, v)
			global_get(glb_v_forward, v)
			v[0] *= -700.0
			v[1] *= -700.0
			v[2] = 260.0
			set_pev(id, pev_velocity, v)
		}
		default: return
	}
	tell(id, 255, 220, 80, 0.3, 2.0, "%s", text)
}

public pressed(e, id)
{
	if (e != g_end_button || g_roundState != R_PLAY || !(1 <= id <= MaxClients) || !is_user_alive(id))
		return
	won(id)
}

won(id)
{
	new name[32]
	get_user_name(id, name, charsmax(name))
	add_frags(id, 5)
	round_over(get_user_team(id), "%s wins the Death Race!", name)
}

public round_second(left)
{
	if (!count_side(0, true))
	{
		round_over(0, "Nobody got there.")
		return
	}
	new Float:me[3]
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id))
			continue
		pev(id, pev_origin, me)
		if (g_hasEnd && get_distance_f(me, g_end) < 90.0)
		{
			won(id)
			return
		}
		clear_way(id, me)
	}
}

// the AI players don't break what they aren't told to: the box in front of them
clear_way(id, const Float:me[3])
{
	new Float:to[3], Float:v[3], e
	for (new i = 0; i < 3; i++)
		v[i] = g_end[i] - me[i]
	v[2] = 0.0
	new Float:far = floatmax(1.0, floatsqroot(v[0] * v[0] + v[1] * v[1]))
	to = me
	to[0] += v[0] / far * 90.0
	to[1] += v[1] / far * 90.0
	engfunc(EngFunc_TraceHull, me, to, IGNORE_MONSTERS, HULL_HUMAN, id, 0)
	e = get_tr2(0, TR_pHit)
	if (!pev_valid(e))
		return
	new kind[24]
	pev(e, pev_classname, kind, charsmax(kind))
	if (equal(kind, "func_breakable"))
		ExecuteHamB(Ham_TakeDamage, e, id, id, 35.0, DMG_SLASH)
}

public round_late()
	round_over(0, "The time is over: nobody got there.")

public round_look(id, line[], len)
{
	new Float:me[3], way[8]
	pev(id, pev_origin, me)
	way_to(id, g_end, way, charsmax(way))
	formatex(line, len, "The end is %s, %d m", way, floatround(get_distance_f(me, g_end) / 39.4))
}
