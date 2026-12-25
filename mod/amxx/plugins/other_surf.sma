// Surf: down the ramps of a surf_ map, holding the key of the side the ramp is on, and whoever you meet is an enemy.
// The AI players surf too: that part is Loner-Strike's gm_botsurf (https://github.com/jamesontucker/Loner-Strike, GPL 3, by
// jamesontucker), made shorter here.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>

// a slope nobody can stand on, but that can be ridden: how much its side looks up
const Float:RAMP_LEAST = 0.05
const Float:RAMP_MOST = 0.7
new Float:g_still[33], Float:g_offYaw[33], Float:g_offUntil[33], Float:g_top[33], g_air

public plugin_init()
{
	register_plugin("Other: Surf", "1.0", "Counter-Strike Nexon: Revived")
	one_side()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	register_forward(FM_CmdStart, "command")
	g_air = get_cvar_num("sv_airaccelerate")
	set_task(0.5, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	set_cvar_num("sv_airaccelerate", g_air > 0 && g_air < 100 ? g_air : 10)
	forget_all()
}

public spawned(id)
{
	if (!is_user_alive(id))
		return
	rules(id, "Surf", "On a ramp, let go of forward and hold the side key towards it. Turn with the mouse, never brake.")
	g_still[id] = g_offUntil[id] = 0.0
}

public hurt(id, by, who, Float:damage, bits)
	return bits & DMG_FALL ? HAM_SUPERCEDE : HAM_IGNORED

Float:speed_of(id)
{
	new Float:v[3]
	pev(id, pev_velocity, v)
	return floatsqroot(v[0] * v[0] + v[1] * v[1])
}

public watch()
{
	if (get_cvar_num("sv_airaccelerate") != 100) // (the room's settings write it again)
		set_cvar_num("sv_airaccelerate", 100)
	FOR_ALIVE(id)
	{
		if (is_user_bot(id))
			continue
		new Float:v = speed_of(id)
		g_top[id] = floatmax(g_top[id], v)
		if (reading_rules(id))
			continue
		set_hudmessage(120, 220, 255, -1.0, 0.86, 0, 0.0, 0.7, 0.0, 0.1, TEXT_LEFT)
		show_hudmessage(id, "%d^nBest: %d", floatround(v), floatround(g_top[id]))
	}
}

// ---- the AI players' surfing

bool:rideable(tr, Float:n[3])
{
	new Float:part
	get_tr2(tr, TR_flFraction, part)
	if (part >= 1.0)
		return false
	get_tr2(tr, TR_vecPlaneNormal, n)
	return n[2] > RAMP_LEAST && n[2] < RAMP_MOST
}

// the ramp that touches them
bool:ramp_by(id, const Float:at[3], Float:n[3])
{
	static const Float:DIRS[][3] = { { 0.0, 0.0, -1.0 }, { 1.0, 0.0, -0.5 }, { -1.0, 0.0, -0.5 }, { 0.0, 1.0, -0.5 }, { 0.0, -1.0, -0.5 },
		{ 0.7, 0.7, -0.5 }, { 0.7, -0.7, -0.5 }, { -0.7, 0.7, -0.5 }, { -0.7, -0.7, -0.5 } }
	new Float:to[3], Float:m[3], Float:part, Float:best = 2.0, hull = pev(id, pev_flags) & FL_DUCKING ? HULL_HEAD : HULL_HUMAN
	for (new i = 0; i < sizeof DIRS; i++)
	{
		for (new k = 0; k < 3; k++)
			to[k] = at[k] + DIRS[i][k] * 20.0
		engfunc(EngFunc_TraceHull, at, to, IGNORE_MONSTERS, hull, id, 0)
		if (get_tr2(0, TR_StartSolid) || !rideable(0, m))
			continue
		get_tr2(0, TR_flFraction, part)
		if (part < best)
			best = part, n = m
	}
	return best < 2.0
}

// how high the ramp is a bit further along: down it goes faster. A lot: it doesn't go on that way
Float:height_along(id, const Float:at[3], Float:x, Float:y)
{
	new Float:a[3], Float:b[3], Float:n[3]
	a[0] = b[0] = at[0] + x * 256.0
	a[1] = b[1] = at[1] + y * 256.0
	a[2] = at[2] + 300.0
	b[2] = at[2] - 600.0
	engfunc(EngFunc_TraceLine, a, b, IGNORE_MONSTERS, id, 0)
	if (!rideable(0, n))
		return 99999.0
	get_tr2(0, TR_vecEndPos, b)
	return b[2]
}

// off a platform: the nearest side with a ramp below. The way to walk, or false
bool:way_off(id, const Float:at[3], &Float:yaw)
{
	new Float:to[3], Float:down[3], Float:n[3], Float:part, Float:best = 1.0e9
	for (new i = 0; i < 16; i++)
	{
		new Float:x = floatcos(i * 22.5, degrees), Float:y = floatsin(i * 22.5, degrees)
		for (new Float:d = 50.0; d <= 600.0 && d < best; d += 50.0)
		{
			to[0] = at[0] + x * d
			to[1] = at[1] + y * d
			to[2] = at[2]
			engfunc(EngFunc_TraceHull, at, to, IGNORE_MONSTERS, HULL_HUMAN, id, 0)
			get_tr2(0, TR_flFraction, part)
			if (part < 1.0)
				break
			down = to
			down[2] -= 2000.0
			engfunc(EngFunc_TraceHull, to, down, IGNORE_MONSTERS, HULL_HUMAN, id, 0)
			get_tr2(0, TR_flFraction, part)
			if (rideable(0, n))
			{
				best = d
				// (a bit along it, not straight down)
				new Float:flat = floatmax(0.01, floatsqroot(n[0] * n[0] + n[1] * n[1])), Float:rx = -n[1] / flat, Float:ry = n[0] / flat
				get_tr2(0, TR_vecEndPos, down)
				if (height_along(id, down, -rx, -ry) < height_along(id, down, rx, ry))
					rx = -rx, ry = -ry
				yaw = floatatan2(y * 0.45 + ry * 0.9, x * 0.45 + rx * 0.9, degrees)
				break
			}
			if (part * 2000.0 > 40.0)
				break
		}
	}
	return best < 1.0e9
}

steer(id, uc, Float:yaw, Float:ahead, Float:side)
{
	new Float:view[3]
	view[1] = yaw
	set_uc(uc, UC_ViewAngles, view)
	set_uc(uc, UC_ForwardMove, ahead)
	set_uc(uc, UC_SideMove, side)
	set_uc(uc, UC_UpMove, 0.0)
	set_uc(uc, UC_Buttons, get_uc(uc, UC_Buttons) & ~(IN_FORWARD | IN_BACK | IN_JUMP | IN_DUCK | IN_MOVELEFT | IN_MOVERIGHT))
	set_pev(id, pev_v_angle, view)
	set_pev(id, pev_angles, view)
}

public command(id, uc)
{
	if (!is_user_alive(id) || !is_user_bot(id))
		return FMRES_IGNORED
	new Float:at[3], Float:v[3], Float:n[3], Float:now = get_gametime(), bool:ground = (pev(id, pev_flags) & FL_ONGROUND) != 0
	pev(id, pev_origin, at)
	pev(id, pev_velocity, v)
	new Float:speed = floatsqroot(v[0] * v[0] + v[1] * v[1])
	if (!ground && ramp_by(id, at, n))
	{
		new Float:flat = floatsqroot(n[0] * n[0] + n[1] * n[1])
		if (flat < 0.01)
			return FMRES_IGNORED
		new Float:nx = n[0] / flat, Float:ny = n[1] / flat, Float:rx = -ny, Float:ry = nx, Float:along = v[0] * rx + v[1] * ry
		if (floatabs(along) < 150.0)
			along = height_along(id, at, -rx, -ry) - height_along(id, at, rx, ry)
		if (along < 0.0)
			rx = -rx, ry = -ry
		// along the ramp, 20 degrees towards its outside: the fall becomes speed. And the key into it
		new Float:yaw = floatatan2(ry, rx, degrees), Float:turn = floatatan2(ny, nx, degrees) - yaw
		while (turn > 180.0) turn -= 360.0
		while (turn < -180.0) turn += 360.0
		yaw += floatclamp(turn, -20.0, 20.0)
		steer(id, uc, yaw, 0.0, floatsin(yaw, degrees) * -nx + floatcos(yaw, degrees) * ny > 0.0 ? 400.0 : -400.0)
		return FMRES_HANDLED
	}
	if (ground)
	{
		if (now < g_offUntil[id])
		{
			steer(id, uc, g_offYaw[id], 250.0, 0.0)
			return FMRES_HANDLED
		}
		if (speed > 60.0 || !g_still[id])
			g_still[id] = now + random_float(0.0, 1.0)
		else if (now - g_still[id] > 1.5)
		{
			g_still[id] = now + 4.0 + random_float(0.0, 3.0)
			if (way_off(id, at, g_offYaw[id]))
				g_offUntil[id] = now + 3.0, g_still[id] = 0.0
		}
		return FMRES_IGNORED
	}
	g_offUntil[id] = 0.0
	g_still[id] = 0.0
	if (speed > 300.0) // through the air: nothing that brakes
	{
		steer(id, uc, floatatan2(v[1], v[0], degrees), 0.0, 0.0)
		return FMRES_HANDLED
	}
	return FMRES_IGNORED
}
