// Warcraft: a race, levels, and skills that come with them.
// The races and what their skills do are those of Warcraft 3: Frozen Throne for Counter-Strike (War3FT, by Geesu, pimp_daddy and
// many more, GPL 2 or later), which Loner-Strike brings (https://github.com/jamesontucker/Loner-Strike). Written again, short.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <nvault>

enum { UNDEAD, HUMAN, ORC, ELF, RACES }
new const RACE[RACES][] = { "Undead Scourge", "Human Alliance", "Orcish Horde", "Night Elf" }
new const SKILL[RACES][4][] = {
	{ "Vampiric Aura", "Unholy Aura", "Levitation", "Suicide Bomber" },
	{ "Invisibility", "Devotion Aura", "Bash", "Blink" },
	{ "Critical Strike", "Bloodlust", "Reincarnation", "Chain Lightning" },
	{ "Evasion", "Thorns Aura", "Trueshot Aura", "Entangling Roots" } }
new const WHAT[RACES][4][] = {
	{ "part of your damage heals you", "you run faster", "you jump higher", "you blow up when you die" },
	{ "harder to see", "more health", "your hits can stun", "E: jump to where you look" },
	{ "hits that do far more damage", "you shoot harder when you are hurt", "you can come back at once", "E: lightning on who you see" },
	{ "some shots miss you", "who hurts you is hurt too", "your shots do more damage", "E: roots hold who you see" } }
new const Float:LEECH[] = { 0.0, 0.10, 0.20, 0.30 }, Float:RUN[] = { 0.0, 265.0, 285.0, 300.0 }, Float:FLOAT_[] = { 1.0, 0.8, 0.6, 0.4 }
new const SEEN[] = { 255, 190, 140, 90 }, HEALTH[] = { 100, 110, 120, 130 }, STUN[] = { 0, 10, 20, 30 }
new const Float:CRIT[] = { 0.0, 0.4, 0.8, 1.2 }, Float:RAGE[] = { 0.0, 0.10, 0.20, 0.35 }, AGAIN[] = { 0, 15, 30, 45 }
new const EVADE[] = { 0, 10, 20, 30 }, Float:SPIKE[] = { 0.0, 0.10, 0.20, 0.30 }, Float:TRUE_[] = { 0.0, 0.10, 0.20, 0.35 }
new const NEEDS[] = { 0, 2, 5, 9, 14, 20, 27, 35, 44, 54 } // kills for levels 1 to 10
const FIRST_ULTIMATE = 6
const Float:REST = 18.0

new g_race[33] = { -1, ... }, g_kills[33], g_skill[33][4], g_next[33] = { -1, ... }
new Float:g_ready[33], Float:g_free[33], g_old[33], g_sprite, g_vault, g_ticks, bool:g_deep, g_first

public plugin_precache()
{
	precache_beam()
	g_sprite = precache_model("sprites/zerogxplode.spr")
}

public plugin_init()
{
	register_plugin("Other: Warcraft", "1.0", "Counter-Strike Nexon: Revived")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "damaged", 0, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_forward(FM_CmdStart, "command")
	register_clcmd("say race", "ask_race")
	register_clcmd("say /race", "ask_race")
	register_clcmd("say skills", "ask_skill")
	register_clcmd("say /skills", "ask_skill")
	g_first = create_cvar("csnz_warcraft_level", "1", _, "The level everybody begins with, 1 to 10") // (the host's console)
	g_vault = nvault_open("csnz_warcraft")
	set_task(0.2, "watch", 0, "", 0, "b")
}

public client_putinserver(id)
{
	g_race[id] = g_next[id] = -1
	g_ready[id] = g_free[id] = 0.0
}

public client_disconnected(id)
	save(id)

level(id)
{
	new l = 1
	while (l < sizeof NEEDS && g_kills[id] >= NEEDS[l])
		l++
	return l
}

points(id)
	return level(id) - g_skill[id][0] - g_skill[id][1] - g_skill[id][2] - g_skill[id][3]

// ---- what is kept from one match to the next: a person's kills and skills with each race

key(id, race, text[], len)
{
	new name[32]
	get_user_name(id, name, charsmax(name))
	formatex(text, len, "%d %s", race, name)
}

