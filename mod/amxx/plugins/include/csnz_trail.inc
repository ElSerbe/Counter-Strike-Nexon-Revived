// A way through the map learnt from the people, for the AI players of the modes where walking isn't enough (Climb): each person's
// steps are kept from the start, without the falls and what was gone back over, and the AI players go the same way after them, each
// at their own pace. What is learnt stays in data/csnz_ways/<map>.txt for the next matches: a run to the end, the fastest there is,
// or, while nobody has got there, as far as somebody has.
// (Counter-Strike Nexon: Revived, GPL 3 or later)
//
// Climb's AI players are carried along the way. With TRAIL_ON_FOOT defined before the include (Deathrun) they run and jump along it by
// themselves, as a person does, so traps, falls and teleports are for them too: g_foot[id] says who does, and the mode is told
// with foot_lost(id, bool:end) when one is at the end of what is known, or can't go on. Only those with g_trailOn[id] teach.
// A way that comes with the mod is in configs/ways/<map>.txt, until somebody of this PC goes further.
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

#if defined TRAIL_ON_FOOT
new bool:g_trailOn[33], bool:g_foot[33], Float:g_footAt[33], Float:g_footJump[33], g_footTries[33]
new Float:g_footLand[33][2], Float:g_footFrom[33], bool:g_footOver[33] // where that jump is to come down, from what height
new g_footHole[33], Float:g_footLook[33], Float:g_footWait[33] // what the floor ahead asks for: 0 nothing, 1 a jump now, 2 to wait
const Float:TRAIL_REACH = 168.0 // how wide a hole somebody running jumps over
new g_footGate[33], bool:g_footNear[33] // the shut door they wait for, and whether they are too close to it
const Float:TRAIL_WAITS = 9.0   // seconds they wait for a floor that has gone
#endif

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
	if (!f)
	{
		new ours[160]
		get_localinfo("amxx_configsdir", ours, charsmax(ours))
		format(ours, charsmax(ours), "%s/ways/%s.txt", ours, g_mapname)
		f = fopen(ours, "rt")
	}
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
	fprintf(f, "; the way through %s that the AI players follow, learnt from a player: x y z yaw how, ten a second^n%s", g_mapname, g_way_whole ? "whole^n" : "")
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
#if !defined TRAIL_ON_FOOT // (on foot, a teleport to somewhere new is part of the way)
	trail_new(id)
#endif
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
#if defined TRAIL_ON_FOOT
			i = max(0, foot_nearest(at, 0))
			g_walk[o] = float(i)
#else
			if (i < n)
				ArrayGetArray(g_way_known, i, s)
			if (i >= n || step_from(s, at) > 120.0 * 120.0)
				trail_start(o)
			else
				trail_stop_at(o)
#endif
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
#if defined TRAIL_ON_FOOT
	if (is_user_bot(id) || !g_trailOn[id])
		return FMRES_IGNORED
#else
	if (is_user_bot(id))
		return trail_walk(id)
#endif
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

#if defined TRAIL_ON_FOOT
stock foot_start(id)
{
	g_foot[id] = trail_known()
	g_walk[id] = 0.0
	g_footAt[id] = get_gametime()
	g_footTries[id] = 0
	g_footHole[id] = 0
	g_footWait[id] = 0.0
}

stock Float:flat_from(const s[STEP], const Float:at[3])
	return floatsqroot((Float:s[S_X] - at[0]) * (Float:s[S_X] - at[0]) + (Float:s[S_Y] - at[1]) * (Float:s[S_Y] - at[1]))

// the map took them from one step to the next (a teleport)
stock bool:foot_taken(i)
{
	new a[STEP], b[STEP], Float:at[3]
	if (i < 0 || i + 1 >= g_way_len)
		return false
	ArrayGetArray(g_way_known, i, a)
	ArrayGetArray(g_way_known, i + 1, b)
	at[0] = Float:b[S_X], at[1] = Float:b[S_Y], at[2] = Float:b[S_Z]
	return flat_from(a, at) > 200.0
}

// the step of the way nearest to somebody who isn't on it any more, from one on
stock foot_nearest(const Float:at[3], from)
{
	new s[STEP], best = -1, Float:value = 160.0 * 160.0, Float:v
	for (new i = max(0, from); i < g_way_len; i++)
	{
		ArrayGetArray(g_way_known, i, s)
		v = step_from(s, at)
		if (v < value)
			value = v, best = i
	}
	return best
}

