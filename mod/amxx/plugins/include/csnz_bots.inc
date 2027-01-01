// The AI players, one by one, in the modes of the "Other" section (Counter-Strike Nexon: Revived, GPL 3 or later): where each one
// goes, who they leave alone and how they fire. botassist reads all this from variables (its other_goals.inl and other_aim.inl).
#if defined _csnz_bots_included
	#endinput
#endif
#define _csnz_bots_included

// for plugin_init: bots_ready() and then bot_goal, bot_free, leave_alone, calm. In plugin_end, bots_forget()
new Float:g_botAt[33][3], Float:g_botReach[33], g_botKind[33], bool:g_botsChanged, g_peace[2]

stock bots_ready()
{
	create_cvar("csnz_goals", "")
	create_cvar("csnz_peace", "")
	set_task(0.3, "bots_tell", 0, "", 0, "b")
}

// kind 0, 1, 2 like set_goal; 3: go there and stay, whatever happens; 4: get away from there, out of the reach
stock bot_goal(id, const Float:at[3], Float:reach, kind)
{
	if (g_botReach[id] == reach && g_botKind[id] == kind && get_distance_f(at, g_botAt[id]) < 24.0)
		return
	g_botAt[id] = at
	g_botReach[id] = reach
	g_botKind[id] = kind
	g_botsChanged = true
}

stock bot_free(id)
	if (g_botReach[id] > 0.0)
		g_botReach[id] = 0.0, g_botsChanged = true

// a round that's nearly over: once a side has `most` or fewer left, the other side's AI players go and look for them (each for the nearest,
// and only to the area they are in: from there on they search as they like), and those last ones stay as they were. Once a second.
stock bots_close_in(most, Float:area = 650.0)
{
	new left[3]
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_alive(id) && 1 <= get_user_team(id) <= 2)
			left[get_user_team(id)]++
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || !is_user_bot(id))
			continue
		new team = get_user_team(id), foe, Float:least = 1.0e9, Float:me[3], Float:at[3], Float:there[3]
		if (is_user_alive(id) && 1 <= team <= 2 && 0 < left[3 - team] <= most)
		{
			pev(id, pev_origin, me)
			for (new e = 1; e <= MaxClients; e++)
			{
				if (!is_user_alive(e) || get_user_team(e) != 3 - team)
					continue
				pev(e, pev_origin, at)
				new Float:far_off = get_distance_f(me, at)
				if (far_off < least)
					least = far_off, foe = e, there = at
			}
		}
		// (where they were a while ago: only told again once they've left that area)
		if (!foe)
			bot_free(id)
		else if (g_botReach[id] != area || get_distance_f(there, g_botAt[id]) > area)
			bot_goal(id, there, area, 0)
	}
}

// nobody of the AI attacks them / they attack nobody
stock leave_alone(id, bool:on)
	set_peace(0, id, on)
stock calm(id, bool:on)
	set_peace(1, id, on)
stock set_peace(list, id, bool:on)
{
	new was = g_peace[list]
	if (on)
		g_peace[list] |= 1 << (id - 1)
	else
		g_peace[list] &= ~(1 << (id - 1))
	if (was != g_peace[list])
		g_botsChanged = true
}

public bots_tell()
{
	if (!g_botsChanged)
		return
	g_botsChanged = false
	static text[1400], one[64]
	text[0] = 0
	for (new id = 1; id <= MaxClients; id++)
		if (g_botReach[id] > 0.0)
		{
			formatex(one, charsmax(one), "%d %.0f %.0f %.0f %.0f %d;", id, g_botAt[id][0], g_botAt[id][1], g_botAt[id][2], g_botReach[id], g_botKind[id])
			add(text, charsmax(text), one)
		}
	set_cvar_string("csnz_goals", text)
	formatex(one, charsmax(one), "%u %u", g_peace[0], g_peace[1])
	set_cvar_string("csnz_peace", one)
}

stock bots_forget()
{
	for (new id = 1; id <= MaxClients; id++)
		g_botReach[id] = 0.0
	g_peace[0] = g_peace[1] = 0
	g_botsChanged = true
	if (cvar_exists("csnz_goals"))
		bots_tell()
}

// how they fire, for a mode where the game's own way isn't enough. Words with spaces between:
//   head 0.6        at the head, that part of the times
//   lead 2200 0.35  what the gun throws goes at that speed and falls with that part of the gravity: ahead of who runs
//   sure 900        only when the shot is on the target, and no farther than that (a mode with few rounds)
//   hunt            without rounds, at the nearest one with the knife
stock bots_aim(const how[])
	set_pcvar_string(create_cvar("csnz_aim", ""), how)
