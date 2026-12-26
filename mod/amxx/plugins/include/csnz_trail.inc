// A way through the map learnt from the people, for the AI players of the modes where walking isn't enough (Climb): each person's
// steps are kept from the start, without the falls and what was gone back over, and the AI players go the same way after them, each
// at their own pace. What is learnt stays in data/csnz_ways/<map>.txt for the next matches: a run to the end, the fastest there is,
// or, while nobody has got there, as far as somebody has.
// (Counter-Strike Nexon: Revived, GPL 3 or later)
//
// The mode calls trail_begin() in plugin_init (after read_course) and trail_end() in plugin_end, and tells it:
//   trail_new(id)        that person starts again from the beginning
//   trail_back(id)       that person has just been put somewhere they had been before
//   trail_done(id)       and has got to the end
// and it asks the mode, when an AI player gets to the end of a whole way: trail_there(id, Float:seconds)
#if defined _csnz_trail_included
	#endinput
#endif
#define _csnz_trail_included

#include <cellarray>

const Float:TRAIL_STEP = 0.1       // seconds between two steps
const TRAIL_MOST = 9000            // a quarter of an hour
enum _:STEP { Float:S_X, Float:S_Y, Float:S_Z, S_YAW, S_HOW } // S_HOW: 1 crouching, 2 on the ground, 4 on a ladder
new Array:g_trail[33], g_steps[33], Float:g_stepAt[33], g_loopAt[33]
new Array:g_way_known = Invalid_Array, g_way_len, bool:g_way_whole, bool:g_way_new, g_way_path[160]
new Float:g_walk[33], Float:g_walkPace[33], Float:g_walkRest[33], Float:g_walkAt[33], g_walkEnd[33], g_walkRests[33]

stock trail_begin()
{
	for (new i = 0; i < sizeof g_trail; i++)
		g_trail[i] = Invalid_Array
	g_way_known = ArrayCreate(STEP)
	get_localinfo("amxx_datadir", g_way_path, charsmax(g_way_path))
	add(g_way_path, charsmax(g_way_path), "/csnz_ways")
	if (!dir_exists(g_way_path))
		mkdir(g_way_path)
	format(g_way_path, charsmax(g_way_path), "%s/%s.txt", g_way_path, g_mapname)
	new f = fopen(g_way_path, "rt")
	if (f)
	{
		new line[80], x[12], y[12], z[12], yaw[8], how[8], s[STEP]
		while (g_way_len < TRAIL_MOST && fgets(f, line, charsmax(line)))
		{
			trim(line)
			if (equal(line, "whole"))
				g_way_whole = true
			if (!line[0] || line[0] == ';' || parse(line, x, charsmax(x), y, charsmax(y), z, charsmax(z), yaw, charsmax(yaw), how, charsmax(how)) < 5)
				continue
			s[S_X] = _:str_to_float(x)
			s[S_Y] = _:str_to_float(y)
			s[S_Z] = _:str_to_float(z)
			s[S_YAW] = str_to_num(yaw)
			s[S_HOW] = str_to_num(how)
			ArrayPushArray(g_way_known, s)
			g_way_len++
		}
		fclose(f)
		server_print("[%s] a way of %d steps is known%s", g_mapname, g_way_len, g_way_whole ? ", to the end" : "")
	}
	register_forward(FM_PlayerPostThink, "trail_step")
	register_forward(FM_CmdStart, "trail_command")
}

stock trail_end()
{
	if (!g_way_new || g_way_len < 20)
		return
	new f = fopen(g_way_path, "wt"), s[STEP]
	if (!f)
		return
	fprintf(f, "; the way through %s that the AI players of Climb follow, learnt from a player: x y z yaw how, ten a second^n%s", g_mapname, g_way_whole ? "whole^n" : "")
	for (new i = 0; i < g_way_len; i++)
	{
		ArrayGetArray(g_way_known, i, s)
		fprintf(f, "%.1f %.1f %.1f %d %d^n", s[S_X], s[S_Y], s[S_Z], s[S_YAW], s[S_HOW])
	}
	fclose(f)
	g_way_new = false
}

stock bool:trail_known()
	return g_way_len > 20

stock trail_new(id)
{
	g_steps[id] = g_loopAt[id] = 0
	g_stepAt[id] = 0.0
}

stock Float:step_from(const s[STEP], const Float:at[3])
{
	new Float:x = Float:s[S_X] - at[0], Float:y = Float:s[S_Y] - at[1], Float:z = Float:s[S_Z] - at[2]
	return x * x + y * y + z * z
}

