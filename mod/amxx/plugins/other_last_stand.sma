// Last Stand: the people are Counter-Terrorists and hold out against waves of Terrorists, the AI players of that side. Each wave
// has more of them and they are tougher; every fifth brings a boss. Who falls comes back with the next wave, and when nobody is
// left it starts again. How far each map has been held is remembered.
// The idea comes from Loner-Strike (https://github.com/jamesontucker/Loner-Strike, GPL 3).
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <nvault>

enum { GATHER, WAVE, BREAK, LOST }
enum { RIFLE, RUNNER, SHOTGUN, HEAVY, RUSHER, BOSS }
new const GUNS[][] = { "weapon_ak47", "weapon_mp5", "weapon_xm1014", "weapon_m249", "weapon_knife", "weapon_m249" }
// of each kind: its health next to a rifleman's, how fast it goes, how it's drawn
new const Float:TOUGH[] = { 1.0, 0.7, 1.2, 2.6, 0.8, 14.0 }
new const Float:FAST[] = { 1.0, 1.25, 1.0, 0.75, 1.35, 0.85 }
new const LOOKS[][3] = { { 0, 0, 0 }, { 60, 200, 255 }, { 255, 160, 0 }, { 170, 60, 255 }, { 255, 255, 60 }, { 255, 30, 30 } }
const PAUSE = 15   // seconds between two waves
const WANTED = 6   // attackers at the same time, at least

new g_state, g_time, g_wave, g_left, g_out, g_best, g_vault, g_map[64]
new g_kind[33], bool:g_boss, g_asked, g_bossId, g_back[33]
new Float:g_extra // health the people have won

public plugin_precache()
	precache_sound("ambience/siren.wav")

public plugin_init()
{
	register_plugin("Other: Last Stand", "1.0", "Counter-Strike Nexon: Revived")
	one_side()
	bots_unarmed()
	ask_places()
	RegisterHam(Ham_Spawn, "player", "back", 0, true)
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_CS_Player_ResetMaxSpeed, "player", "speed", 1, true)
	g_vault = nvault_open("csnz_last_stand")
	get_mapname(g_map, charsmax(g_map))
	new value[16], when
	if (g_vault != INVALID_HANDLE && nvault_lookup(g_vault, g_map, value, charsmax(value), when))
		g_best = str_to_num(value)
	set_task(0.5, "hold", 0, "", 0, "b")
	set_task(1.0, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	if (g_vault != INVALID_HANDLE)
		nvault_close(g_vault)
	forget_all()
}

bool:attacker(id)
	return is_user_bot(id) && get_user_team(id) == 1

defenders(bool:alive)
{
	new num
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && get_user_team(id) == 2 && (!alive || is_user_alive(id)))
			num++
	return num
}

attackers()
{
	new num
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && attacker(id))
			num++
	return num
}

public client_putinserver(id)
{
	g_kind[id] = 0
	g_held[id] = g_state == WAVE
}

public client_disconnected(id)
	g_held[id] = false

// ---- who comes back, and when

public back(id)
	return g_held[id] && pev(id, pev_deadflag) != DEAD_NO ? HAM_SUPERCEDE : HAM_IGNORED

public hold()
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && g_held[id] && !is_user_alive(id))
			stay_dead(id)

public spawned(id)
{
	if (!is_user_alive(id))
		return
	if (!is_user_bot(id) && get_user_team(id) == 1) // (the people are all on the same side)
	{
		cs_set_user_team(id, CS_TEAM_CT)
		set_task(0.1, "again", id)
		return
	}
	rules(id, "Last Stand", "Hold out against the waves with your side. Who falls comes back with the next one.")
	if (attacker(id) && g_state != WAVE)
	{
		g_held[id] = true
		set_task(0.1, "leave", id)
		return
	}
	set_task(0.3, "arm", id)
}

public again(id)
	if (is_user_connected(id))
		ExecuteHamB(Ham_CS_RoundRespawn, id)

public leave(id)
	if (is_user_alive(id) && attacker(id) && g_state != WAVE)
		user_silentkill(id)

