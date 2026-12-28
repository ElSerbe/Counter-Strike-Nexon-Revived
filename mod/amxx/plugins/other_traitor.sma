// Traitor: some of the players are traitors, and only they know who. They kill the others when nobody looks; the others win if they
// find them all out, or if there's anybody left of them when the time is over. The detective is somebody all can trust.
// Nobody is told who killed whom: only what somebody sees, and who the dead were when their body is found.
// The idea is in Loner-Strike's list of modes (jamesontucker), and comes from Garry's Mod; this is written from scratch.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <csnz_rounds>

enum { INNOCENT, TRAITOR, DETECTIVE }
new const ROLE[][] = { "innocent", "a traitor", "the detective" }
new const GUNS[][] = { "weapon_mp5", "weapon_m3", "weapon_famas", "weapon_galil", "weapon_ump45", "weapon_scout" }
new const NAMES[][] = { "an MP5", "an M3", "a FAMAS", "a Galil", "a UMP45", "a Scout" }
const READY_TIME = 12
const ROUND_TIME = 240

new g_role[33], g_gun[33], g_points[33], g_gain[33], bool:g_known[33], Float:g_until[33], Float:g_called[33], Float:g_errand[33], Float:g_rest[33], bool:g_quiet[33]
new bool:g_body[33], Float:g_bodyAt[33][3], g_bodyBy[33], Float:g_bodyWhen[33], g_bodyGun[33][24]
new Float:g_places[MAX_PLACES][3], g_num = -1

public plugin_init()
{
	register_plugin("Other: Traitor", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	ask_places()
	bots_ready()
	create_cvar("csnz_squads", "")
	rounds_begin("Traitor", READY_TIME, ROUND_TIME, 7, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Killed, "player", "dying", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_message(get_user_msgid("DeathMsg"), "secret")
	register_message(get_user_msgid("ScoreAttrib"), "dead_mark")
	set_task(1.0, "score", 0, "", 0, "b")
}

// ---- secrets: who killed whom, and who is dead while nobody has found them

public secret()
	return g_roundState == R_PLAY ? PLUGIN_HANDLED : PLUGIN_CONTINUE

public dead_mark()
{
	new id = get_msg_arg_int(1)
	return g_roundState == R_PLAY && 1 <= id <= MaxClients && g_body[id] && (get_msg_arg_int(2) & 1) ? PLUGIN_HANDLED : PLUGIN_CONTINUE
}

mark_dead(id)
{
	message_begin(MSG_ALL, get_user_msgid("ScoreAttrib"))
	write_byte(id)
	write_byte(1)
	message_end()
}

// (the scoreboard would tell on them: the points are given when the round ends)
public score()
	for (new id = 1; id <= MaxClients; id++)
		if (playing(id) && get_user_frags(id) != g_points[id])
		{
			set_user_frags(id, g_points[id])
			send_score(id)
		}

public client_remove(id)
{
	g_role[id] = INNOCENT
	g_body[id] = false
	g_points[id] = g_gain[id] = 0
}

// ---- the round

public round_roles()
{
	new all = count_side(0, false), id
	if (g_num < 0)
		g_num = get_places(g_places)
	bots_forget()
	new bool:was[33]
	for (id = 1; id <= MaxClients; id++)
	{
		was[id] = g_role[id] == TRAITOR
		g_role[id] = INNOCENT
		g_gun[id] = random(sizeof GUNS)
		g_known[id] = g_body[id] = false
		g_until[id] = g_called[id] = g_errand[id] = g_rest[id] = 0.0
		quiet(id, false)
		g_gain[id] = 0
	}
	// (by chance, not by turns: turns can be guessed. Who has just been one, seldom again)
	for (new i = 0; i < max(1, (all + 2) / 4); i++)
	{
		new who, Float:best = -1.0, Float:luck
		for (id = 1; id <= MaxClients; id++)
			if (playing(id) && g_role[id] == INNOCENT && (luck = random_float(0.0, was[id] ? 0.4 : 1.0)) > best)
				best = luck, who = id
		if (who)
			g_role[who] = TRAITOR
	}
	if (all >= 6)
	{
		new found, who
		for (id = 1; id <= MaxClients; id++)
			if (playing(id) && g_role[id] == INNOCENT && !random(++found))
				who = id
		if (who)
			g_role[who] = DETECTIVE
	}
	sides()
}

public round_arm(id)
{
	new names[3][24]
	copy(names[0], charsmax(names[]), "weapon_knife")
	copy(names[1], charsmax(names[]), "weapon_usp")
	copy(names[2], charsmax(names[]), GUNS[g_gun[id]])
	keep_weapons(id, names, sizeof names)
	cs_set_user_bpammo(id, CSW_USP, 36)
	new gun = get_weaponid(names[2])
	cs_set_user_bpammo(id, gun, gun == CSW_M3 ? 24 : gun == CSW_SCOUT ? 20 : 75)
	cs_set_user_armor(id, g_role[id] == DETECTIVE ? 100 : 0, g_role[id] == DETECTIVE ? CS_ARMOR_VESTHELM : CS_ARMOR_NONE)
	engclient_cmd(id, "weapon_usp")
	if (g_role[id] == DETECTIVE)
		set_user_rendering(id, kRenderFxGlowShell, 40, 110, 255, kRenderNormal, 10)
	else
		set_user_rendering(id)
	calm(id, true)
	switch (g_role[id])
	{
		case INNOCENT: tell(id, 120, 255, 120, 0.24, 8.0, "You are INNOCENT^nSomebody here isn't. Watch who shoots at whom, and don't stay alone.")
		case TRAITOR: tell(id, 255, 70, 50, 0.24, 8.0, "You are a TRAITOR^nKill the others when nobody sees you. Your knife kills with one stab.")
		case DETECTIVE: tell(id, 90, 160, 255, 0.24, 8.0, "You are the DETECTIVE^nEverybody can trust you. The bodies tell you more than they tell the others.")
	}
	rules(id, "Traitor", "Some players are traitors, and only they know it. Nobody is told who kills: watch, and find the bodies.")
}

public round_go()
{
	tell(0, 255, 70, 50, 0.24, 3.0, "There are traitors among you")
	FOR_ALIVE(id)
		calm(id, g_role[id] == TRAITOR)
}

public round_late()
	finish(false)

finish(bool:traitors)
{
	new names[96], name[32]
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!playing(id))
			continue
		if (g_role[id] == TRAITOR)
		{
			get_user_name(id, name, charsmax(name))
			format(names, charsmax(names), "%s%s%s", names, names[0] ? ", " : "", name)
		}
		g_points[id] = max(0, g_points[id] + g_gain[id] + ((g_role[id] == TRAITOR) == traitors ? 3 : 0))
		calm(id, true)
	}
	log_amx("Traitor: round %d for the %s, %d of %d alive, %d seconds left (%s)", g_round, traitors ? "traitors" : "innocent", count_side(0, true), count_side(0, false), g_roundLeft, names)
	round_over(traitors ? 1 : 2, "%s^nThe traitors: %s", traitors ? "The traitors win!" : "The innocent win!", names)
}