// back where they had been: what came after it isn't part of the way
stock trail_back(id)
{
	if (g_trail[id] == Invalid_Array)
		return
	new Float:at[3], s[STEP]
	pev(id, pev_origin, at)
	for (new i = g_steps[id] - 1; i >= 0; i--)
	{
		ArrayGetArray(g_trail[id], i, s)
		if (step_from(s, at) < 48.0 * 48.0)
		{
			g_steps[id] = i + 1
			return
		}
	}
	trail_new(id)
}

stock trail_done(id)
{
	new n = g_steps[id]
	if (n > 20 && (!g_way_whole || n < g_way_len))
		trail_learn(id, true)
}

stock trail_learn(id, bool:whole)
{
	new s[STEP], n = g_steps[id]
	ArrayClear(g_way_known)
	for (new i = 0; i < n; i++)
	{
		ArrayGetArray(g_trail[id], i, s)
		ArrayPushArray(g_way_known, s)
	}
	g_way_len = n
	g_way_whole = whole
	g_way_new = true
	for (new o = 1; o <= MaxClients; o++) // (who was on a different way starts again)
		if (is_user_connected(o) && is_user_bot(o) && g_walk[o] > 0.0)
		{
			new Float:at[3], i = floatround(g_walk[o], floatround_floor)
			pev(o, pev_origin, at)
			if (i < n)
				ArrayGetArray(g_way_known, i, s)
			if (i >= n || step_from(s, at) > 120.0 * 120.0)
				trail_start(o)
			else
				trail_stop_at(o)
		}
	if (whole)
		trail_end()
}

// is this somewhere the known way doesn't get to? And have they gone past its end, or by another way that is much longer?
stock bool:trail_further(id, n)
{
	new Float:at[3], s[STEP]
	if (g_way_len && n < g_way_len * 3 / 2)
	{
		ArrayGetArray(g_way_known, g_way_len - 1, s)
		at[0] = Float:s[S_X], at[1] = Float:s[S_Y], at[2] = Float:s[S_Z]
		new i = 0
		while (i < n)
		{
			ArrayGetArray(g_trail[id], i, s)
			if (step_from(s, at) < 150.0 * 150.0)
				break
			i += 3
		}
		if (i >= n)
			return false
	}
	pev(id, pev_origin, at)
	for (new i = 0; i < g_way_len; i += 3)
	{
		ArrayGetArray(g_way_known, i, s)
		if (step_from(s, at) < 150.0 * 150.0)
			return false
	}
	return true
}

public trail_step(id)
{
	if (!is_user_alive(id))
		return FMRES_IGNORED
	if (is_user_bot(id))
		return trail_walk(id)
	new Float:now = get_gametime()
	if (now < g_stepAt[id] && g_stepAt[id] < now + 1.0)
		return FMRES_IGNORED
	g_stepAt[id] = now + TRAIL_STEP
	if (g_trail[id] == Invalid_Array)
		g_trail[id] = ArrayCreate(STEP, 256)
	new Float:at[3], Float:view[3], s[STEP], last[STEP], flags = pev(id, pev_flags), n = g_steps[id]
	pev(id, pev_origin, at)
	pev(id, pev_v_angle, view)
	s[S_X] = _:at[0]
	s[S_Y] = _:at[1]
	s[S_Z] = _:at[2]
	s[S_YAW] = floatround(view[1])
	s[S_HOW] = (flags & FL_DUCKING ? 1 : 0) | (flags & FL_ONGROUND ? 2 : 0) | (pev(id, pev_movetype) == MOVETYPE_FLY ? 4 : 0)
	if (n)
	{
		ArrayGetArray(g_trail[id], n - 1, last)
		if (step_from(last, at) < 1.0 && last[S_HOW] == s[S_HOW])
			return FMRES_IGNORED // (standing: that isn't on the way)
		if (step_from(last, at) > 400.0 * 400.0) // (the map has taken them somewhere)
		{
			trail_back(id)
			n = g_steps[id]
		}
	}
	// on the ground, twice a second: where they had been before, all that is between is a fall and the way up again
	if ((s[S_HOW] & 2) && ++g_loopAt[id] >= 5)
	{
		g_loopAt[id] = 0
		for (new i = 0; i < n - 30; i++)
		{
			ArrayGetArray(g_trail[id], i, last)
			if ((last[S_HOW] & 2) && step_from(last, at) < 24.0 * 24.0)
			{
				n = i
				break
			}
		}
		if (!g_way_whole && n > 20 && trail_further(id, n))
		{
			g_steps[id] = n
			trail_learn(id, false)
		}
	}
	if (n >= TRAIL_MOST)
		return FMRES_IGNORED
	if (n < ArraySize(g_trail[id]))
		ArraySetArray(g_trail[id], n, s)
	else
		ArrayPushArray(g_trail[id], s)
	g_steps[id] = n + 1
	return FMRES_IGNORED
}

