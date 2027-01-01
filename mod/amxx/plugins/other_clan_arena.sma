// Clan Arena (from Quake): one life a round, everybody with the same arsenal, plenty of health and armour, and nothing to buy or
// pick up. The side with somebody left wins the round.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_rounds>

new const ARMS[][] = { "weapon_knife", "weapon_deagle", "weapon_m4a1", "weapon_awp", "weapon_m3", "weapon_hegrenade" }
const HEALTH = 200
const ARMOR = 100
new Float:g_done[33] // the damage of each one in the round

public plugin_init()
{
	register_plugin("Other: Clan Arena", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	bots_ready()
	rounds_begin("Clan Arena", 5, 150, 7)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt_after", 1, true)
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

public round_roles()
	arrayset(g_done, 0.0, sizeof g_done)

public round_arm(id)
{
	rules(id, "Clan Arena", "One life, and everybody has the same: M4A1, AWP, shotgun, pistol and a grenade, with 200 health. The last side standing wins.")
	keep_weapons(id, ARMS, sizeof ARMS)
	cs_set_user_bpammo(id, CSW_DEAGLE, 35)
	cs_set_user_bpammo(id, CSW_M4A1, 90)
	cs_set_user_bpammo(id, CSW_AWP, 20)
	cs_set_user_bpammo(id, CSW_M3, 32)
	set_user_health(id, HEALTH)
	set_pev(id, pev_max_health, float(HEALTH))
	cs_set_user_armor(id, ARMOR, CS_ARMOR_VESTHELM)
	engclient_cmd(id, "weapon_m4a1")
	calm(id, g_roundState != R_PLAY)
}

public round_go()
{
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id))
			calm(id, false)
	tell(0, 255, 90, 60, 0.3, 1.5, "FIGHT!")
	client_cmd(0, "spk buttons/bell1")
}

// (nobody is hurt while they get ready, nor after the round)
public hurt(victim, with, attacker, Float:damage, bits)
	return g_roundState == R_PLAY || g_roundState == R_GATHER ? HAM_IGNORED : HAM_SUPERCEDE

public hurt_after(victim, with, attacker, Float:damage, bits)
{
	if (g_roundState == R_PLAY && 1 <= attacker <= MaxClients && attacker != victim && is_user_connected(attacker) && get_user_team(attacker) != get_user_team(victim))
		g_done[attacker] += floatmin(damage, float(HEALTH))
}

public round_second(left)
{
	new t = count_side(1, true), ct = count_side(2, true)
	bots_close_in(left < 60 ? 32 : 2) // (in the last minute nobody waits any more)
	if (!t || !ct)
		ends(t, ct)
}

public round_late()
{
	new t = count_side(1, true), ct = count_side(2, true)
	if (t == ct) // (the same number: the health that each side has left)
	{
		t = ct = 0
		FOR_ALIVE(id)
			if (get_user_team(id) == 1)
				t += get_user_health(id)
			else if (get_user_team(id) == 2)
				ct += get_user_health(id)
	}
	ends(t, ct)
}

ends(t, ct)
{
	new best, name[32], winner = t == ct ? 0 : t > ct ? 1 : 2
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && g_done[id] > 0.0 && (!best || g_done[id] > g_done[best]))
			best = id
	if (best)
		get_user_name(best, name, charsmax(name))
	else
		copy(name, charsmax(name), "Nobody")
	round_over(winner, "%s^nMost damage: %s, %d", winner == 1 ? "The Terrorists win the round." : winner == 2 ? "The Counter-Terrorists win the round." : "Nobody wins the round.", name, best ? floatround(g_done[best]) : 0)
}

public round_look(id, line[], len)
	formatex(line, len, "Terrorists: %d   Counter-Terrorists: %d^nYour damage: %d", count_side(1, true), count_side(2, true), floatround(g_done[id]))
