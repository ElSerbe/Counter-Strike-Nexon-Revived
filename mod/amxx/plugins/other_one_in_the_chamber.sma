// One in the Chamber: a Desert Eagle with one round. A hit kills, and a kill gives another round.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <csnz_bots>

new const WEAPONS[][] = { "weapon_knife", "weapon_deagle" }
new g_rounds[33] // what each one may have in the magazine

public plugin_init()
{
	register_plugin("Other: One in the Chamber", "1.0", "Counter-Strike Nexon: Revived")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	own_weapons()
	bots_aim("sure 1100 hunt") // (one round: they don't throw it away, and without it they go with the knife)
	RegisterHam(Ham_TakeDamage, "player", "damaged", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	set_task(0.4, "watch", 0, "", 0, "b")
}

public spawned(id)
{
	if (!is_user_alive(id))
		return
	g_rounds[id] = 1
	rules(id, "One in the Chamber", "One round, one kill. Each kill gives you another round.")
}

public damaged(victim, inflictor, attacker, Float:damage, bits)
{
	if (!(1 <= attacker <= MaxClients) || attacker == victim)
		return HAM_IGNORED
	SetHamParamFloat(4, get_user_weapon(attacker) == CSW_DEAGLE ? 1000.0 : 60.0)
	return HAM_HANDLED
}

public killed(victim, attacker)
{
	if (!(1 <= attacker <= MaxClients) || attacker == victim || !is_user_alive(attacker))
		return
	new e = weapon_of(attacker, "weapon_deagle")
	if (e)
	{
		g_rounds[attacker] = cs_get_weapon_ammo(e) + 1
		cs_set_weapon_ammo(e, g_rounds[attacker])
	}
	tell(attacker, 120, 255, 120, 0.62, 1.2, "+1 round")
}

public watch()
{
	FOR_ALIVE(id)
	{
		new bool:fresh = keep_weapons(id, WEAPONS, sizeof WEAPONS), e = weapon_of(id, "weapon_deagle")
		if (!e)
			continue
		new clip = cs_get_weapon_ammo(e)
		if (fresh || clip > g_rounds[id])
			cs_set_weapon_ammo(e, g_rounds[id])
		else
			g_rounds[id] = clip // (fired)
		if (cs_get_user_bpammo(id, CSW_DEAGLE))
			cs_set_user_bpammo(id, CSW_DEAGLE, 0)
	}
}
