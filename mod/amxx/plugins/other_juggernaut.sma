// Juggernaut: one player is much tougher than the rest. Who kills them is the next one.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

new const WEAPONS[][] = { "weapon_knife", "weapon_m249" }
new g_who, Float:g_full, g_ticks

public plugin_init()
{
	register_plugin("Other: Juggernaut", "1.0", "Counter-Strike Nexon: Revived")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "damaged", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	bots_ready()
	set_task(1.0, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

// the AI players: most of them go after the Juggernaut, who is worth more than anybody; the rest as in any deathmatch. And the
// Juggernaut, if it's one of them, goes at whoever is nearest: standing still is for the weak
bots()
{
	new Float:at[3], Float:me[3], Float:best = 1.0e9, foe
	pev(g_who, pev_origin, at)
	FOR_ALIVE(id)
	{
		if (id == g_who)
			continue
		pev(id, pev_origin, me)
		new Float:away = get_distance_f(me, at)
		if (away < best)
			best = away, foe = id
		if (!is_user_bot(id))
		{
			if (id != g_who)
				mark_player(id, 0, g_who, { 255, 90, 40 }, 2, "Juggernaut")
			continue
		}
		if ((id + g_ticks / 25) % 4) // (three of four, by turns)
			bot_goal(id, at, 350.0, 0)
		else
			bot_free(id)
	}
	if (is_user_bot(g_who) && foe)
	{
		pev(foe, pev_origin, me)
		bot_goal(g_who, me, 200.0, 0)
	}
}

public client_disconnected(id)
	if (id == g_who)
		g_who = 0

public spawned(id)
{
	if (!is_user_alive(id))
		return
	rules(id, "Juggernaut", "One player has far more health. Kill the Juggernaut and you become the next one.")
	if (id == g_who) // (the game spawns everybody again when the match starts, and gives them 100 health right after this)
		set_task(0.1, "again", id)
}

public again(id)
	if (id == g_who && is_user_alive(id))
		make(id)

make(id)
{
	g_who = id
	g_full = 500.0 + 150.0 * get_playersnum()
	set_user_health(id, floatround(g_full))
	cs_set_user_armor(id, 100, CS_ARMOR_VESTHELM)
	arm(id)
	set_user_rendering(id, kRenderFxGlowShell, 255, 60, 20, kRenderNormal, 20)
	new name[32]
	get_user_name(id, name, charsmax(name))
	tell(0, 255, 90, 40, 0.24, 4.0, "%s is the Juggernaut!", name)
}

arm(id)
	if (keep_weapons(id, WEAPONS, sizeof WEAPONS))
	{
		cs_set_user_bpammo(id, CSW_M249, 200)
		engclient_cmd(id, "weapon_m249")
	}

public damaged(victim, inflictor, attacker, Float:damage, bits)
{
	if (attacker != g_who || victim == attacker || !g_who)
		return HAM_IGNORED
	SetHamParamFloat(4, damage * 1.3)
	return HAM_HANDLED
}

public killed(victim, attacker)
{
	if (victim == g_who)
	{
		set_user_rendering(victim)
		g_who = 0
		if (1 <= attacker <= MaxClients && attacker != victim && is_user_alive(attacker))
		{
			set_user_frags(attacker, get_user_frags(attacker) + 4)
			make(attacker)
		}
	}
	else if (attacker == g_who && g_who && is_user_alive(g_who))
		set_user_health(g_who, min(floatround(g_full), get_user_health(g_who) + 100))
}

public watch()
{
	if (g_who && !is_user_alive(g_who))
		g_who = 0
	if (!g_who)
	{
		new who[32], num
		get_players(who, num, "a")
		if (num > 1)
			make(who[random(num)])
		return
	}
	arm(g_who)
	cs_set_user_bpammo(g_who, CSW_M249, 200)
	if (++g_ticks % 2)
		bots()
	new name[32]
	get_user_name(g_who, name, charsmax(name))
	tell(0, 255, 120, 70, 0.08, 1.2, "Juggernaut: %s   %d", name, get_user_health(g_who))
}
