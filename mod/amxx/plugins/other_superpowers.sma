// Superpowers: everybody has a power, and another one in the next life.
// Inspired by the SuperHero mod and by Loner-Strike (https://github.com/jamesontucker/Loner-Strike); none of their code is here.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>

enum { SPEED, MOON, HEAL, GHOST, TANK, FURY, THORNS, ENDLESS, BLAST, FLYER, BLINK }
new const NAMES[][] = { "Speedster", "Moonwalker", "Regeneration", "Ghost", "Tank", "Berserker", "Thorns", "Endless Ammo", "Human Bomb", "Double Jumper", "Blinker" }
new const WHAT[][] = { "You run much faster.", "You jump very high.", "Your wounds close by themselves.", "You are almost invisible.", "Far more health and armor.",
	"The less health you have, the more damage you do.", "Whoever hurts you is hurt too.", "You never have to reload.", "You blow up when you die.",
	"Press jump again in the air.", "Press E (use) to jump through the air to where you look." }

new Float:g_think[33], g_power[33], g_sprite, bool:g_jumped[33], g_old[33], Float:g_ready[33], g_clip[33], g_gun[33], g_ticks

public plugin_precache()
	g_sprite = precache_model("sprites/zerogxplode.spr")

public plugin_init()
{
	register_plugin("Other: Superpowers", "1.0", "Counter-Strike Nexon: Revived")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "damaged", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_forward(FM_CmdStart, "command")
	set_task(0.2, "watch", 0, "", 0, "b")
}

public spawned(id)
{
	if (!is_user_alive(id))
		return
	rules(id, "Superpowers", "Everybody has a power, and another one in the next life.")
	new old = g_power[id]
	do
		g_power[id] = random(sizeof NAMES)
	while (g_power[id] == old)
	set_task(0.2, "ready", id)
}

public ready(id) // (the game gives them 100 health and their gravity after the spawn)
{
	if (!is_user_alive(id))
		return
	new power = g_power[id]
	set_user_gravity(id, power == MOON ? 0.4 : 1.0)
	if (power == TANK)
	{
		set_user_health(id, 220)
		cs_set_user_armor(id, 200, CS_ARMOR_VESTHELM)
	}
	if (power == GHOST)
		set_user_rendering(id, kRenderFxNone, 0, 0, 0, kRenderTransAlpha, 25)
	else
		set_user_rendering(id)
	g_ready[id] = 0.0
	if (!is_user_bot(id))
	{
		tell(id, 255, 220, 80, 0.3, 5.0, "%s^n%s", NAMES[power], WHAT[power])
		client_print_color(id, print_team_default, "^4[%s]^1 %s", NAMES[power], WHAT[power])
	}
}

public damaged(victim, inflictor, attacker, Float:damage, bits)
{
	if (!(1 <= attacker <= MaxClients) || attacker == victim || get_user_team(attacker) == get_user_team(victim))
		return HAM_IGNORED
	static bool:back
	if (g_power[victim] == THORNS && !back && is_user_alive(attacker))
	{
		back = true
		ExecuteHamB(Ham_TakeDamage, attacker, victim, victim, damage * 0.4, DMG_GENERIC)
		back = false
	}
	if (g_power[attacker] != FURY || back)
		return HAM_IGNORED
	SetHamParamFloat(4, damage * (1.1 + float(max(0, 100 - get_user_health(attacker))) / 70.0))
	return HAM_HANDLED
}

public killed(victim)
{
	set_user_rendering(victim)
	if (g_power[victim] == BLAST)
	{
		g_power[victim] = -1
		new Float:at[3]
		pev(victim, pev_origin, at)
		blast_at(at, victim, g_sprite, 280.0, 130.0)
	}
}

public watch()
{
	g_ticks++
	FOR_ALIVE(id)
	{
		switch (g_power[id])
		{
			case SPEED:
				if (1.0 < get_user_maxspeed(id) < 370.0)
					set_user_maxspeed(id, 370.0)
			case HEAL:
				if (g_ticks % 5 == 0 && get_user_health(id) < 100)
					set_user_health(id, min(100, get_user_health(id) + 7))
			case MOON:
				if (get_user_gravity(id) > 0.4)
					set_user_gravity(id, 0.4)
			case GHOST:
				if (pev(id, pev_rendermode) != kRenderTransAlpha)
					set_user_rendering(id, kRenderFxNone, 0, 0, 0, kRenderTransAlpha, 25)
			case ENDLESS:
				endless(id)
		}
	}
	if (g_ticks % 5)
		return
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_alive(id) && !is_user_bot(id) && g_power[id] >= 0)
		{
			new Float:left = g_ready[id] - get_gametime()
			if (g_power[id] == BLINK && left > 0.0)
				tell(id, 255, 220, 80, 0.08, 1.2, "%s   ready in %d", NAMES[g_power[id]], floatround(left, floatround_ceil))
			else
				tell(id, 255, 220, 80, 0.08, 1.2, "%s", NAMES[g_power[id]])
		}
}

