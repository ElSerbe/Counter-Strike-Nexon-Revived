// Predator: one player hunts the rest with a knife. They can hardly be seen, run faster and leap; the others have guns, little
// ammunition, and a rescue that comes at the end if somebody waits for it in the open.
// The idea is in Loner-Strike's list of modes (jamesontucker); this is written from scratch.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <csnz_rounds>

new const KNIFE[][] = { "weapon_knife" }
new const GUNS[][] = { "weapon_mp5", "weapon_m3", "weapon_famas", "weapon_galil", "weapon_ump45", "weapon_xm1014", "weapon_scout" }
const READY_TIME = 12
const ROUND_TIME = 210
const RESCUE_AT = 80 // seconds left when it opens
const Float:RESCUE_REACH = 130.0
new bool:g_hunts[33], Float:g_seen[33], Float:g_leap[33], g_gun[33], g_look[33], Float:g_beat[33]
new Float:g_places[MAX_PLACES][3], g_num = -1, Float:g_rescue[3], bool:g_open, Float:g_done, Float:g_need

public plugin_precache()
	precache_beam()

public plugin_init()
{
	register_plugin("Other: Predator", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	ask_places()
	bots_ready()
	rounds_begin("Predator", READY_TIME, ROUND_TIME, 5)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_forward(FM_PlayerPreThink, "moves")
}

public round_roles()
{
	new bool:taken[33], all = count_side(0, false), id
	if (g_num < 0)
		g_num = get_places(g_places)
	bots_forget()
	arrayset(g_hunts, false, sizeof g_hunts)
	for (new i = 0; i < 1 + (all - 1) / 11; i++)
		if ((id = next_of(taken)))
			g_hunts[id] = true
	for (id = 1; id <= MaxClients; id++)
		if (playing(id))
		{
			put_in_side(id, g_hunts[id] ? 1 : 2)
			g_gun[id] = random(sizeof GUNS)
		}
	g_open = false
	g_done = 0.0
}

public round_arm(id)
{
	g_look[id] = -1
	g_seen[id] = 0.0
	if (g_hunts[id])
	{
		new hunters
		for (new o = 1; o <= MaxClients; o++)
			if (playing(o) && g_hunts[o])
				hunters++
		keep_weapons(id, KNIFE, sizeof KNIFE)
		new health = 250 + 90 * (count_side(0, false) - hunters) / max(1, hunters)
		set_user_health(id, is_user_bot(id) ? health * 3 / 2 : health) // (an AI player hides worse)
		cs_set_user_armor(id, 0, CS_ARMOR_NONE)
		set_user_gravity(id, 0.6)
		if (g_roundState == R_READY)
			set_user_maxspeed(id, 1.0)
		else
			fast(id)
		calm(id, g_roundState == R_READY)
		tell(id, 255, 70, 50, 0.24, 7.0, "You are the PREDATOR^nThey hardly see you until you strike. RELOAD: leap. Don't let them leave.")
	}
	else
	{
		new names[3][24]
		copy(names[0], charsmax(names[]), "weapon_knife")
		copy(names[1], charsmax(names[]), "weapon_deagle")
		copy(names[2], charsmax(names[]), GUNS[g_gun[id]])
		keep_weapons(id, names, sizeof names)
		cs_set_user_bpammo(id, CSW_DEAGLE, 14)
		new gun = get_weaponid(names[2])
		cs_set_user_bpammo(id, gun, gun == CSW_M3 || gun == CSW_XM1014 ? 24 : gun == CSW_SCOUT ? 20 : 75)
		cs_set_user_armor(id, 50, CS_ARMOR_KEVLAR)
		engclient_cmd(id, names[2])
		set_user_rendering(id)
		set_user_gravity(id, 1.0)
		calm(id, g_roundState == R_READY)
		tell(id, 120, 200, 255, 0.24, 7.0, "Stay together. Something hunts you, and you'll hardly see it.^nKill it, or live until the rescue comes.")
	}
	rules(id, "Predator", "One player hunts the others, almost invisible. They win if they kill the Predator or get to the rescue at the end.")
}

fast(id)
{
	ExecuteHamB(Ham_CS_Player_ResetMaxSpeed, id)
	set_user_maxspeed(id, get_user_maxspeed(id) * 1.22)
}

public round_go()
{
	FOR_ALIVE(id)
	{
		calm(id, false)
		if (g_hunts[id])
			fast(id)
	}
	tell(0, 255, 70, 50, 0.24, 3.0, "The hunt begins!")
}

public hurt(id, by, who, Float:damage, bits)
{
	if (g_hunts[id] && (bits & DMG_FALL)) // (it lands on its feet)
		return HAM_SUPERCEDE
	if (!(1 <= who <= MaxClients) || who == id)
		return HAM_IGNORED
	if (g_roundState != R_PLAY)
		return HAM_SUPERCEDE
	g_seen[id] = g_seen[who] = get_gametime()
	if (g_hunts[who] && !g_hunts[id])
	{
		SetHamParamFloat(4, floatmax(damage * 2.0, 55.0))
		return HAM_HANDLED
	}
	return HAM_IGNORED
}

public killed(id, who)
{
	set_user_rendering(id)
	if (1 <= who <= MaxClients && who != id && g_hunts[who] && is_user_alive(who))
		set_user_health(who, get_user_health(who) + 80)
}

// the leap, and how much of the Predator is seen: almost nothing, more while it runs, all of it when it strikes or is hit
public moves(id)
{
	if (!is_user_alive(id) || !g_hunts[id])
		return
	new Float:now = get_gametime(), Float:speed[3], buttons = pev(id, pev_button)
	pev(id, pev_velocity, speed)
	new bool:ground = bool:(pev(id, pev_flags) & FL_ONGROUND)
	new bool:jump = is_user_bot(id) ? now - g_leap[id] > 6.0 && ground && foe_in_sight(id, 520.0) && !foe_in_sight(id, 180.0) : bool:(buttons & IN_RELOAD)
	if (jump && g_roundState == R_PLAY && ground && now - g_leap[id] > 5.0)
	{
		new Float:view[3], Float:ahead[3]
		pev(id, pev_v_angle, view)
		view[0] = floatclamp(view[0], -50.0, 0.0)
		engfunc(EngFunc_MakeVectors, view)
		global_get(glb_v_forward, ahead)
		speed[0] = ahead[0] * 720.0
		speed[1] = ahead[1] * 720.0
		speed[2] = floatmax(250.0, ahead[2] * 720.0)
		set_pev(id, pev_velocity, speed)
		g_leap[id] = now
	}
	new amount = now - g_seen[id] < 1.3 && g_seen[id] > 0.0 ? 255 : floatsqroot(speed[0] * speed[0] + speed[1] * speed[1]) > 120.0 ? 26 : 9
	if (g_look[id] == amount)
		return
	g_look[id] = amount
	if (amount == 255)
		set_user_rendering(id, kRenderFxGlowShell, 255, 40, 20, kRenderNormal, 12)
	else
		set_user_rendering(id, kRenderFxNone, 0, 0, 0, kRenderTransAlpha, amount)
}

// how far the nearest of the other side is
Float:nearest(id, Float:at[3], &who = 0)
{
	new Float:me[3], Float:there[3], Float:best = 99999.0
	pev(id, pev_origin, me)
	who = 0
	FOR_ALIVE(o)
		if (g_hunts[o] != g_hunts[id])
		{
			pev(o, pev_origin, there)
			new Float:away = get_distance_f(me, there)
			if (away < best)
				best = away, at = there, who = o
		}
	return best
}

public round_second(left)
{
	new hunters = count_side(1, true), prey = count_side(2, true)
	if (!hunters)
	{
		round_over(prey ? 2 : 0, prey ? "The Predator is dead!" : "Nobody is left.")
		return
	}
	if (!prey)
	{
		round_over(1, "The Predator got everybody.")
		return
	}
	if (!g_open && left <= RESCUE_AT)
		open_rescue(prey)
	if (g_open)
	{
		new inside = waiting()
		static const GREEN[3] = { 60, 255, 120 }
		circle(0, g_rescue, RESCUE_REACH, GREEN)
		mark(0, 0, g_rescue, GREEN, 3, "Rescue")
		g_done += float(min(inside, 3))
		if (inside && g_done >= g_need)
		{
			FOR_ALIVE(id)
				if (!g_hunts[id])
					add_frags(id, 3)
			round_over(2, "The rescue is here: %d got away!", prey)
			return
		}
	}
	think(left)
}

open_rescue(prey)
{
	// the open place that is farthest from the hunters
	new Float:at[3], Float:value = -1.0
	for (new i = 0; i < g_num; i++)
	{
		new Float:v = random_float(0.0, 400.0)
		FOR_ALIVE(id)
			if (g_hunts[id])
			{
				pev(id, pev_origin, at)
				v += get_distance_f(at, g_places[i])
			}
		if (v > value)
			value = v, g_rescue = g_places[i]
	}
	if (value < 0.0 && !walked_place(g_rescue))
		return
	g_open = true
	g_done = 0.0
	g_need = 12.0 + 3.0 * prey // (seconds of one person; up to three together make it come sooner)
	tell(0, 90, 255, 140, 0.24, 5.0, "The rescue is coming! Hold the green circle.")
	client_cmd(0, "spk radio/moveout")
}

waiting()
{
	new num, Float:at[3]
	FOR_ALIVE(id)
		if (!g_hunts[id])
		{
			pev(id, pev_origin, at)
			if (floatabs(at[2] - g_rescue[2]) > 90.0)
				continue
			at[2] = g_rescue[2]
			if (get_distance_f(at, g_rescue) < RESCUE_REACH)
				num++
		}
	return num
}

public round_late()
	round_over(1, "Nobody came for them: the Predator wins.")

public round_look(id, line[], len)
{
	new Float:at[3], way[12]
	if (g_hunts[id])
	{
		new Float:away = nearest(id, at), Float:wait = 5.0 - (get_gametime() - g_leap[id])
		if (away > 90000.0)
			return
		way_to(id, at, way, charsmax(way))
		new jump[16]
		if (wait > 0.0)
			formatex(jump, charsmax(jump), "in %d", floatround(wait, floatround_ceil))
		else
			jump = "ready"
		formatex(line, len, "The nearest: %d m, %s   Leap: %s%s", floatround(away / 40.0), way, jump, g_open ? "^nKeep them out of the green circle!" : "")
	}
	else if (g_open)
	{
		new Float:me[3]
		pev(id, pev_origin, me)
		way_to(id, g_rescue, way, charsmax(way))
		formatex(line, len, "Rescue: %d m, %s   %d%%", floatround(get_distance_f(me, g_rescue) / 40.0), way, min(100, floatround(100.0 * g_done / g_need)))
	}
	else if (g_roundState == R_READY)
		copy(line, len, "Get away from here, and stay together!")
	else
		formatex(line, len, "Alive: %d   The rescue comes in %d s", count_side(2, true), max(0, g_roundLeft - RESCUE_AT))
}

// each second: the heart of who has it near, and the AI players
think(left)
{
	new Float:at[3], who, Float:now = get_gametime()
	FOR_ALIVE(id)
	{
		new Float:away = nearest(id, at, who)
		if (g_hunts[id])
		{
			keep_weapons(id, KNIFE, sizeof KNIFE)
			// (the AI players don't shoot at what nobody would see)
			leave_alone(id, now - g_seen[id] > 2.5 && away > (g_look[id] > 20 ? 420.0 : 240.0))
			if (is_user_bot(id) && who)
				bot_goal(id, at, 60.0, 0)
			continue
		}
		if (!is_user_bot(id))
		{
			if (away < 650.0 && now - g_beat[id] > (away < 300.0 ? 0.9 : 1.9))
			{
				g_beat[id] = now
				client_cmd(id, "spk player/heartbeat%d", away < 300.0 ? 3 : 1)
			}
			continue
		}
		if (g_open)
			bot_goal(id, g_rescue, RESCUE_REACH - 40.0, 2)
		else if (g_num > 0 && !(left % 25)) // (two or three groups that move on now and then)
			bot_goal(id, g_places[(id % 3 + left / 25) % g_num], 260.0, 0)
	}
}
