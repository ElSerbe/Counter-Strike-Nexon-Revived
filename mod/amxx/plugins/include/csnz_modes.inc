// What the modes of the "Other" section share (Counter-Strike Nexon: Revived, GPL 3 or later).
// Only the mode that was chosen is loaded: botassist writes configs/plugins-mode.ini.
#if defined _csnz_modes_included
	#endinput
#endif
#define _csnz_modes_included

#include <amxmodx>
#include <fakemeta>
#include <hamsandwich>
#include <cstrike>
#include <fun>

#define FOR_ALIVE(%1) for (new %1 = 1; %1 <= MaxClients; %1++) if (is_user_alive(%1))

stock const GOALS[][] = { "csnz_goal", "csnz_goal_t", "csnz_goal_ct" }

// for plugin_init of a mode that only gives the AI players theirs: they don't buy, and the people do as always
stock bots_unarmed()
	set_pcvar_num(create_cvar("csnz_own_weapons", "0"), 1)

// for plugin_init of a mode that can be played alone or with everybody on one side: without it the game waits for the other team
// ("Waiting for the opposing team to enter..."), and doesn't end the match when its time is over
stock one_side()
	set_pcvar_num(create_cvar("csnz_one_side", "0"), 1)

// for plugin_init of a mode without fights (a race): the AI players attack nobody and nobody of the AI attacks the people
stock nobody_fights()
	set_pcvar_string(create_cvar("csnz_peace", ""), "4294967295 4294967295")

// for plugin_init of a mode that gives everybody their weapons: the AI players don't buy theirs, and for the people the window
// of weapon sets doesn't open and there is no money
stock own_weapons()
{
	set_pcvar_num(create_cvar("csnz_own_weapons", "0"), 1)
	register_message(get_user_msgid("VGUIMenu"), "shop_window")
	register_clcmd("client_buy_open", "shop_asked") // (each player's game opens the window by itself, and says so)
	RegisterHam(Ham_Spawn, "player", "shop_spawn", 1, true)
	set_task(0.5, "no_money", 0, "", 0, "b")
}

new bool:g_held[33] // dead until the mode says so
const COME_IN = 9000
const SHUT = 9100

// somebody dead who has to stay so, twice a second or so (with a hook of Ham_Spawn that says no while they are held): the game has
// several rules for coming back, and for all of them this one is about to die. (With "now" it came back at once)
stock stay_dead(id)
{
	set_ent_data_float(id, "CBasePlayer", "csnz_flDiedAt", get_gametime() + 1.0)
	set_ent_data_float(id, "CBasePlayer", "m_fDeadTime", get_gametime() + 1.0)
}

public shop_asked(id)
{
	shut_shop(SHUT + id)
	if (!is_user_bot(id) && !task_exists(SHUT + id)) // (the dead's opens a little later)
		set_task(0.3, "shut_shop", SHUT + id, "", 0, "a", 5)
	return PLUGIN_HANDLED
}

public shop_spawn(id)
	if (is_user_alive(id) && !is_user_bot(id))
	{
		shut_shop(SHUT + id)
		if (!task_exists(SHUT + id))
			set_task(0.4, "shut_shop", SHUT + id, "", 0, "a", 4)
	}

public shut_shop(task)
{
	new id = task - SHUT
	if (!is_user_connected(id) || is_user_bot(id))
		return
	message_begin(MSG_ONE, get_user_msgid("BuyClose"), _, id)
	message_end()
}

public shop_window(msg, how, id)
{
	if (get_msg_arg_int(1) != 28)
		return PLUGIN_CONTINUE
	if (1 <= id <= MaxClients && !is_user_alive(id) && !task_exists(COME_IN + id)) // (the game waits for them to choose)
		set_task(0.4, "come_in", COME_IN + id)
	return PLUGIN_HANDLED
}

public come_in(task)
{
	new id = task - COME_IN
	if (is_user_connected(id) && !is_user_alive(id) && !g_held[id] && 1 <= get_user_team(id) <= 2)
		ExecuteHamB(Ham_CS_RoundRespawn, id)
}

public no_money()
	FOR_ALIVE(id)
		if (!is_user_bot(id) && cs_get_user_money(id))
			cs_set_user_money(id, 0, 0)

