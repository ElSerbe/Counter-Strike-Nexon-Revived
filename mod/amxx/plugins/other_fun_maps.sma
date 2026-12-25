// Fun Maps: the fun_ maps with their own games, guns and secrets. You come in with a knife, the rest is in the map; falls don't
// kill, and who dies is back at once.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>

new const ONES[][] = { "weapon_knife" }

public plugin_init()
{
	register_plugin("Other: Fun Maps", "1.0", "Counter-Strike Nexon: Revived")
	one_side()
	own_weapons()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
}

public spawned(id)
{
	if (!is_user_alive(id))
		return
	rules(id, "Fun Maps", "Look around: the guns and the games are in the map.")
	set_task(0.3, "arm", id)
}

public arm(id)
	if (is_user_alive(id))
		keep_weapons(id, ONES, sizeof ONES)

public hurt(id, by, who, Float:damage, bits)
	return bits & DMG_FALL ? HAM_SUPERCEDE : HAM_IGNORED
