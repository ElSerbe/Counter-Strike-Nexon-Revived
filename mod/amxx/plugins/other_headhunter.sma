// Headhunter: a hit in the head kills, anywhere else it does little.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <csnz_bots>

new bool:g_head[33] // the last hit was in the head

public plugin_init()
{
	register_plugin("Other: Headhunter", "1.0", "Counter-Strike Nexon: Revived")
	bots_aim("head 0.75")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TraceAttack, "player", "hit", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
}

public spawned(id)
{
	g_head[id] = false
	if (is_user_alive(id))
		rules(id, "Headhunter", "A hit in the head kills. Anywhere else it does a quarter of its damage. A headshot gives you 30 health back.")
}

public hit(victim, attacker, Float:damage, Float:direction[3], trace, bits)
{
	if (!(1 <= attacker <= MaxClients) || attacker == victim)
		return HAM_IGNORED
	g_head[victim] = get_tr2(trace, TR_iHitgroup) == HIT_HEAD
	SetHamParamFloat(3, g_head[victim] ? 1000.0 : damage * 0.25)
	return HAM_HANDLED
}

public killed(victim, attacker)
{
	if (!(1 <= attacker <= MaxClients) || attacker == victim || !is_user_alive(attacker) || !g_head[victim])
		return
	set_user_health(attacker, min(150, get_user_health(attacker) + 30))
	tell(attacker, 255, 220, 80, 0.62, 1.2, "Headshot! +30")
}