stock forget_all()
{
	if (cvar_exists("csnz_own_weapons"))
		set_cvar_num("csnz_own_weapons", 0)
	if (cvar_exists("csnz_one_side"))
		set_cvar_num("csnz_one_side", 0)
	for (new i = 0; i < sizeof GOALS; i++)
		if (cvar_exists(GOALS[i]))
			set_cvar_string(GOALS[i], "")
	if (cvar_exists("csnz_goals")) // (csnz_bots.inc)
		set_cvar_string("csnz_goals", "")
	if (cvar_exists("csnz_peace"))
		set_cvar_string("csnz_peace", "")
	if (cvar_exists("csnz_zombies")) // (csnz_zombie.inc)
		set_cvar_num("csnz_zombies", 0)
	if (cvar_exists("csnz_walls"))
		set_cvar_num("csnz_walls", 0)
	if (cvar_exists("csnz_squads"))
		set_cvar_string("csnz_squads", "")
	if (cvar_exists("csnz_aim"))
		set_cvar_string("csnz_aim", "")
}

#if !defined OWN_END // (a mode with a plugin_end of its own defines it before the include, and calls forget_all)
public plugin_end()
	forget_all()
#endif

// what a player should carry, and nothing else: whatever came from the shop, the ground or a kit is taken away
stock bool:keep_weapons(id, const names[][], count)
{
	new ids[32], num, bool:right = true
	get_user_weapons(id, ids, num)
	if (num != count)
		right = false
	for (new i = 0; right && i < count; i++)
	{
		new wanted = get_weaponid(names[i]), bool:found
		if (!wanted) // (data/csnz_weapons.txt has the names)
		{
			log_amx("There is no %s in this game", names[i])
			return false
		}
		for (new k = 0; k < num; k++)
			if (ids[k] == wanted)
				found = true
		right = found
	}
	if (right)
		return false
	strip_user_weapons(id)
	for (new i = 0; i < count; i++)
		give_item(id, names[i])
	return true
}

// the weapon's entity a player carries, 0: it isn't there
stock weapon_of(id, const name[])
{
	new e = -1
	while ((e = engfunc(EngFunc_FindEntityByString, e, "classname", name)) > 0)
		if (pev(e, pev_owner) == id)
			return e
	return 0
}

// texts on the screen: four at once, one in each of these places. A new one takes the place of the one before in it
const TEXT_TOP = 1 // the bar of the mode, every second
const TEXT_NOTICE = 2 // what has just happened, above the middle
const TEXT_LOW = 3 // under the crosshair
const TEXT_LEFT = 4 // the rules at the start; later a list, if the mode has one
stock tell(id, r, g, b, Float:y, Float:time, const text[], any:...)
{
	new line[192]
	vformat(line, charsmax(line), text, 8)
	set_hudmessage(r, g, b, -1.0, y, 0, 0.0, time, 0.1, 0.3, y < 0.15 ? TEXT_TOP : y < 0.5 ? TEXT_NOTICE : TEXT_LOW)
	show_hudmessage(id, "%s", line)
}

// a menu for some seconds. This game leaves it on the screen when its time is over, and its numbers can't choose a weapon meanwhile
const MENU_TASK = 73400
stock menu_for(id, m, seconds)
{
	menu_display(id, m, 0, seconds + 1)
	new what[1]
	what[0] = m
	remove_task(MENU_TASK + id)
	set_task(float(seconds), "menu_over", MENU_TASK + id, what, 1)
}

public menu_over(const what[], task)
{
	new id = task - MENU_TASK, old, m = -1
	if (is_user_connected(id) && player_menu_info(id, old, m) && m == what[0])
		close_menu(id)
}

stock close_menu(id)
{
	menu_cancel(id)
	show_menu(id, 0, "^n", 1)
}

// the rules, when somebody spawns for the first time
new g_told
const RULES_TASK = 73300
new Float:g_rulesUntil[33]

// the rules are still on the screen: a list for TEXT_LEFT waits
stock bool:reading_rules(id)
{
	return get_gametime() < g_rulesUntil[id]
}

stock rules(id, const title[], const text[])
{
	if (is_user_bot(id) || (g_told & (1 << (id & 31))))
		return
	g_told |= 1 << (id & 31)
	g_rulesUntil[id] = get_gametime() + 10.5
	new line[200] // (a little later: somebody who has just come in gets so much at once that a text can be lost, and the AI players' names fill the chat)
	formatex(line, charsmax(line), "%s^n%s", title, text)
	set_task(2.5, "rules_now", RULES_TASK + id, line, sizeof line)
}

