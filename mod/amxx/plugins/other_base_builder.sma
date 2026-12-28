// Base Builder: the Counter-Terrorists have a minute to build something to hide behind, with boxes; then the zombies come. A box can
// be broken with claws, nobody sees nor shoots through one, and who dies becomes a zombie, like those of the game's zombie modes. The builders win if one of them
// is still alive at the end.
// The idea is Tirant's Base Builder, which Loner-Strike has too (https://github.com/jamesontucker/Loner-Strike): there it moves the
// blocks of maps made for it. This one is written from scratch, with boxes of its own, and works in any map.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_rounds>
#include <csnz_zombie>

const BUILD_TIME = 60
const ROUND_TIME = 210
const EACH = 14          // boxes for each builder
const MAX_BOXES = 150
const Float:SIDE = 64.0
const Float:STRONG = 450.0
const Float:CLAW = 75.0  // what a blow takes from a box
const BOX = 5540         // pev_iuser4 of ours; iuser3: whose
new const CLAWS[][] = { "weapon_knife" }
new const GUNS[][] = { "weapon_m4a1", "weapon_ak47", "weapon_mp5", "weapon_m3", "weapon_xm1014", "weapon_galil", "weapon_famas" }
new const g_model[] = "models/ptn_villa/villa_woodbox01.mdl" // (64 units each side; its middle is 48 under its origin)
new bool:g_hasModel, g_class, g_box[MAX_BOXES], Float:g_at[MAX_BOXES][3], g_num
new bool:g_zombie[33], g_left[33], g_old[33], Float:g_blow[33], Float:g_base[33][3], g_step[33], g_gun[33], Float:g_still[33], bool:g_open, g_gap[33]
new Float:g_places[24][3], g_placesNum

public plugin_precache()
{
	g_hasModel = file_exists(g_model, true) != 0
	if (g_hasModel)
		precache_model(g_model)
	precache_beam()
	zombies_precache()
}

