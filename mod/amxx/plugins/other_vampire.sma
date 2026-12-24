// Vampire: the damage you do heals you.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>

const MOST = 200

public plugin_init()
{
	register_plugin("Other: Vampire", "1.0", "Counter-Strike Nexon: Revived")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "damaged", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
}

public spawned(id)
	if (is_user_alive(id))
		rules(id, "Vampire", "Half of the damage you do heals you, up to 200. A kill heals 25 more.")

heal(id, amount)
{
	new now = get_user_health(id)
	if (now < MOST)
		set_user_health(id, min(MOST, now + amount))
}

public damaged(victim, inflictor, attacker, Float:damage, bits)
	if (1 <= attacker <= MaxClients && attacker != victim && is_user_alive(attacker) && get_user_team(attacker) != get_user_team(victim))
		heal(attacker, floatround(floatmin(damage, 100.0) * 0.5))

public killed(victim, attacker)
	if (1 <= attacker <= MaxClients && attacker != victim && is_user_alive(attacker))
	{
		heal(attacker, 25)
		tell(attacker, 255, 60, 60, 0.62, 1.2, "+25")
	}