public rules_now(const line[], task)
{
	new id = task - RULES_TASK, title[48], n
	if (!is_user_connected(id))
		return
	set_hudmessage(255, 200, 60, -1.0, 0.36, 0, 0.0, 8.0, 0.1, 0.3, TEXT_LEFT)
	show_hudmessage(id, "%s", line)
	while (n < charsmax(title) && line[n] && line[n] != '^n')
		title[n] = line[n], n++
	client_print_color(id, print_team_default, "^4[%s]^1 %s", title, line[n + 1])
}

// ---- places. The AI players don't know the rules of a plugin, but they can be sent somewhere, and botassist knows the map: it
// looks for open places that are as far from one side's spawns as from the other's.
const MAX_PLACES = 8

// for plugin_init. The answer takes less than a second: get_places
stock ask_places()
{
	for (new i = 0; i < sizeof GOALS; i++)
		create_cvar(GOALS[i], "")
	set_pcvar_string(create_cvar("csnz_places", ""), "?")
}

// how many there are, the best first. -1: no answer yet. 0: nobody knows this map (walked_place)
stock get_places(Float:at[MAX_PLACES][3])
{
	new text[192], one[48], x[12], y[12], z[12], num
	get_cvar_string("csnz_places", text, charsmax(text))
	if (!text[0] || text[0] == '?')
		return get_gametime() < 20.0 ? -1 : 0
	while (num < MAX_PLACES && text[0])
	{
		strtok(text, one, charsmax(one), text, charsmax(text), ';')
		if (parse(one, x, charsmax(x), y, charsmax(y), z, charsmax(z)) < 3)
			break
		at[num][0] = str_to_float(x)
		at[num][1] = str_to_float(y)
		at[num++][2] = str_to_float(z)
	}
	return num
}

// places out of the way: ask_corners() in plugin_init, and corners(...) later
stock ask_corners()
	set_pcvar_string(create_cvar("csnz_places", ""), "?hide")

// places all over the map, up to 40: ask_spread() (not before get_places has answered), and later corners(...)
stock ask_spread()
	set_pcvar_string(create_cvar("csnz_places", ""), "?spread")

stock corners(Float:at[][3], most)
{
	new text[1200], one[48], x[12], y[12], z[12], num
	get_cvar_string("csnz_places", text, charsmax(text))
	if (text[0] == '?')
		return 0
	while (num < most && text[0])
	{
		strtok(text, one, charsmax(one), text, charsmax(text), ';')
		if (parse(one, x, charsmax(x), y, charsmax(y), z, charsmax(z)) < 3)
			break
		at[num][0] = str_to_float(x)
		at[num][1] = str_to_float(y)
		at[num++][2] = str_to_float(z)
	}
	return num
}

// where somebody alive stands on the ground, when there are no places
stock bool:walked_place(Float:at[3])
{
	new found
	FOR_ALIVE(id)
		if ((pev(id, pev_flags) & FL_ONGROUND) && !random(++found))
			pev(id, pev_origin, at)
	return found > 0
}

// send the AI players somewhere (when they aren't fighting). kind 0: and there they do as they like. 1: and they stay in it.
// 2: like 0, but outside it hurts, so they go in even while they fight. team 1 or 2: only that side
stock set_goal(const Float:at[3], Float:radius, kind, team = 0)
{
	new text[64]
	formatex(text, charsmax(text), "%.0f %.0f %.0f %.0f %d", at[0], at[1], at[2], radius, kind)
	set_cvar_string(GOALS[team], text)
}

stock clear_goal(team = 0)
	set_cvar_string(GOALS[team], "")

// "ahead", "left"...: which way a place is for somebody
stock way_to(id, const Float:at[3], way[], len)
{
	static const WAYS[][] = { "ahead", "left", "behind", "right" }
	new Float:me[3], Float:view[3]
	pev(id, pev_origin, me)
	pev(id, pev_v_angle, view)
	new Float:turn = floatatan2(at[1] - me[1], at[0] - me[0], degrees) - view[1]
	while (turn < -45.0)
		turn += 360.0
	while (turn >= 315.0)
		turn -= 360.0
	copy(way, len, WAYS[floatround((turn + 45.0) / 90.0, floatround_floor) & 3])
}