public round_look(id, line[], len)
{
	if (g_roundState != R_PLAY && g_roundState != R_READY)
		return
	new slot
	FOR_ALIVE(o) // (all know the detective, and the traitors know each other)
		if (o != id && slot < 8)
		{
			if (g_role[o] == DETECTIVE)
				mark_player(id, slot++, o, { 90, 160, 255 }, 2, "Detective")
			else if (g_role[o] == TRAITOR && g_role[id] == TRAITOR && is_user_alive(id))
				mark_player(id, slot++, o, { 255, 70, 50 }, 2, "Traitor")
		}
	new name[32]
	switch (g_role[id])
	{
		case INNOCENT: copy(line, len, "Innocent")
		case DETECTIVE: copy(line, len, "Detective")
		case TRAITOR:
		{
			copy(line, len, "Traitor")
			new bool:first = true // (those who are left)
			for (new o = 1; o <= MaxClients; o++)
				if (o != id && is_user_alive(o) && g_role[o] == TRAITOR)
				{
					get_user_name(o, name, charsmax(name))
					format(line, len, "%s%s%s", line, first ? ", with " : ", ", name)
					first = false
				}
		}
	}
	new bool:any
	for (new o = 1; o <= MaxClients; o++)
		if (o != id && is_user_alive(o) && g_known[o])
		{
			get_user_name(o, name, charsmax(name))
			format(line, len, "%s%s%s", line, any ? ", " : "^nFound out: ", name)
			any = true
		}
}

// ---- who is whose enemy for the AI players: they all are friends of everybody, but of those somebody has seen shooting

bool:exposed(id)
	return g_known[id] || g_until[id] > get_gametime()

