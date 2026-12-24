// Grenade War: only grenades. A new one comes a moment after each throw.
// The idea is Loner-Strike's (https://github.com/jamesontucker/Loner-Strike, GPL 3).
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>

const Float:REACH = 1500.0 // the AI players throw at somebody nearer than this
new Float:g_empty[33]      // since when they have none
new g_foe[33], Float:g_pull[33], Float:g_throw[33], Float:g_rest[33], Float:g_aim[33][3]

public plugin_init()
{
	register_plugin("Other: Grenade War", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	register_forward(FM_CmdStart, "command")
	set_task(0.25, "watch", 0, "", 0, "b")
}

public spawned(id)
{
	g_empty[id] = g_pull[id] = g_throw[id] = 0.0
	g_foe[id] = 0
	if (is_user_alive(id))
		rules(id, "Grenade War", "Only grenades. You get a new one right after each throw.")
}

public watch()
{
	new Float:now = get_gametime()
	FOR_ALIVE(id)
	{
		new ids[32], num
		get_user_weapons(id, ids, num)
		for (new i = 0; i < num; i++)
			if (ids[i] != CSW_KNIFE && ids[i] != CSW_HEGRENADE)
			{
				strip_user_weapons(id)
				give_item(id, "weapon_knife")
				g_empty[id] = 1.0
				break
			}
		if (!user_has_weapon(id, CSW_HEGRENADE))
		{
			if (g_empty[id] == 0.0)
				g_empty[id] = now
			else if (now - g_empty[id] > 0.7)
			{
				give_item(id, "weapon_hegrenade")
				engclient_cmd(id, "weapon_hegrenade")
				g_empty[id] = 0.0
			}
		}
		if (is_user_bot(id))
			plan(id, now)
	}
}

// ---- the AI players: they throw at whoever they see, not only where their own AI would

plan(id, Float:now)
{
	if (now < g_throw[id] || now < g_rest[id] || !user_has_weapon(id, CSW_HEGRENADE))
		return
	g_foe[id] = foe_in_sight(id, REACH)
	if (!g_foe[id])
		return
	if (get_user_weapon(id) != CSW_HEGRENADE)
	{
		engclient_cmd(id, "weapon_hegrenade")
		g_rest[id] = now + 0.6 // (it takes it out)
		return
	}
	g_pull[id] = now
	g_throw[id] = now + random_float(0.7, 1.1)
	g_rest[id] = g_throw[id] + random_float(0.6, 1.6)
}

// where to look for the grenade to be next to them when it goes off
aim(id)
{
	new Float:me[3], Float:at[3], Float:going[3], foe = g_foe[id]
	pev(id, pev_origin, me)
	pev(foe, pev_origin, at)
	pev(foe, pev_velocity, going)
	new Float:away = get_distance_f(me, at), Float:ahead = floatmin(1.2, away / 700.0)
	at[0] += going[0] * ahead
	at[1] += going[1] * ahead
	static const Float:FAR[] = { 0.0, 200.0, 450.0, 800.0, 1200.0, 1500.0 }, Float:LOOK[] = { 60.0, 38.0, 14.0, -5.0, -26.0, -38.0 }
	new i = 1
	while (i < sizeof FAR - 1 && away > FAR[i])
		i++
	g_aim[id][0] = LOOK[i - 1] + (LOOK[i] - LOOK[i - 1]) * floatmin(1.0, (away - FAR[i - 1]) / (FAR[i] - FAR[i - 1])) - (at[2] - me[2]) * 0.03
	g_aim[id][1] = floatatan2(at[1] - me[1], at[0] - me[0], degrees)
}

public command(id, uc)
{
	if (g_throw[id] == 0.0 || !is_user_alive(id) || !is_user_bot(id))
		return FMRES_IGNORED
	new Float:now = get_gametime()
	if (now > g_throw[id] + 0.35 || get_user_weapon(id) != CSW_HEGRENADE || !is_user_alive(g_foe[id]))
		return FMRES_IGNORED
	new buttons = get_uc(uc, UC_Buttons)
	set_uc(uc, UC_Buttons, now < g_throw[id] ? buttons | IN_ATTACK : buttons & ~IN_ATTACK)
	if (now > g_throw[id] - 0.15)
	{
		if (now < g_throw[id])
			aim(id)
		// (it goes on walking to where it was: the move is relative to the view)
		new Float:view[3], Float:ahead, Float:side
		get_uc(uc, UC_ViewAngles, view)
		get_uc(uc, UC_ForwardMove, ahead)
		get_uc(uc, UC_SideMove, side)
		new Float:turn = g_aim[id][1] - view[1]
		set_uc(uc, UC_ForwardMove, ahead * floatcos(turn, degrees) - side * floatsin(turn, degrees))
		set_uc(uc, UC_SideMove, ahead * floatsin(turn, degrees) + side * floatcos(turn, degrees))
		view[0] = g_aim[id][0]
		view[1] = g_aim[id][1]
		set_uc(uc, UC_ViewAngles, view)
		set_pev(id, pev_v_angle, view)
		view[0] /= -3.0
		set_pev(id, pev_angles, view)
	}
	return FMRES_HANDLED
}