public arm(id)
{
	if (!is_user_alive(id))
		return
	if (!attacker(id))
	{
		if (is_user_bot(id))
		{
			new const ONES[][] = { "weapon_knife", "weapon_m4a1" }
			keep_weapons(id, ONES, sizeof ONES)
			cs_set_user_bpammo(id, CSW_M4A1, 180)
		}
		set_user_health(id, 100 + floatround(g_extra))
		cs_set_user_armor(id, 100, CS_ARMOR_VESTHELM)
		return
	}
	new kind = g_kind[id], names[2][24], count = 1
	copy(names[0], charsmax(names[]), "weapon_knife")
	if (kind != RUSHER)
		copy(names[count++], charsmax(names[]), GUNS[kind])
	keep_weapons(id, names, count)
	if (kind != RUSHER)
	{
		cs_set_user_bpammo(id, get_weaponid(GUNS[kind]), 200)
		engclient_cmd(id, GUNS[kind])
	}
	new Float:health = 60.0 * TOUGH[kind] * (1.0 + 0.1 * (g_wave - 1))
	if (kind == BOSS)
		health *= 0.6 + 0.4 * defenders(false)
	set_user_health(id, floatround(health))
	cs_set_user_armor(id, 0, CS_ARMOR_NONE)
	set_user_rendering(id, kind ? kRenderFxGlowShell : kRenderFxNone, LOOKS[kind][0], LOOKS[kind][1], LOOKS[kind][2], kRenderNormal, kind == BOSS ? 40 : 8)
	ExecuteHamB(Ham_CS_Player_ResetMaxSpeed, id)
}

public speed(id)
	if (is_user_alive(id) && attacker(id))
	{
		new Float:most
		pev(id, pev_maxspeed, most)
		if (most > 1.0)
			set_pev(id, pev_maxspeed, most * FAST[g_kind[id]])
	}

public hurt(victim, inflictor, killer, Float:damage)
{
	if (g_state != WAVE && !attacker(victim))
		return HAM_SUPERCEDE
	if (!(1 <= killer <= MaxClients) || killer == victim || !attacker(killer))
		return HAM_IGNORED
	// (the first waves are easier on you)
	SetHamParamFloat(4, damage * floatmin(1.0, 0.45 + 0.05 * g_wave))
	return HAM_HANDLED
}

public killed(victim, killer)
{
	if (attacker(victim))
	{
		if (g_state == WAVE)
			g_left--
		g_held[victim] = true
		g_back[victim] = 3
		if (victim == g_bossId)
		{
			g_bossId = 0
			tell(0, 120, 255, 120, 0.24, 3.0, "The boss has fallen!")
		}
	}
	else if (g_state == WAVE)
		g_held[victim] = true
	if (g_held[victim])
		stay_dead(victim)
	set_task(0.1, "scores")
}

public scores()
	scores_now(g_wave - (g_state == BREAK ? 0 : 1))

scores_now(held)
	set_team_scores(0, max(0, held))

// ---- the waves

begin_wave()
{
	g_wave++
	g_state = WAVE
	new people = max(1, defenders(false))
	g_left = floatround((4.0 + 2.0 * g_wave) * (0.7 + 0.3 * people))
	g_boss = g_wave % 5 == 0
	g_bossId = 0
	g_out = g_left
	if (g_boss)
		g_left++, g_out++
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id))
		{
			g_held[id] = attacker(id)
			g_back[id] = attacker(id) ? random(3) : 0
		}
	client_cmd(0, "spk ambience/siren")
	if (g_boss)
		tell(0, 255, 60, 40, 0.24, 4.0, "Wave %d. The boss is coming!", g_wave)
	else if (g_wave % 5 == 3)
		tell(0, 255, 255, 60, 0.24, 4.0, "Wave %d. They come with knives, and they run!", g_wave)
	else
		tell(0, 255, 200, 60, 0.24, 4.0, "Wave %d: %d attackers", g_wave, g_left)
	scores()
}

kind_of_next()
{
	if (g_boss && !g_bossId)
		return BOSS
	if (g_wave % 5 == 3)
		return random(4) ? RUSHER : RUNNER
	new dice = random(100)
	if (g_wave >= 4 && dice < 6 + g_wave)
		return HEAVY
	if (g_wave >= 2 && dice < 35)
		return SHOTGUN
	return dice < 65 ? RUNNER : RIFLE
}

end_wave()
{
	g_state = BREAK
	g_time = PAUSE
	g_extra = floatmin(100.0, g_wave / 3 * 25.0)
	if (g_wave > g_best)
	{
		g_best = g_wave
		new value[16]
		num_to_str(g_best, value, charsmax(value))
		if (g_vault != INVALID_HANDLE)
			nvault_set(g_vault, g_map, value)
	}
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || attacker(id) || get_user_team(id) != 2)
			continue
		g_held[id] = false
		if (!is_user_alive(id))
			ExecuteHamB(Ham_CS_RoundRespawn, id)
		else
			set_user_health(id, max(get_user_health(id), 100 + floatround(g_extra))), cs_set_user_armor(id, 100, CS_ARMOR_VESTHELM)
		add_frags(id, 2)
	}
	if (match_decided(g_wave))
	{
		scores_now(g_wave)
		tell(0, 120, 255, 120, 0.24, 6.0, "All %d waves held! You win.", g_wave)
	}
	else
		tell(0, 120, 255, 120, 0.24, 5.0, "Wave %d held! The next one in %d seconds.", g_wave, PAUSE)
}