save(id)
{
	if (g_race[id] < 0 || is_user_bot(id) || g_vault == INVALID_HANDLE)
		return
	new k[48], v[48]
	key(id, g_race[id], k, charsmax(k))
	formatex(v, charsmax(v), "%d %d %d %d %d", g_kills[id], g_skill[id][0], g_skill[id][1], g_skill[id][2], g_skill[id][3])
	nvault_set(g_vault, k, v)
}

be(id, race)
{
	save(id)
	g_race[id] = race
	new least = NEEDS[clamp(get_pcvar_num(g_first), 1, sizeof NEEDS) - 1]
	g_kills[id] = 0
	arrayset(g_skill[id], 0, 4)
	if (is_user_bot(id))
	{
		// like the best person of the match, more or less
		new best = 0
		for (new i = 1; i <= MaxClients; i++)
			if (is_user_connected(i) && !is_user_bot(i) && g_race[i] >= 0)
				best = max(best, level(i))
		g_kills[id] = NEEDS[clamp(best - 1 + random_num(-1, 1), 0, sizeof NEEDS - 1)]
	}
	else if (g_vault != INVALID_HANDLE)
	{
		new k[48], v[48], n[5][8], when
		key(id, race, k, charsmax(k))
		if (nvault_lookup(g_vault, k, v, charsmax(v), when) && parse(v, n[0], 7, n[1], 7, n[2], 7, n[3], 7, n[4], 7) == 5)
		{
			g_kills[id] = max(0, str_to_num(n[0]))
			for (new i = 0; i < 4; i++)
				g_skill[id][i] = clamp(str_to_num(n[i + 1]), 0, i == 3 ? 1 : 3)
			if (points(id) < 0)
				arrayset(g_skill[id], 0, 4)
		}
	}
	g_kills[id] = max(g_kills[id], least)
}

// ---- choosing

public ask_race(id)
{
	new menu = menu_create("\yChoose your race", "race_chosen"), line[96]
	for (new i = 0; i < RACES; i++)
	{
		formatex(line, charsmax(line), "%s \d%s, %s, %s", RACE[i], SKILL[i][0], SKILL[i][1], SKILL[i][2])
		menu_additem(menu, line)
	}
	menu_display(id, menu)
	return PLUGIN_HANDLED
}

public race_chosen(id, menu, item)
{
	menu_destroy(menu)
	if (item < 0 || item >= RACES || !is_user_connected(id))
		return
	if (g_race[id] == item)
		return
	if (g_race[id] < 0 || !is_user_alive(id))
	{
		be(id, item)
		dress(id)
	}
	else
	{
		g_next[id] = item
		client_print_color(id, print_team_default, "^4[Warcraft]^1 You will be %s in your next life.", RACE[item])
	}
	if (points(id) > 0)
		ask_skill(id)
}

bool:can_learn(id, i)
	return points(id) > 0 && (i == 3 ? level(id) >= FIRST_ULTIMATE && !g_skill[id][3] : g_skill[id][i] < 3 && g_skill[id][i] * 2 < level(id))

public ask_skill(id)
{
	new race = g_race[id]
	if (race < 0)
		return ask_race(id)
	new line[128]
	formatex(line, charsmax(line), "\y%s, level %d. Skill points: %d", RACE[race], level(id), points(id))
	new menu = menu_create(line, "skill_chosen")
	for (new i = 0; i < 4; i++)
	{
		if (i == 3)
			formatex(line, charsmax(line), "%s%s %s\d(%s%s)", can_learn(id, i) ? "\w" : "\d", SKILL[race][i], g_skill[id][i] ? "\y* " : "", WHAT[race][i], level(id) < FIRST_ULTIMATE ? ", from level 6" : "")
		else
			formatex(line, charsmax(line), "%s%s \y%d/3 \d(%s)", can_learn(id, i) ? "\w" : "\d", SKILL[race][i], g_skill[id][i], WHAT[race][i])
		menu_additem(menu, line)
	}
	menu_display(id, menu)
	return PLUGIN_HANDLED
}

public skill_chosen(id, menu, item)
{
	menu_destroy(menu)
	if (item < 0 || item > 3 || !is_user_connected(id) || g_race[id] < 0)
		return
	if (can_learn(id, item))
	{
		g_skill[id][item]++
		save(id)
		dress(id)
	}
	if (points(id) > 0)
		ask_skill(id)
}