// Is the floor still there? A trap opens it under whoever is first, and for the ones behind there's a hole now where the person who
// taught the way had walked: a narrow one is jumped from its edge, and before a wide one they wait until it's back.
foot_look(id, const Float:at[3], from)
{
	if (from + 1 >= g_way_len)
		return 0
	new s[STEP], Float:a[3], Float:last[2], Float:gone, Float:first = -1.0
	last[0] = at[0], last[1] = at[1]
	ArrayGetArray(g_way_known, from + 1, s)
	new Float:x = Float:s[S_X] - at[0], Float:y = Float:s[S_Y] - at[1]
	if (foot_gate(id, at, x, y))
		return 3
	for (new j = max(1, from - 2); j < g_way_len; j++)
	{
		ArrayGetArray(g_way_known, j, s)
		if (j <= from && (Float:s[S_X] - at[0]) * x + (Float:s[S_Y] - at[1]) * y <= 0.0)
			continue // (behind already)
		if ((s[S_HOW] & 4) || foot_taken(j - 1))
			break
		new Float:dx = Float:s[S_X] - last[0], Float:dy = Float:s[S_Y] - last[1], Float:long = floatsqroot(dx * dx + dy * dy)
		if (long < 1.0)
			continue
		new parts = max(1, floatround(long / 10.0, floatround_ceil))
		for (new k = 1; k <= parts; k++)
		{
			a[0] = last[0] + dx * k / parts
			a[1] = last[1] + dy * k / parts
			a[2] = Float:s[S_Z]
			gone += long / parts
			if (gone > (first < 0.0 ? 90.0 : first + TRAIL_REACH + 12.0))
				return first >= 0.0 ? 2 : 0
			new bool:floor = foot_floor(id, a, (s[S_HOW] & 1) != 0)
			if (!floor && first < 0.0)
			{
				first = gone
				a[0] -= dx / parts * 0.5
				a[1] -= dy / parts * 0.5
				if (!foot_floor(id, a, (s[S_HOW] & 1) != 0))
					first -= long / parts * 0.5
			}
			else if (floor && first >= 0.0)
			{
				g_footLand[id][0] = a[0] + dx / long * 18.0
				g_footLand[id][1] = a[1] + dy / long * 18.0
				return first < 12.0 ? 1 : 0
			}
		}
		last[0] = Float:s[S_X], last[1] = Float:s[S_Y]
	}
	return 0
}

// A door shut across the way: they stop a step before it. (Pushed against it they'd touch it as it moves, and it goes back each time)
bool:foot_gate(id, const Float:at[3], Float:x, Float:y)
{
	new Float:long = floatsqroot(x * x + y * y), Float:a[3], Float:b[3], Float:part, kind[24], tr
	if (long < 1.0)
		return false
	a[0] = at[0], a[1] = at[1], a[2] = at[2] + 2.0
	b[0] = at[0] + x / long * 64.0, b[1] = at[1] + y / long * 64.0, b[2] = a[2]
	tr = create_tr2()
	engfunc(EngFunc_TraceHull, a, b, IGNORE_MONSTERS, HULL_HUMAN, id, tr)
	new what = get_tr2(tr, TR_pHit)
	get_tr2(tr, TR_flFraction, part)
	free_tr2(tr)
	if (part >= 1.0 || what <= MaxClients || !pev_valid(what))
		return false
	pev(what, pev_classname, kind, charsmax(kind))
	if (!equal(kind, "func_door", 9))
		return false
	g_footGate[id] = what
	g_footNear[id] = part * 64.0 < 24.0
	return true
}

stock bool:foot_floor(id, const Float:at[3], bool:low = false)
{
	new Float:a[3], Float:b[3], Float:part, tr = create_tr2()
	a[0] = b[0] = at[0]
	a[1] = b[1] = at[1]
	a[2] = at[2] + 1.0
	b[2] = at[2] - 79.0 // (a jump is 45 over its floor)
	engfunc(EngFunc_TraceHull, a, b, IGNORE_MONSTERS, low ? HULL_HEAD : HULL_HUMAN, id, tr)
	get_tr2(tr, TR_flFraction, part)
	new bool:floor = part < 1.0 || get_tr2(tr, TR_StartSolid)
	free_tr2(tr)
	return floor
}