// ---- the AI players, on it

stock trail_start(id)
{
	g_walk[id] = 0.0
	g_walkPace[id] = random_float(0.78, 1.0)
	g_walkRest[id] = get_gametime() + random_float(0.5, 14.0)
	g_walkRests[id] = 0
	trail_stop_at(id)
}

// where this one waits when the way isn't whole: not all of them in the same place
stock trail_stop_at(id)
{
	new s[STEP], i = g_way_len - 1
	if (!g_way_whole)
		for (i = max(0, i - (id % 12) * 14); i > 0; i--)
		{
			ArrayGetArray(g_way_known, i, s)
			if (s[S_HOW] & 2)
				break
		}
	g_walkEnd[id] = i
}

public trail_command(id, uc)
{
	if (!is_user_alive(id) || !is_user_bot(id))
		return FMRES_IGNORED
	new how, s[STEP]
	if (g_way_len)
	{
		ArrayGetArray(g_way_known, clamp(floatround(g_walk[id], floatround_floor), 0, g_way_len - 1), s)
		how = s[S_HOW]
	}
	set_uc(uc, UC_Buttons, how & 1 ? IN_DUCK : 0)
	set_uc(uc, UC_ForwardMove, 0.0)
	set_uc(uc, UC_SideMove, 0.0)
	set_uc(uc, UC_UpMove, 0.0)
	set_uc(uc, UC_Impulse, 0)
	return FMRES_HANDLED
}

stock trail_walk(id)
{
	if (g_way_len < 2)
		return FMRES_IGNORED
	new Float:now = get_gametime(), Float:dt = now - g_walkAt[id], a[STEP], b[STEP], Float:at[3], Float:going[3], Float:view[3]
	g_walkAt[id] = now
	if (dt < 0.0 || dt > 0.3)
		dt = 0.0
	if (now < g_walkRest[id])
		dt = 0.0
	new i = floatround(g_walk[id], floatround_floor)
	if (i >= g_walkEnd[id])
	{
		i = g_walkEnd[id]
		g_walk[id] = float(i)
		if (dt > 0.0 && g_way_whole)
		{
			trail_there(id, float(g_way_len) * TRAIL_STEP / g_walkPace[id])
			trail_start(id)
			return FMRES_IGNORED
		}
		dt = 0.0
	}
	new next = min(i + 1, g_way_len - 1)
	ArrayGetArray(g_way_known, i, a)
	ArrayGetArray(g_way_known, next, b)
	new Float:part = g_walk[id] - float(i), Float:turn = float(b[S_YAW] - a[S_YAW])
	for (new k = 0; k < 3; k++)
	{
		at[k] = Float:a[S_X + k] + (Float:b[S_X + k] - Float:a[S_X + k]) * part
		going[k] = dt > 0.0 ? (Float:b[S_X + k] - Float:a[S_X + k]) / TRAIL_STEP * g_walkPace[id] : 0.0
	}
	while (turn > 180.0) turn -= 360.0
	while (turn < -180.0) turn += 360.0
	view[1] = float(a[S_YAW]) + turn * part
	// a moment to look at the next jump, now and then
	if (dt > 0.0 && (a[S_HOW] & 2) && !(b[S_HOW] & 2) && g_walkRests[id] != i)
	{
		g_walkRests[id] = i
		if (random(3) == 0)
			g_walkRest[id] = now + random_float(0.3, 1.6)
	}
	g_walk[id] += dt / TRAIL_STEP * g_walkPace[id]
	new flags = pev(id, pev_flags) & ~(FL_DUCKING | FL_ONGROUND)
	if (a[S_HOW] & 1)
		flags |= FL_DUCKING
	if (a[S_HOW] & 2)
		flags |= FL_ONGROUND
	set_pev(id, pev_flags, flags)
	set_pev(id, pev_solid, SOLID_NOT) // (nobody is pushed off a ledge by them, and no trap or teleport takes them)
	engfunc(EngFunc_SetOrigin, id, at)
	set_pev(id, pev_velocity, going)
	set_pev(id, pev_angles, view)
	set_pev(id, pev_v_angle, view)
	return FMRES_HANDLED
}