// ---- the score of Team Deathmatch: the one on the screen, and the match ends when a side gets to the room's limit
stock team_score(team)
	return get_gamerules_int("CHalfLifeMultiplay", team == 1 ? "m_iNumTerroristWins" : "m_iNumCTWins")

// the same for the modes with rounds (Original): there the numbers above are the side's kills
stock rounds_won(team)
	return get_gamerules_int("CHalfLifeMultiplay", team == 1 ? "csnz_rounds_t" : "csnz_rounds_ct")

stock set_rounds_won(t, ct)
{
	set_gamerules_int("CHalfLifeMultiplay", "csnz_rounds_t", t)
	set_gamerules_int("CHalfLifeMultiplay", "csnz_rounds_ct", ct)
	for (new team = 1; team <= 2; team++)
	{
		message_begin(MSG_ALL, get_user_msgid("TeamScore"))
		write_string(team == 1 ? "TERRORIST" : "CT")
		write_short(team == 1 ? t : ct)
		message_end()
	}
}

stock score_limit()
	return get_gamerules_int("CHalfLifeMultiplay", "csnz_end_frags")

// ---- a match of rounds, over a mode of the game that counts points: how many is in that same limit of the room, whose list for these
// modes is another one (the last field of their line in modes.txt). It's taken away from the game: it would end the match by its own
// count, and half way there it changes everybody's side in the middle of a round (botassist
// keeps that from happening while this limit is away: other_modes.inl, HookedOmHalfWay).
// match_rounds(<how many without a number of the room>, <the most its list has>, <true: rounds played; false: rounds won by a side>)
// every second or so, and match_decided(<how many there are>) after each round: true if that was the last one.
const LIMIT_AWAY = 1000000
new g_matchRounds, bool:g_matchPlayed, bool:g_matchOver

stock match_rounds(usual, most, bool:played)
{
	new now = score_limit()
	show_team_scores() // (everybody coming back for a round leaves 00 - 00 on the screens)
	if (now == LIMIT_AWAY && g_matchRounds)
		return
	if (!g_matchRounds)
	{
		g_matchPlayed = played
		g_matchRounds = 1 <= now <= most ? now : usual // (a room made before these lists, or by Quick Start, has the points of the game's mode)
		log_amx("a match of %d rounds %s (the room's limit: %d)", g_matchRounds, played ? "in all" : "won", now)
		set_task(0.5, "limit_away", 0, "", 0, "b")
	}
	limit_away()
}

// The game reads its variable again each time it puts everybody back at the start (0x1149b920): when the first person has chosen
// their class, if they took longer than the mode to begin. Then a match of five rounds was over at somebody's fifth kill
public limit_away()
{
	if (get_cvar_num("mp_endfrags") != LIMIT_AWAY)
		set_cvar_num("mp_endfrags", LIMIT_AWAY)
	if (score_limit() != LIMIT_AWAY)
		set_gamerules_int("CHalfLifeMultiplay", "csnz_end_frags", LIMIT_AWAY)
}

stock bool:match_decided(count)
{
	if (g_matchOver || g_matchRounds <= 0 || count < g_matchRounds)
		return false
	g_matchOver = true
	set_task(4.0, "match_ends") // (what happened in the round is read first)
	return true
}

// the time of the match is over: the game ends it as always, and the side with more rounds wins. (With the room's endless rounds it
// goes on)
public match_ends()
	set_cvar_num("mp_timelimit", 1)

stock round_number(round, line[], len)
{
	if (g_matchOver || g_matchRounds <= 0)
		formatex(line, len, "Round %d", round)
	else if (g_matchPlayed)
		formatex(line, len, "Round %d of %d", round, g_matchRounds)
	else
		formatex(line, len, "Round %d, first to %d", round, g_matchRounds)
}

stock set_team_scores(t, ct)
{
	if (team_score(1) == t && team_score(2) == ct)
		return
	set_gamerules_int("CHalfLifeMultiplay", "m_iNumTerroristWins", t)
	set_gamerules_int("CHalfLifeMultiplay", "m_iNumCTWins", ct)
	for (new id = 1; id <= MaxClients; id++) // (the message is about a player, and carries the sides' scores)
		if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
		{
			send_score(id)
			return
		}
}