// Over a hole, on the way to a landing: would they fly past it, to where there's no floor either?
bool:foot_long(id, const Float:at[3], const Float:fly[3])
{
	new Float:x = g_footLand[id][0] - at[0], Float:y = g_footLand[id][1] - at[1], Float:fast = floatsqroot(fly[0] * fly[0] + fly[1] * fly[1])
	if (fast < 60.0)
		return false
	new Float:high = floatmax(0.0, at[2] - g_footFrom[id]), Float:left = (fly[2] + floatsqroot(floatmax(0.0, fly[2] * fly[2] + 1600.0 * high))) / 800.0
	new Float:ahead = (x * fly[0] + y * fly[1]) / fast
	if (fast * left < ahead + 18.0)
		return false
	new Float:there[3]
	there[0] = at[0] + fly[0] * left
	there[1] = at[1] + fly[1] * left
	there[2] = g_footFrom[id]
	return !foot_floor(id, there)
}

public trail_command(id, uc)
{
	if (!g_foot[id] || !is_user_alive(id) || !is_user_bot(id))
		return FMRES_IGNORED
	new Float:now = get_gametime(), Float:at[3], s[STEP], b[STEP], i = floatround(g_walk[id]), best = i, bool:ground = (pev(id, pev_flags) & FL_ONGROUND) != 0
	pev(id, pev_origin, at)
	for (new j = i; j < min(g_way_len, i + 14); j++)
	{
		ArrayGetArray(g_way_known, j, s)
		if (foot_taken(j - 1) && j > i)
		{
			if (flat_from(s, at) > 150.0)
				break
			best = j
		}
		else if (flat_from(s, at) < 44.0 && (floatabs(Float:s[S_Z] - at[2]) < 50.0 || (!(s[S_HOW] & 2) && at[2] < Float:s[S_Z])))
			best = j
	}
	if (best > i)
	{
		g_walk[id] = float(best)
		g_footAt[id] = now
		g_footTries[id] = 0
	}
	else if (now > g_footAt[id] + 2.5) // (off the way, or against something)
	{
		g_footAt[id] = now
		best = foot_nearest(at, g_footTries[id] < 2 ? i - 40 : 0)
		if (++g_footTries[id] > 4 || best < 0)
		{
			g_foot[id] = false
			foot_lost(id, false)
			return FMRES_IGNORED
		}
		g_walk[id] = float(best)
		g_footJump[id] = now
	}
	if (best >= g_way_len - 2)
	{
		g_foot[id] = false
		foot_lost(id, true)
		return FMRES_IGNORED
	}
	// where to: some way ahead, and through what takes them somewhere else
	new next = best, Float:to[3], Float:view[3], bool:up, bool:leap
	do
		ArrayGetArray(g_way_known, ++next, s)
	while (next + 1 < g_way_len && !foot_taken(next) && flat_from(s, at) < 64.0)
	if (foot_taken(best))
		next = best, ArrayGetArray(g_way_known, best, s)
	to[0] = Float:s[S_X], to[1] = Float:s[S_Y], to[2] = Float:s[S_Z]
	if (foot_taken(next) && next > 0 && flat_from(s, at) < 48.0)
	{
		ArrayGetArray(g_way_known, next - 1, b)
		to[0] += (Float:s[S_X] - Float:b[S_X]) * 6.0
		to[1] += (Float:s[S_Y] - Float:b[S_Y]) * 6.0
	}
	for (new j = best; j < best + 3 && j + 1 < g_way_len; j++) // (the person went up through the air from here)
	{
		ArrayGetArray(g_way_known, j, s)
		ArrayGetArray(g_way_known, j + 1, b)
		up = up || (!(b[S_HOW] & 6) && Float:b[S_Z] > Float:s[S_Z] + 4.0 && !foot_taken(j))
	}
	// they jump from where the person did: a step earlier and the far side is out of reach
	for (new j = max(1, best - 4); j < best + 4 && j + 1 < g_way_len && ground && !leap; j++)
	{
		ArrayGetArray(g_way_known, j, s)
		ArrayGetArray(g_way_known, j + 1, b)
		if (!(s[S_HOW] & 2) || (b[S_HOW] & 6) || Float:b[S_Z] < Float:s[S_Z] + 4.0 || foot_taken(j) || floatabs(Float:s[S_Z] - at[2]) > 40.0)
			continue
		new Float:x = Float:b[S_X] - Float:s[S_X], Float:y = Float:b[S_Y] - Float:s[S_Y], Float:long = floatsqroot(x * x + y * y), Float:past
		past = long > 4.0 ? ((at[0] - Float:s[S_X]) * x + (at[1] - Float:s[S_Y]) * y) / long : -flat_from(s, at) + 24.0
		leap = past > -12.0 && past < 60.0 && flat_from(s, at) < 70.0
	}
	if (!ground)
		g_footHole[id] = 0
	else if (now >= g_footLook[id] || g_footLook[id] > now + 1.0)
	{
		if (now >= g_footJump[id])
			g_footOver[id] = false
		g_footLook[id] = now + 0.03
		g_footHole[id] = foot_look(id, at, best)
		if (g_footHole[id] < 2)
			g_footWait[id] = 0.0
		else if (!g_footWait[id])
			g_footWait[id] = now
	}
	new bool:gate = g_footHole[id] == 3, bool:waits = gate || (g_footHole[id] == 2 && now < g_footWait[id] + TRAIL_WAITS)
#if defined TRAIL_GATES
	if (gate && now > g_footWait[id] + 15.0)
	{
		g_footWait[id] = now
		foot_shut(g_footGate[id])
	}
#endif
	if (waits)
		g_footAt[id] = now
	leap = leap || g_footHole[id] == 1
	ArrayGetArray(g_way_known, best, s)
	new buttons = waits ? (gate && g_footNear[id] ? IN_BACK : 0) : IN_FORWARD
	if ((s[S_HOW] & 1) || (!ground && up))
		buttons |= IN_DUCK
	if (ground && !waits && now >= g_footJump[id] && (leap || g_footTries[id]))
	{
		buttons |= IN_JUMP
		g_footJump[id] = now + 0.25
		g_footOver[id] = g_footHole[id] == 1
		g_footFrom[id] = at[2]
	}
	view[1] = floatatan2(to[1] - at[1], to[0] - at[0], degrees)
	// In the air running ahead does nothing for somebody at full speed: they'd go on the way they jumped, past a landing that is to
	// a side. The person turned there, by moving to that side and looking along the flight, and so do they.
	new Float:fly[3], Float:side = 0.0, bool:brake
	pev(id, pev_velocity, fly)
	if (!ground && !(s[S_HOW] & 4) && fly[0] * fly[0] + fly[1] * fly[1] > 120.0 * 120.0)
	{
		new Float:along = floatatan2(fly[1], fly[0], degrees), Float:off = view[1] - along
		while (off > 180.0) off -= 360.0
		while (off < -180.0) off += 360.0
		if (floatabs(off) > 3.0)
		{
			view[1] = along
			side = off > 0.0 ? -400.0 : 400.0
			buttons = (buttons & ~IN_FORWARD) | (off > 0.0 ? IN_MOVELEFT : IN_MOVERIGHT)
		}
		if (g_footOver[id] && foot_long(id, at, fly))
		{
			brake = true
			view[1] = along
			side = 0.0
			buttons = (buttons & ~(IN_FORWARD | IN_MOVELEFT | IN_MOVERIGHT)) | IN_BACK
		}
	}
	view[0] = (s[S_HOW] & 4) ? (to[2] >= at[2] ? -60.0 : 60.0) : 0.0
	set_uc(uc, UC_ViewAngles, view)
	set_uc(uc, UC_Buttons, buttons)
	set_uc(uc, UC_ForwardMove, brake ? -70.0 : gate && g_footNear[id] ? -150.0 : side != 0.0 || waits ? 0.0 : flat_from(s, at) < 1.0 && s[S_HOW] & 4 ? 200.0 : 400.0)
	set_uc(uc, UC_SideMove, side)
	set_uc(uc, UC_UpMove, 0.0)
	set_uc(uc, UC_Impulse, 0)
	set_pev(id, pev_v_angle, view)
	view[0] = 0.0
	set_pev(id, pev_angles, view)
	return FMRES_HANDLED
}
#else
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
#endif