public plugin_init()
{
	register_plugin("Other: Base Builder", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	ask_corners()
	bots_ready()
	zombies_ready()
	set_pcvar_num(create_cvar("csnz_walls", "0"), 1) // (botassist: the AI players don't see through the boxes)
	g_class = engfunc(EngFunc_AllocString, "info_target")
	rounds_begin("Base Builder", BUILD_TIME, ROUND_TIME, 5)
	roles_wished("Zombie", "Builder")
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_forward(FM_CmdStart, "command")
	set_task(0.5, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

public round_roles()
{
	bots_forget()
	while (g_num)
		take_box(g_num - 1)
	if (!g_placesNum)
		g_placesNum = corners(g_places, sizeof g_places)
	new bool:taken[33], all = count_side(0, false), id, bool:used[24]
	arrayset(g_zombie, false, sizeof g_zombie)
	for (new i = 0; i < max(1, all / 4); i++)
		if ((id = next_of(taken, 1)))
			g_zombie[id] = true
	for (id = 1; id <= MaxClients; id++)
		if (playing(id))
		{
			put_in_side(id, g_zombie[id] ? 1 : 2)
			g_left[id] = EACH
			g_step[id] = 0
			g_gun[id] = random(sizeof GUNS)
			g_base[id][2] = -99999.0
			if (!g_zombie[id] && is_user_bot(id) && g_placesNum) // (a corner for each, while there are)
			{
				new i = random(g_placesNum), n = 0
				while (used[i] && ++n < g_placesNum)
					i = (i + 1) % g_placesNum
				used[i] = true
				g_base[id] = g_places[i]
				g_gap[id] = gap_of(i)
			}
		}
	g_open = false
}

public round_arm(id)
{
	rules(id, "Base Builder", "Build with boxes in the first minute, and hold out until the end. The zombies break them with their claws, and nobody shoots through one: leave a gap. E: put a box. R: take it back.")
	if (g_zombie[id])
	{
		keep_weapons(id, CLAWS, sizeof CLAWS)
		make_zombie(id, 1200 + 150 * count_side(2, true))
		if (g_open)
			set_user_maxspeed(id, zombie_speed(id))
		calm(id, !g_open)
		if (!g_open)
			tell(id, 90, 255, 90, 0.24, 6.0, "You are a ZOMBIE (%s).^nThey are building: wait.", Z_NAMES[g_zKind[id]])
		return
	}
	not_zombie(id)
	new names[3][24]
	copy(names[0], charsmax(names[]), "weapon_knife")
	copy(names[1], charsmax(names[]), "weapon_deagle")
	copy(names[2], charsmax(names[]), GUNS[g_gun[id]])
	keep_weapons(id, names, sizeof names)
	engclient_cmd(id, names[2])
	set_user_gravity(id, 1.0)
	set_user_rendering(id)
	calm(id, false)
	tell(id, 255, 220, 80, 0.24, 6.0, "Build! You have %d boxes.^nE: put one where you look. R: take it back.", g_left[id])
}

public round_go()
{
	g_open = true
	FOR_ALIVE(id)
		if (g_zombie[id])
		{
			calm(id, false)
			ExecuteHamB(Ham_CS_Player_ResetMaxSpeed, id)
			set_user_maxspeed(id, zombie_speed(id))
		}
	tell(0, 90, 255, 90, 0.24, 3.0, "The zombies are coming!")
	client_cmd(0, "spk ambience/wolfhowl01")
}

public killed(victim, killer)
{
	set_user_rendering(victim)
	if (g_roundState != R_PLAY)
		return
	if (!g_zombie[victim])
	{
		g_zombie[victim] = true
		bot_free(victim)
		client_print_color(victim, print_team_default, "^4[Base Builder]^1 You are a zombie now.")
	}
	set_task(4.0, "rise", victim)
}

public rise(id)
{
	if (g_roundState != R_PLAY || !is_user_connected(id) || is_user_alive(id) || !playing(id))
		return
	g_zombie[id] = true
	put_in_side(id, 1)
	g_held[id] = false
	ExecuteHamB(Ham_CS_RoundRespawn, id)
}

public hurt(victim, inflictor, attacker, Float:damage, bits)
{
	if (!g_open)
		return HAM_SUPERCEDE
	if (1 <= attacker <= MaxClients && attacker != victim && g_zombie[attacker])
	{
		SetHamParamFloat(4, 45.0)
		return HAM_HANDLED
	}
	return HAM_IGNORED
}

public round_second(left)
{
	for (new id = 1; id <= MaxClients; id++) // (who came in when the round had begun: with the zombies)
		if (g_held[id] && playing(id) && !is_user_alive(id) && !task_exists(id))
			set_task(4.0, "rise", id)
	if (!count_side(2, true))
		round_over(1, "The zombies have got everybody!")
}

public round_late()
	round_over(2, "The builders have held out!")

public round_look(id, line[], len)
{
	new n = count_side(2, true)
	if (g_zombie[id])
		formatex(line, len, g_open ? "Builders left: %d   Break their boxes!" : "They are building: %d", n)
	else
		formatex(line, len, "Builders left: %d   Boxes: %d   E: put   R: take back", n, g_left[id])
}

// ---- the boxes

public command(id, uc)
{
	if (!is_user_alive(id) || g_roundState != R_READY && g_roundState != R_PLAY)
		return FMRES_IGNORED
	new buttons = get_uc(uc, UC_Buttons), pressed = buttons & ~g_old[id]
	g_old[id] = buttons
	if (g_zombie[id])
		return claws(id, uc, buttons)
	if (is_user_bot(id))
		return FMRES_IGNORED
	if (pressed & IN_USE)
		put_looking(id)
	if (pressed & IN_RELOAD)
	{
		new i = box_ahead(id, 260.0)
		if (i >= 0 && pev(g_box[i], pev_iuser3) == id)
		{
			take_box(i)
			g_left[id]++
			client_cmd(id, "spk buttons/blip1")
		}
	}
	return FMRES_IGNORED
}

// the box somebody looks at, or -1
box_ahead(id, Float:reach)
{
	new Float:eye[3], Float:up[3], Float:view[3], Float:ahead[3]
	pev(id, pev_origin, eye)
	pev(id, pev_view_ofs, up)
	add_to(eye, up)
	pev(id, pev_v_angle, view)
	engfunc(EngFunc_MakeVectors, view)
	global_get(glb_v_forward, ahead)
	for (new i = 0; i < 3; i++)
		ahead[i] = eye[i] + ahead[i] * reach
	engfunc(EngFunc_TraceLine, eye, ahead, DONT_IGNORE_MONSTERS, id, 0)
	new e = get_tr2(0, TR_pHit)
	for (new i = 0; i < g_num; i++)
		if (g_box[i] == e)
			return i
	return -1
}

put_looking(id)
{
	if (!g_left[id])
	{
		client_print(id, print_center, "You have no boxes left.")
		return
	}
	new Float:eye[3], Float:up[3], Float:view[3], Float:to[3], Float:away[3], Float:floor
	pev(id, pev_origin, eye)
	floor = eye[2] - 36.0
	pev(id, pev_view_ofs, up)
	add_to(eye, up)
	pev(id, pev_v_angle, view)
	engfunc(EngFunc_MakeVectors, view)
	global_get(glb_v_forward, to)
	for (new i = 0; i < 3; i++)
		to[i] = eye[i] + to[i] * 210.0
	engfunc(EngFunc_TraceLine, eye, to, DONT_IGNORE_MONSTERS, id, 0)
	get_tr2(0, TR_vecEndPos, to)
	get_tr2(0, TR_vecPlaneNormal, away)
	for (new i = 0; i < 3; i++)
		to[i] += away[i] * 4.0
	if (!put_box(id, to, floor))
		client_print(id, print_center, "It doesn't fit there.")
}

// in the square of that place, on the ground or on the boxes that are there
bool:put_box(id, const Float:where[3], Float:floor)
{
	if (g_num >= MAX_BOXES || !g_left[id])
		return false
	new Float:at[3], Float:down[3], Float:other[3]
	at[0] = floatround(where[0] / SIDE - 0.5) * SIDE + SIDE / 2.0
	at[1] = floatround(where[1] / SIDE - 0.5) * SIDE + SIDE / 2.0
	at[2] = floor + 60.0
	down = at
	down[2] = floor - 160.0
	engfunc(EngFunc_TraceLine, at, down, IGNORE_MONSTERS, id, 0)
	if (get_tr2(0, TR_StartSolid) || get_tr2(0, TR_AllSolid))
		return false // (a wall is there already)
	new Float:part
	get_tr2(0, TR_flFraction, part)
	if (part >= 1.0)
		return false
	get_tr2(0, TR_vecEndPos, down)
	new Float:bottom = down[2]
	for (new n = 0; n < 3; n++) // (up the boxes of that square)
		for (new i = 0; i < g_num; i++)
			if (floatabs(g_at[i][0] - at[0]) < 1.0 && floatabs(g_at[i][1] - at[1]) < 1.0 && floatabs(g_at[i][2] - SIDE / 2.0 - bottom) < 6.0)
				bottom += SIDE
	at[2] = bottom + SIDE / 2.0
	if (bottom > floor + 150.0 || engfunc(EngFunc_PointContents, at) == CONTENTS_SOLID)
		return false
	FOR_ALIVE(o)
	{
		pev(o, pev_origin, other)
		if (floatabs(other[0] - at[0]) < SIDE / 2.0 + 17.0 && floatabs(other[1] - at[1]) < SIDE / 2.0 + 17.0 && floatabs(other[2] - at[2]) < SIDE / 2.0 + 37.0)
			return false
	}
	new e = engfunc(EngFunc_CreateNamedEntity, g_class)
	if (!pev_valid(e))
		return false
	if (g_hasModel)
		engfunc(EngFunc_SetModel, e, g_model)
	set_pev(e, pev_movetype, MOVETYPE_NONE)
	set_pev(e, pev_solid, SOLID_BBOX)
	set_pev(e, pev_iuser4, BOX)
	set_pev(e, pev_iuser3, id)
	set_pev(e, pev_health, STRONG)
	engfunc(EngFunc_SetSize, e, Float:{ -32.0, -32.0, -80.0 }, Float:{ 32.0, 32.0, -16.0 })
	g_at[g_num] = at
	g_box[g_num++] = e
	at[2] += 48.0
	engfunc(EngFunc_SetOrigin, e, at)
	g_left[id]--
	emit_sound(e, CHAN_BODY, "debris/wood1.wav", 0.7, ATTN_NORM, 0, PITCH_NORM)
	return true
}

take_box(i)
{
	new e = g_box[i]
	if (e && pev_valid(e))
	{
		set_pev(e, pev_solid, SOLID_NOT)
		set_pev(e, pev_flags, pev(e, pev_flags) | FL_KILLME)
	}
	g_num--
	g_box[i] = g_box[g_num]
	g_at[i] = g_at[g_num]
}

// a zombie's blow at the box in front of it; an AI player turns to the one that is in its way
claws(id, uc, buttons)
{
	new Float:now = get_gametime(), what = FMRES_IGNORED
	if (!g_open)
		return FMRES_IGNORED
	if (is_user_bot(id))
	{
		new Float:me[3], Float:going[3], near = -1, Float:best = 90.0
		pev(id, pev_origin, me)
		pev(id, pev_velocity, going)
		if (going[0] * going[0] + going[1] * going[1] > 90.0 * 90.0 && now > g_still[id])
			return FMRES_IGNORED
		if (g_num && !foe_in_sight(id, 75.0))
			for (new i = 0; i < g_num; i++)
			{
				new Float:away = floatsqroot((me[0] - g_at[i][0]) * (me[0] - g_at[i][0]) + (me[1] - g_at[i][1]) * (me[1] - g_at[i][1]))
				if (away < best && floatabs(me[2] - g_at[i][2]) < 66.0)
					best = away, near = i
			}
		if (near < 0)
			return FMRES_IGNORED
		if (now > g_still[id])
			g_still[id] = now + 2.0 // (it goes on with it for a while)
		new Float:view[3]
		view[1] = floatatan2(g_at[near][1] - me[1], g_at[near][0] - me[0], degrees)
		view[0] = 10.0
		set_uc(uc, UC_ViewAngles, view)
		set_uc(uc, UC_ForwardMove, 200.0)
		set_uc(uc, UC_SideMove, 0.0)
		buttons = (buttons | IN_ATTACK) & ~(IN_JUMP | IN_DUCK)
		set_uc(uc, UC_Buttons, buttons)
		set_pev(id, pev_v_angle, view)
		view[0] /= -3.0
		set_pev(id, pev_angles, view)
		what = FMRES_HANDLED
	}
	if (!(buttons & (IN_ATTACK | IN_ATTACK2)) || now < g_blow[id])
		return what
	new i = box_ahead(id, 78.0)
	if (i < 0)
		return what
	g_blow[id] = now + 0.5
	new e = g_box[i], Float:left
	pev(e, pev_health, left)
	left -= CLAW
	if (left <= 0.0)
	{
		emit_sound(e, CHAN_BODY, "debris/bustcrate1.wav", VOL_NORM, ATTN_NORM, 0, PITCH_NORM)
		new Float:at[3]
		at = g_at[i]
		effect_at(at, TE_PARTICLEBURST)
		write_short(40)
		write_byte(110)
		write_byte(4)
		message_end()
		take_box(i)
		return what
	}
	set_pev(e, pev_health, left)
	emit_sound(e, CHAN_BODY, random(2) ? "debris/wood1.wav" : "debris/wood2.wav", VOL_NORM, ATTN_NORM, 0, PITCH_NORM)
	look_of(e, kRenderFxNone, { 255, 255, 255 }, kRenderTransTexture, 110 + floatround(145.0 * left / STRONG))
	return what
}

// which of the twelve boxes around a corner is left out: the side with the longest view
gap_of(i)
{
	static const MIDDLES[4] = { 1, 4, 7, 10 }
	static const Float:WAYS[4][2] = { { 0.0, -1.0 }, { 1.0, 0.0 }, { 0.0, 1.0 }, { -1.0, 0.0 } }
	new Float:from[3], Float:to[3], Float:most = -1.0, best, Float:part
	from = g_places[i]
	from[2] += 10.0
	for (new n = 0; n < 4; n++)
	{
		to = from
		to[0] += WAYS[n][0] * 1500.0
		to[1] += WAYS[n][1] * 1500.0
		engfunc(EngFunc_TraceLine, from, to, IGNORE_MONSTERS, 0, 0)
		get_tr2(0, TR_flFraction, part)
		if (part > most)
			most = part, best = n
	}
	return MIDDLES[best]
}

// ---- the AI players: a builder goes to its corner and puts boxes all around; a zombie goes where the builders are

public watch()
{
	FOR_ALIVE(id)
	{
		if (g_zombie[id])
		{
			if (!g_open)
				set_user_maxspeed(id, 1.0)
			else if (get_user_maxspeed(id) != zombie_speed(id))
				set_user_maxspeed(id, zombie_speed(id))
		}
		if (!is_user_bot(id))
			continue
		if (g_zombie[id])
		{
			if (g_open)
				hunt(id)
		}
		else if (g_roundState == R_READY || g_roundState == R_PLAY)
			build(id)
	}
}

hunt(id)
{
	new Float:me[3], Float:at[3], Float:best = 1.0e9, who
	pev(id, pev_origin, me)
	FOR_ALIVE(o)
		if (!g_zombie[o])
		{
			pev(o, pev_origin, at)
			new Float:cost = get_distance_f(me, at) * (1.0 + float((o * 7 + id * 13) % 10) / 12.0) // (not all of them to the same one)
			if (cost < best)
				best = cost, who = o
		}
	if (!who)
		return
	pev(who, pev_origin, at)
	bot_goal(id, at, 40.0, 0)
}

build(id)
{
	if (g_base[id][2] < -90000.0)
		return
	new Float:me[3], Float:mid[3]
	// the middle of a square of two by two
	mid[0] = floatround(g_base[id][0] / SIDE) * SIDE
	mid[1] = floatround(g_base[id][1] / SIDE) * SIDE
	mid[2] = g_base[id][2]
	bot_goal(id, mid, 34.0, 3)
	pev(id, pev_origin, me)
	if (g_step[id] == g_gap[id])
		g_step[id]++ // (a gap to shoot through, towards where most of the map is)
	if (g_step[id] >= 12 || !g_left[id] || floatabs(me[0] - mid[0]) > 44.0 || floatabs(me[1] - mid[1]) > 44.0 || floatabs(me[2] - mid[2]) > 60.0)
	{
		if (g_step[id] >= 12 && g_open)
			bot_goal(id, mid, 52.0, 1) // (built: it fights from inside)
		return
	}
	static const Float:RING[12][2] = { { -1.5, -1.5 }, { -0.5, -1.5 }, { 0.5, -1.5 }, { 1.5, -1.5 }, { 1.5, -0.5 }, { 1.5, 0.5 }, { 1.5, 1.5 }, { 0.5, 1.5 },
		{ -0.5, 1.5 }, { -1.5, 1.5 }, { -1.5, 0.5 }, { -1.5, -0.5 } }
	new Float:at[3], i = g_step[id]
	at[0] = mid[0] + RING[i][0] * SIDE
	at[1] = mid[1] + RING[i][1] * SIDE
	at[2] = me[2]
	put_box(id, at, me[2] - 36.0)
	g_step[id]++
}