// the same numbers once more
stock show_team_scores()
{
	if (!team_score(1) && !team_score(2))
		return
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
		{
			send_score(id)
			return
		}
}

stock send_score(id)
{
	message_begin(MSG_ALL, get_user_msgid("ScoreInfo"))
	write_byte(id)
	write_short(get_user_frags(id))
	write_short(cs_get_user_deaths(id))
	write_short(team_score(1))
	write_short(team_score(2))
	write_short(get_gamerules_int("CHalfLifeMultiplay", "csnz_scoreinfo_t"))
	write_short(get_gamerules_int("CHalfLifeMultiplay", "csnz_scoreinfo_ct"))
	message_end()
}

// kills of a player that show on the scoreboard at once
stock add_frags(id, count)
{
	set_user_frags(id, get_user_frags(id) + count)
	send_score(id)
}

// ---- lines and circles of light. BEAM has to be precached: precache_beam in plugin_precache
new g_beam
stock precache_beam()
	g_beam = precache_model("sprites/laserbeam.spr")

stock beam(id, const Float:a[3], const Float:b[3], const color[3], time = 11, width = 12, bright = 180)
{
	message_begin(id ? MSG_ONE_UNRELIABLE : MSG_BROADCAST, SVC_TEMPENTITY, _, id)
	write_byte(TE_BEAMPOINTS)
	write_coord_f(a[0])
	write_coord_f(a[1])
	write_coord_f(a[2])
	write_coord_f(b[0])
	write_coord_f(b[1])
	write_coord_f(b[2])
	write_short(g_beam)
	write_byte(0)
	write_byte(0)
	write_byte(time)
	write_byte(width)
	write_byte(0)
	write_byte(color[0])
	write_byte(color[1])
	write_byte(color[2])
	write_byte(bright)
	write_byte(0)
	message_end()
}

stock circle(id, const Float:at[3], Float:radius, const color[3], sides = 14, time = 11)
{
	new Float:a[3], Float:b[3], Float:turn
	a[2] = b[2] = at[2]
	a[0] = at[0] + radius
	a[1] = at[1]
	for (new i = 1; i <= sides; i++)
	{
		turn = 360.0 * i / sides
		b[0] = at[0] + radius * floatcos(turn, degrees)
		b[1] = at[1] + radius * floatsin(turn, degrees)
		beam(id, a, b, color, time)
		a = b
	}
}

// a place on the players' screens: a diamond with some words and how far it is, over whatever is in between. slot 0-7: a new one takes
// the place of the one before; for how long, in seconds (tell it again before that). id 0: everybody
stock mark(id, slot, const Float:at[3], const color[3], seconds, const text[])
{
	for (new o = id ? id : 1; o <= (id ? id : MaxClients); o++)
		if (is_user_connected(o) && !is_user_bot(o))
			client_cmd(o, "csnz_mark %d %d %d %d %d %d %d %d %s", slot, floatround(at[0]), floatround(at[1]), floatround(at[2]), color[0], color[1], color[2], seconds, text)
}

// over a player, wherever they go
stock mark_player(id, slot, who, const color[3], seconds, const text[])
	for (new o = id ? id : 1; o <= (id ? id : MaxClients); o++)
		if (o != who && is_user_connected(o) && !is_user_bot(o))
			client_cmd(o, "csnz_mark %d @%d 0 0 %d %d %d %d %s", slot, who, color[0], color[1], color[2], seconds, text)

stock unmark(id, slot)
	for (new o = id ? id : 1; o <= (id ? id : MaxClients); o++)
		if (is_user_connected(o) && !is_user_bot(o))
			client_cmd(o, "csnz_mark %d", slot)

// how an entity is drawn (set_user_rendering is for players)
stock look_of(e, fx, const color[3], mode, amount)
{
	new Float:c[3]
	for (new i = 0; i < 3; i++)
		c[i] = float(color[i])
	set_pev(e, pev_renderfx, fx)
	set_pev(e, pev_rendercolor, c)
	set_pev(e, pev_rendermode, mode)
	set_pev(e, pev_renderamt, float(amount))
}

