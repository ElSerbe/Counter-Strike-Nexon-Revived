// What the modes with a way to go share: Climb, Race, Deathrun (Counter-Strike Nexon: Revived, GPL 3 or later).
// A map's way is in configs/courses/<map>.txt, a point a line: "x y z reach". The first is the start and the last the finish.
// "wait 22" is how many seconds the map takes to put everybody on the starting line (Race's countdown).
// The climbing maps say it themselves, with the buttons of their clock.
#if defined _csnz_course_included
	#endinput
#endif
#define _csnz_course_included

#include <nvault>

const MAX_POINTS = 48
new Float:g_way[MAX_POINTS][3], Float:g_reach[MAX_POINTS], g_points_num, g_course_wait
new g_records = INVALID_HANDLE, g_mapname[64]

stock read_course()
{
	get_mapname(g_mapname, charsmax(g_mapname))
	strtolower(g_mapname)
	g_records = nvault_open("csnz_times")
	new path[160], line[96], x[12], y[12], z[12], r[12]
	get_configsdir_of(path, charsmax(path))
	format(path, charsmax(path), "%s/courses/%s.txt", path, g_mapname)
	new f = fopen(path, "rt")
	if (!f)
		return 0
	while (g_points_num < MAX_POINTS && fgets(f, line, charsmax(line)))
	{
		trim(line)
		if (equali(line, "wait ", 5))
			g_course_wait = str_to_num(line[5])
		if (!line[0] || line[0] == ';' || parse(line, x, charsmax(x), y, charsmax(y), z, charsmax(z), r, charsmax(r)) < 3)
			continue
		g_way[g_points_num][0] = str_to_float(x)
		g_way[g_points_num][1] = str_to_float(y)
		g_way[g_points_num][2] = str_to_float(z)
		g_reach[g_points_num] = floatmax(40.0, str_to_float(r))
		g_points_num++
	}
	fclose(f)
	return g_points_num
}

stock get_configsdir_of(path[], len)
	get_localinfo("amxx_configsdir", path, len)

stock close_course()
	if (g_records != INVALID_HANDLE)
		nvault_close(g_records)

stock bool:at_point(id, which)
{
	new Float:me[3]
	pev(id, pev_origin, me)
	return floatabs(me[2] - g_way[which][2]) < g_reach[which] + 60.0 &&
		floatsqroot((me[0] - g_way[which][0]) * (me[0] - g_way[which][0]) + (me[1] - g_way[which][1]) * (me[1] - g_way[which][1])) < g_reach[which]
}

stock time_text(Float:t, text[], len)
	formatex(text, len, "%02d:%05.2f", floatround(t, floatround_floor) / 60, t - float(floatround(t, floatround_floor) / 60 * 60))

// ---- the best times, by map and mode. 0.0: none yet
stock Float:record_of(const kind[], const who[] = "")
{
	new key[128], value[16], when
	formatex(key, charsmax(key), "%s %s %s", kind, g_mapname, who)
	return g_records != INVALID_HANDLE && nvault_lookup(g_records, key, value, charsmax(value), when) ? str_to_float(value) : 0.0
}

// whether it's the best of the map (or of that player)
stock bool:keep_record(Float:t, const kind[], const who[] = "")
{
	new Float:best = record_of(kind, who)
	if (g_records == INVALID_HANDLE || best > 0.0 && best <= t)
		return false
	new key[128], value[16]
	formatex(key, charsmax(key), "%s %s %s", kind, g_mapname, who)
	formatex(value, charsmax(value), "%.2f", t)
	nvault_set(g_records, key, value)
	return true
}

// ---- the buttons of a climbing map's clock. 1: it starts it, 2: it stops it
stock clock_button(e)
{
	static const STARTS[][] = { "counter_start", "clockstart", "but_start", "multi_start", "timer_start", "start_timer", "gogogo" }
	static const STOPS[][] = { "counter_off", "counter_stop", "clockstop", "but_stop", "multi_stop", "timer_stop", "stop_counter", "counter_end" }
	new name[48]
	for (new k = 0; k < 2; k++)
	{
		pev(e, k ? pev_targetname : pev_target, name, charsmax(name))
		if (!name[0])
			continue
		for (new i = 0; i < sizeof STARTS; i++)
			if (containi(name, STARTS[i]) >= 0)
				return 1
		for (new i = 0; i < sizeof STOPS; i++)
			if (containi(name, STOPS[i]) >= 0)
				return 2
	}
	return 0
}