learn_alone(id)
	for (new tries = 0; tries < 40 && points(id) > 0; tries++)
	{
		new i = tries ? random(4) : 3
		if (can_learn(id, i))
			g_skill[id][i]++
	}

// ---- lives

public spawned(id)
{
	if (!is_user_alive(id))
		return
	rules(id, "Warcraft", "Kills give you levels, and levels give you skills. Say ^"race^" or ^"skills^" to change yours.")
	if (g_next[id] >= 0)
	{
		be(id, g_next[id])
		g_next[id] = -1
	}
	if (is_user_bot(id))
	{
		if (g_race[id] < 0)
			be(id, random(RACES))
		learn_alone(id)
	}
	else if (g_race[id] < 0)
		set_task(2.0, "ask_race", id)
	else if (points(id) > 0)
		set_task(1.0, "ask_skill", id)
	g_free[id] = 0.0
	set_task(0.2, "ready", id)
}

public ready(id)
	if (is_user_alive(id))
		dress(id)

dress(id)
{
	new race = g_race[id]
	if (race < 0 || !is_user_alive(id))
		return
	set_user_gravity(id, race == UNDEAD ? FLOAT_[g_skill[id][2]] : 1.0)
	if (race == HUMAN && g_skill[id][0])
		set_user_rendering(id, kRenderFxNone, 0, 0, 0, kRenderTransAlpha, SEEN[g_skill[id][0]])
	else
		set_user_rendering(id)
	if (race == HUMAN && get_user_health(id) >= 100)
		set_user_health(id, HEALTH[g_skill[id][1]])
}

public damaged(victim, inflictor, attacker, Float:damage, bits)
{
	if (g_deep || !(1 <= attacker <= MaxClients) || attacker == victim || g_race[attacker] < 0 || get_user_team(attacker) == get_user_team(victim))
		return HAM_IGNORED
	if (g_race[victim] == ELF && random(100) < EVADE[g_skill[victim][0]])
	{
		if (!is_user_bot(victim))
			tell(victim, 150, 255, 150, 0.62, 0.8, "Evaded!")
		return HAM_SUPERCEDE
	}
	new Float:more = 1.0
	switch (g_race[attacker])
	{
		case ORC:
		{
			if (g_skill[attacker][0] && random(100) < 15)
				more += CRIT[g_skill[attacker][0]]
			if (get_user_health(attacker) < 50)
				more += RAGE[g_skill[attacker][1]]
		}
		case ELF:
			more += TRUE_[g_skill[attacker][2]]
	}
	if (more == 1.0)
		return HAM_IGNORED
	SetHamParamFloat(4, damage * more)
	return HAM_HANDLED
}

public hurt(victim, inflictor, attacker, Float:damage, bits)
{
	if (g_deep || !(1 <= attacker <= MaxClients) || attacker == victim || !is_user_alive(attacker) || get_user_team(attacker) == get_user_team(victim))
		return
	if (g_race[attacker] == UNDEAD && get_user_health(attacker) < 100)
		set_user_health(attacker, min(100, get_user_health(attacker) + floatround(floatmin(damage, 100.0) * LEECH[g_skill[attacker][0]])))
	if (g_race[attacker] == HUMAN && is_user_alive(victim) && random(100) < STUN[g_skill[attacker][2]])
		hold(victim, 0.8)
	if (g_race[victim] == ELF && g_skill[victim][1])
	{
		g_deep = true
		ExecuteHamB(Ham_TakeDamage, attacker, victim, victim, damage * SPIKE[g_skill[victim][1]], DMG_GENERIC)
		g_deep = false
	}
}

public killed(victim, killer)
{
	set_user_rendering(victim)
	if (1 <= killer <= MaxClients && killer != victim && is_user_connected(killer) && g_race[killer] >= 0)
	{
		new before = level(killer)
		g_kills[killer]++
		if (level(killer) > before)
		{
			if (is_user_bot(killer))
				learn_alone(killer)
			else
			{
				tell(killer, 255, 220, 80, 0.28, 3.0, "Level %d!", level(killer))
				ask_skill(killer)
			}
		}
		save(killer)
	}
	if (g_race[victim] == UNDEAD && g_skill[victim][3])
	{
		new Float:at[3]
		pev(victim, pev_origin, at)
		blast_at(at, victim, g_sprite, 260.0, 110.0)
	}
	if (g_race[victim] == ORC && random(100) < AGAIN[g_skill[victim][2]])
		set_task(0.8, "again", victim)
}