// an AI traitor about to strike: the AI players don't see it coming, as a person wouldn't, until something hits them
quiet(id, bool:on)
{
	if (g_quiet[id] != on)
		leave_alone(id, on)
	g_quiet[id] = on
}

public heard(id)
	quiet(id, false)

sides()
{
	new text[33], i
	for (new id = 1; id <= MaxClients; id++)
		text[i++] = playing(id) && exposed(id) ? '2' : '1'
	text[i] = 0
	set_cvar_string("csnz_squads", text)
}

bool:notices(o, const Float:at[3]) // they see that place, and look that way
{
	new Float:me[3], Float:view[3], Float:ahead[3], Float:way[3], Float:long
	pev(o, pev_origin, me)
	for (new i = 0; i < 3; i++)
		way[i] = at[i] - me[i]
	long = vector_length(way)
	if (long > 1800.0)
		return false
	if (long > 60.0)
	{
		pev(o, pev_v_angle, view)
		engfunc(EngFunc_MakeVectors, view)
		global_get(glb_v_forward, ahead)
		if ((way[0] * ahead[0] + way[1] * ahead[1] + way[2] * ahead[2]) / long < 0.3)
			return false
	}
	return sees(o, at)
}

// somebody who isn't a traitor and can see one of the two. 0: nobody
witness(id, victim)
{
	new Float:a[3], Float:b[3]
	pev(id, pev_origin, a)
	pev(victim, pev_origin, b)
	FOR_ALIVE(o)
		if (o != id && o != victim && g_role[o] != TRAITOR && (notices(o, a) || notices(o, b)))
			return o
	return 0
}

public hurt(id, by, who, Float:damage, bits)
{
	if (!(1 <= who <= MaxClients) || who == id)
		return HAM_IGNORED
	if (g_roundState != R_PLAY || (g_role[id] == TRAITOR && g_role[who] == TRAITOR))
		return HAM_SUPERCEDE
	new Float:now = get_gametime()
	if (g_quiet[who] && !task_exists(who))
		set_task(0.5, "heard", who)
	if (!exposed(id) && now - g_called[who] > 0.4)
	{
		g_called[who] = now
		new o = witness(who, id), bool:was = exposed(who)
		if (o)
		{
			if (!g_known[who])
			{
				new names[3][32]
				get_user_name(o, names[0], 31)
				get_user_name(who, names[1], 31)
				get_user_name(id, names[2], 31)
				if (!was || g_role[who] == TRAITOR)
					client_print_color(0, print_team_default, "^4%s^1: I saw ^3%s^1 shoot at ^4%s^1!", names[0], names[1], names[2])
			}
			g_known[who] = g_role[who] == TRAITOR
		}
		g_until[who] = floatmax(g_until[who], now + (o ? 15.0 : 7.0))
		if (!was)
			sides()
	}
	if (g_role[who] == TRAITOR && get_user_weapon(who) == CSW_KNIFE)
	{
		SetHamParamFloat(4, 250.0)
		return HAM_HANDLED
	}
	if (g_role[who] == TRAITOR && is_user_bot(who) && !g_known[who]) // (an AI player can't come from behind with a knife like a person)
	{
		SetHamParamFloat(4, damage * 2.2)
		return HAM_HANDLED
	}
	return HAM_IGNORED
}

public dying(id, who)
{
	if (g_roundState != R_PLAY)
		return
	new bool:open = exposed(id)
	g_body[id] = true
	pev(id, pev_origin, g_bodyAt[id])
	g_bodyBy[id] = 1 <= who <= MaxClients && who != id ? who : 0
	g_bodyWhen[id] = get_gametime()
	copy(g_bodyGun[id], charsmax(g_bodyGun[]), "a fall")
	if (!g_bodyBy[id])
		return
	if (get_user_weapon(who) == CSW_KNIFE)
		copy(g_bodyGun[id], charsmax(g_bodyGun[]), "a knife")
	else
		copy(g_bodyGun[id], charsmax(g_bodyGun[]), get_user_weapon(who) == CSW_USP ? "a USP" : NAMES[g_gun[who]])
	if (g_role[who] == TRAITOR)
	{
		g_gain[who]++
		new Float:now = get_gametime()
		if (!g_known[who]) // (nobody saw it: they walk away as if nothing had happened)
			g_until[who] = floatmin(g_until[who], now + 1.0)
		g_rest[who] = now + random_float(10.0, 20.0)
		g_errand[who] = 0.0
	}
	else if (g_role[id] == TRAITOR)
	{
		g_gain[who] += 2
		g_until[who] = 0.0 // (they were right)
		open = true
	}
	else
	{
		g_gain[who] -= 3
		tell(who, 255, 70, 50, 0.3, 4.0, "That was an innocent!")
		if (is_user_alive(who))
		{
			if (get_user_health(who) > 40)
				set_user_health(who, get_user_health(who) - 40)
			else
				set_task(0.1, "regret", who)
		}
	}
	if (open)
		found(id, 0)
}