lose()
{
	g_state = LOST
	g_time = 8
	tell(0, 255, 80, 60, 0.24, 7.0, "Nobody is left. You held %d waves (the record here: %d).", g_wave - 1, g_best)
	FOR_ALIVE(id)
		if (attacker(id))
			user_silentkill(id)
}

// (the side that attacks has to be there: the host's AI players, or some more)
bool:enough()
{
	if (attackers() >= WANTED)
		return true
	if (g_asked++ % 2 == 0)
		server_cmd("bot_add_t")
	return g_asked > 40 && attackers() > 0
}

public watch()
{
	switch (g_state)
	{
		case GATHER:
		{
			if (enough() && defenders(true))
			{
				g_state = BREAK
				g_time = 8
				g_wave = 0
				g_extra = 0.0
			}
		}
		case BREAK:
		{
			match_rounds(15, 50, false) // (waves: the room's number)
			if (--g_time <= 0)
				begin_wave()
		}
		case LOST:
		{
			if (--g_time <= 0)
			{
				g_state = GATHER
				g_wave = 0
				g_extra = 0.0
				scores()
				for (new id = 1; id <= MaxClients; id++)
					if (is_user_connected(id) && get_user_team(id) == 2)
					{
						g_held[id] = false
						if (!is_user_alive(id))
							ExecuteHamB(Ham_CS_RoundRespawn, id)
					}
			}
		}
		case WAVE:
			wave()
	}
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && !is_user_bot(id) && !is_user_alive(id) && g_held[id])
			watch_another(id)
	send_them()
	show()
}

wave()
{
	if (!defenders(true))
	{
		lose()
		return
	}
	new out
	FOR_ALIVE(id)
		if (attacker(id))
			out++
	if (g_left <= 0 || !g_out && !out)
	{
		end_wave()
		return
	}
	for (new id = 1; id <= MaxClients && g_out > 0; id++)
		if (is_user_connected(id) && attacker(id) && !is_user_alive(id) && --g_back[id] <= 0)
		{
			g_kind[id] = kind_of_next()
			if (g_kind[id] == BOSS)
				g_bossId = id
			g_held[id] = false
			ExecuteHamB(Ham_CS_RoundRespawn, id)
			if (is_user_alive(id))
				g_out--
			else
				g_back[id] = 2
		}
}

// the attackers go for whoever is left, and the other AI players stay around the people
send_them()
{
	new Float:at[3], who, bool:person
	FOR_ALIVE(id)
		if (!attacker(id) && get_user_team(id) == 2 && (!who || !person && !is_user_bot(id) || person == !is_user_bot(id) && !random(6)))
			who = id, person = !is_user_bot(id)
	static last, Float:next
	if (!who || get_gametime() < next && is_user_alive(last))
		return
	next = get_gametime() + 4.0
	last = who
	pev(who, pev_origin, at)
	set_goal(at, 260.0, 0, 1)
	if (person)
		set_goal(at, 420.0, 0, 2)
}

show()
{
	new text[128]
	switch (g_state)
	{
		case GATHER: copy(text, charsmax(text), "Waiting for the attackers...")
		case BREAK: formatex(text, charsmax(text), "Wave %d of %d in %d seconds", g_wave + 1, max(g_wave + 1, g_matchRounds), g_time)
		case WAVE:
		{
			if (g_bossId && is_user_alive(g_bossId))
				formatex(text, charsmax(text), "Wave %d: %d left   Boss: %d", g_wave, max(0, g_left), get_user_health(g_bossId))
			else
				formatex(text, charsmax(text), "Wave %d: %d left", g_wave, max(0, g_left))
		}
		case LOST: return
	}
	set_hudmessage(255, 200, 60, -1.0, 0.08, 0, 0.0, 1.2, 0.1, 0.3, TEXT_TOP)
	show_hudmessage(0, "%s^nHeld here: %d   Standing: %d of %d", text, g_best, defenders(true), defenders(false))
}