public again(id)
	if (is_user_connected(id) && !is_user_alive(id) && 1 <= get_user_team(id) <= 2)
	{
		ExecuteHamB(Ham_CS_RoundRespawn, id)
		tell(id, 255, 160, 60, 0.3, 2.0, "Reincarnated!")
	}

// they can't walk for a moment
hold(id, Float:time)
{
	g_free[id] = get_gametime() + time
	set_user_maxspeed(id, 1.0)
	set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
}

// ---- ultimates

public command(id, uc)
{
	if (!is_user_alive(id) || is_user_bot(id))
		return
	new buttons = get_uc(uc, UC_Buttons)
	if ((buttons & ~g_old[id]) & IN_USE)
		ultimate(id)
	g_old[id] = buttons
}

ultimate(id)
{
	new race = g_race[id], Float:now = get_gametime()
	if (race <= UNDEAD || !g_skill[id][3] || now < g_ready[id])
		return
	if (race == HUMAN)
	{
		if (blink(id, 700.0))
			g_ready[id] = now + REST * 0.5
		return
	}
	new foe = foe_in_sight(id, race == ORC ? 1200.0 : 900.0)
	if (!foe)
		return
	g_ready[id] = now + REST
	new Float:a[3], Float:b[3], color[3]
	color = race == ORC ? { 120, 160, 255 } : { 90, 200, 60 }
	pev(id, pev_origin, a)
	for (new jumps = 0; jumps < (race == ORC ? 3 : 1) && foe; jumps++) // the lightning goes on to somebody near
	{
		pev(foe, pev_origin, b)
		beam(0, a, b, color, 6, 35, 255)
		if (race == ORC)
		{
			new was = foe
			foe = 0
			g_deep = true
			ExecuteHamB(Ham_TakeDamage, was, id, id, 50.0 - 12.0 * jumps, DMG_SHOCK)
			g_deep = false
			new Float:c[3]
			FOR_ALIVE(o)
			{
				pev(o, pev_origin, c)
				if (o != was && get_user_team(o) != get_user_team(id) && get_distance_f(b, c) < 400.0)
					foe = o
			}
			a = b
		}
		else
		{
			hold(foe, 3.0)
			circle(0, b, 30.0, color, 8, 30)
			if (!is_user_bot(foe))
				tell(foe, 90, 200, 60, 0.3, 2.5, "Roots hold you!")
		}
	}
}

public watch()
{
	g_ticks++
	new Float:now = get_gametime(), Float:speed
	FOR_ALIVE(id)
	{
		if (g_free[id] > 0.0)
		{
			if (now >= g_free[id])
			{
				g_free[id] = 0.0
				ExecuteHamB(Ham_CS_Player_ResetMaxSpeed, id)
			}
			else
				set_user_maxspeed(id, 1.0)
		}
		else if (g_race[id] == UNDEAD && g_skill[id][1])
		{
			speed = get_user_maxspeed(id)
			if (speed > 1.0 && speed < RUN[g_skill[id][1]])
				set_user_maxspeed(id, RUN[g_skill[id][1]])
		}
		if (is_user_bot(id) && g_ticks % 10 == id % 10)
			ultimate(id)
	}
	if (g_ticks % 5)
		return
	new line[96]
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_alive(id) || is_user_bot(id) || g_race[id] < 0)
			continue
		new l = level(id)
		line[0] = 0
		if (g_skill[id][3] && g_race[id] != UNDEAD)
		{
			if (now < g_ready[id])
				formatex(line, charsmax(line), "   %s in %d", SKILL[g_race[id]][3], floatround(g_ready[id] - now, floatround_ceil))
			else
				formatex(line, charsmax(line), "   E: %s", SKILL[g_race[id]][3])
		}
		if (l < sizeof NEEDS)
			tell(id, 255, 220, 80, 0.08, 1.2, "%s   level %d (%d/%d)%s", RACE[g_race[id]], l, g_kills[id], NEEDS[l], line)
		else
			tell(id, 255, 220, 80, 0.08, 1.2, "%s   level %d%s", RACE[g_race[id]], l, line)
	}
}