public regret(id)
	if (is_user_alive(id))
		user_kill(id, 1)

public killed(id)
{
	set_user_rendering(id)
	quiet(id, false)
	bot_free(id)
	sides()
}

found(id, by)
{
	g_body[id] = false
	mark_dead(id)
	new name[32], who[32]
	get_user_name(id, name, charsmax(name))
	if (!by)
	{
		client_print_color(0, print_team_default, "^4[Traitor]^1 ^3%s^1 is dead, and was ^4%s^1.", name, ROLE[g_role[id]])
		return
	}
	get_user_name(by, who, charsmax(who))
	client_print_color(0, print_team_default, "^4[Traitor]^1 ^4%s^1 found the body of ^3%s^1, who was ^4%s^1.", who, name, ROLE[g_role[id]])
	if (g_role[by] != DETECTIVE)
		return
	new o = g_bodyBy[id], Float:a[3]
	if (o && is_user_alive(o))
	{
		pev(o, pev_origin, a)
		client_print_color(0, print_team_default, "^4%s^1: %d seconds ago, with %s. Whoever did it is %d metres from here.", who, floatround(get_gametime() - g_bodyWhen[id]), g_bodyGun[id], floatround(get_distance_f(a, g_bodyAt[id]) / 40.0))
	}
	else
		client_print_color(0, print_team_default, "^4%s^1: %d seconds ago, with %s.", who, floatround(get_gametime() - g_bodyWhen[id]), g_bodyGun[id])
}

public round_second(left)
{
	new traitors, others, Float:at[3], Float:now = get_gametime()
	FOR_ALIVE(id)
	{
		if (g_role[id] == TRAITOR)
		{
			traitors++
			continue
		}
		others++
		pev(id, pev_origin, at)
		for (new o = 1; o <= MaxClients; o++)
			if (g_body[o] && now - g_bodyWhen[o] > 2.0 && get_distance_f(at, g_bodyAt[o]) < 170.0 && sees(id, g_bodyAt[o]))
				found(o, id)
	}
	if (!traitors || !others)
	{
		finish(!others)
		return
	}
	FOR_ALIVE(id)
		if (is_user_bot(id))
		{
			if (g_role[id] == TRAITOR)
				plot(id, left, traitors >= others, now)
			errand(id, now)
		}
	sides()
}

// an AI traitor: when there's somebody near and nobody else to see it, or when it doesn't matter any more
plot(id, left, bool:last, Float:now)
{
	if (exposed(id))
	{
		calm(id, false)
		return
	}
	quiet(id, false)
	calm(id, true)
	if (left > ROUND_TIME - 35 || (now < g_rest[id] && !last))
		return
	new Float:me[3], Float:at[3], Float:best = 900.0, who
	pev(id, pev_origin, me)
	FOR_ALIVE(o)
	{
		if (g_role[o] == TRAITOR)
			continue
		pev(o, pev_origin, at)
		if (get_distance_f(me, at) < best && notices(id, at))
			best = get_distance_f(me, at), who = o
	}
	if (!who)
		return
	new chance = last ? 100 : !witness(id, who) ? 30 : left < ROUND_TIME / 3 ? 8 : 0
	if (random(100) >= chance)
		return
	g_until[id] = now + 7.0
	quiet(id, true)
	calm(id, false)
}

// where an AI player goes: from one place to another, and a traitor after somebody
errand(id, Float:now)
{
	if (now < g_errand[id])
		return
	new Float:at[3], who, found_
	if ((g_role[id] == TRAITOR && now > g_rest[id]) || !random(3))
	{
		FOR_ALIVE(o)
			if (o != id && g_role[o] != TRAITOR && !random(++found_))
				who = o
		if (!who)
			return
		pev(who, pev_origin, at)
		g_errand[id] = now + random_float(5.0, 9.0)
	}
	else if (g_num > 0)
	{
		at = g_places[random(g_num)]
		g_errand[id] = now + random_float(14.0, 28.0)
	}
	else
		return
	bot_goal(id, at, 260.0, 0)
}