stock bool:sees(id, const Float:at[3])
{
	new Float:eye[3], Float:up[3], Float:part
	pev(id, pev_origin, eye)
	pev(id, pev_view_ofs, up)
	add_to(eye, up)
	engfunc(EngFunc_TraceLine, eye, at, IGNORE_MONSTERS, id, 0)
	get_tr2(0, TR_flFraction, part)
	return part > 0.97
}

stock add_to(Float:a[3], const Float:b[3])
	for (new i = 0; i < 3; i++)
		a[i] += b[i]

stock effect_at(const Float:at[3], what) // (a temporary entity at a place, for those who can see it)
{
	engfunc(EngFunc_MessageBegin, MSG_PVS, SVC_TEMPENTITY, at, 0)
	write_byte(what)
	write_coord_f(at[0])
	write_coord_f(at[1])
	write_coord_f(at[2])
}

// ---- powers more than one mode uses

// somebody of the other side who is in sight, the nearest. 0: nobody
stock foe_in_sight(id, Float:reach)
{
	new Float:me[3], Float:at[3], Float:best = reach, Float:away, foe, team = get_user_team(id)
	pev(id, pev_origin, me)
	FOR_ALIVE(o)
	{
		if (o == id || get_user_team(o) == team)
			continue
		pev(o, pev_origin, at)
		away = get_distance_f(me, at)
		if (away < best && sees(id, at))
			best = away, foe = o
	}
	return foe
}

// a jump through the air to where they look: as far as a body fits. turn: that much to the side of it, and level (an AI player's)
stock bool:blink(id, Float:reach, Float:turn = 0.0)
{
	new Float:me[3], Float:to[3], Float:view[3], Float:ahead[3], Float:part
	pev(id, pev_origin, me)
	pev(id, pev_v_angle, view)
	if (turn != 0.0)
		view[0] = 0.0, view[1] += turn
	engfunc(EngFunc_MakeVectors, view)
	global_get(glb_v_forward, ahead)
	for (new i = 0; i < 3; i++)
		to[i] = me[i] + ahead[i] * reach
	engfunc(EngFunc_TraceHull, me, to, IGNORE_MONSTERS, HULL_HUMAN, id, 0)
	get_tr2(0, TR_flFraction, part)
	if (get_tr2(0, TR_StartSolid) || part * reach < 80.0)
		return false
	get_tr2(0, TR_vecEndPos, to)
	for (new i = 0; i < 3; i++)
		to[i] -= ahead[i] * 8.0
	engfunc(EngFunc_TraceHull, to, to, DONT_IGNORE_MONSTERS, HULL_HUMAN, id, 0)
	if (get_tr2(0, TR_StartSolid) || get_tr2(0, TR_AllSolid))
		return false
	effect_at(me, TE_TELEPORT)
	message_end()
	engfunc(EngFunc_SetOrigin, id, to)
	set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
	effect_at(to, TE_TELEPORT)
	message_end()
	return true
}

// an explosion that hurts the other side. sprite: zerogxplode.spr, precached
stock blast_at(const Float:at[3], who, sprite, Float:reach, Float:most)
{
	effect_at(at, TE_EXPLOSION)
	write_short(sprite)
	write_byte(35)
	write_byte(15)
	write_byte(TE_EXPLFLAG_NONE)
	message_end()
	new Float:there[3], Float:away
	FOR_ALIVE(id)
	{
		if (id == who || get_user_team(id) == get_user_team(who))
			continue
		pev(id, pev_origin, there)
		away = get_distance_f(at, there)
		if (away < reach)
			ExecuteHamB(Ham_TakeDamage, id, who, who, most * (1.0 - away / reach * 0.7), DMG_BLAST)
	}
}

// a dead player who waits becomes a spectator until they spawn: they see through somebody alive, and somebody else when that one
// dies. The game's own keys work (attack: another one, jump: from behind or through their eyes)
stock watch_another(id)
{
	new who = pev(id, pev_iuser2) // (themselves: the game's view of one's own body)
	if (pev(id, pev_iuser1) && who != id && 1 <= who <= MaxClients && is_user_alive(who))
		return
	set_ent_data(id, "CBasePlayer", "m_canSwitchObserverModes", true)
	if (!pev(id, pev_iuser1))
		set_pev(id, pev_iuser1, 2)
	engclient_cmd(id, "follownext", "0")
	if (who == id || !who)
		engclient_cmd(id, "specmode", "4")
}