endless(id)
{
	new name[32], gun = get_user_weapon(id)
	if (gun == CSW_KNIFE || gun == CSW_HEGRENADE || gun == CSW_FLASHBANG || gun == CSW_SMOKEGRENADE || gun == CSW_C4 || !get_weaponname(gun, name, charsmax(name)))
		return
	new e = weapon_of(id, name)
	if (!e)
		return
	new clip = cs_get_weapon_ammo(e)
	if (g_gun[id] != gun)
		g_gun[id] = gun, g_clip[id] = clip
	if (clip > g_clip[id])
		g_clip[id] = clip
	else if (clip >= 0 && clip < g_clip[id])
		cs_set_weapon_ammo(e, g_clip[id])
}

// the two powers that have to be used, for an AI player: the second jump makes it hard to hit, and gets it out of low places; the
// jump through the air takes it away when it's losing, closer when its enemy is far, and along its way when nobody is about
alone(id, uc)
{
	new Float:now = get_gametime()
	if (g_power[id] == FLYER)
	{
		new Float:going[3]
		pev(id, pev_velocity, going)
		if (pev(id, pev_flags) & FL_ONGROUND)
		{
			g_jumped[id] = false
			if (now < g_think[id])
				return
			g_think[id] = now + random_float(1.2, 3.5)
			if (foe_in_sight(id, 900.0) && going[0] * going[0] + going[1] * going[1] > 80.0 * 80.0)
				set_uc(uc, UC_Buttons, get_uc(uc, UC_Buttons) | IN_JUMP)
		}
		else if (!g_jumped[id] && going[2] < 40.0 && going[2] > -200.0 && pev(id, pev_movetype) == MOVETYPE_WALK)
		{
			going[2] = 320.0
			set_pev(id, pev_velocity, going)
			g_jumped[id] = true
		}
		return
	}
	if (now < g_think[id] || now < g_ready[id])
		return
	g_think[id] = now + 0.5
	new foe = foe_in_sight(id, 1800.0), bool:done
	if (foe)
	{
		new Float:me[3], Float:at[3], Float:view[3]
		pev(id, pev_origin, me)
		pev(foe, pev_origin, at)
		pev(id, pev_v_angle, view)
		new Float:away = get_distance_f(me, at), Float:turn = floatatan2(at[1] - me[1], at[0] - me[0], degrees) - view[1]
		if (get_user_health(id) < 45)
			done = blink(id, 600.0, turn + 180.0 + random_float(-50.0, 50.0))
		else if (away > 800.0)
			done = blink(id, 500.0, turn + random_float(-20.0, 20.0))
		else if (random(3) == 0) // (to a side, out of the enemy's sight)
			done = blink(id, 260.0, turn + (random(2) ? 90.0 : -90.0))
	}
	else if (random(6) == 0)
		done = blink(id, 450.0, 0.1)
	if (done)
		g_ready[id] = now + 5.0
}

public command(id, uc)
{
	if (!is_user_alive(id) || g_power[id] < FLYER)
		return
	if (is_user_bot(id))
	{
		alone(id, uc)
		return
	}
	new buttons = get_uc(uc, UC_Buttons), pressed = buttons & ~g_old[id]
	g_old[id] = buttons
	if (g_power[id] == FLYER)
	{
		if (pev(id, pev_flags) & FL_ONGROUND)
			g_jumped[id] = false
		else if ((pressed & IN_JUMP) && !g_jumped[id])
		{
			new Float:going[3]
			pev(id, pev_velocity, going)
			going[2] = 320.0
			set_pev(id, pev_velocity, going)
			g_jumped[id] = true
		}
	}
	else if ((pressed & IN_USE) && get_gametime() >= g_ready[id] && blink(id, 600.0))
		g_ready[id] = get_gametime() + 5.0
}
