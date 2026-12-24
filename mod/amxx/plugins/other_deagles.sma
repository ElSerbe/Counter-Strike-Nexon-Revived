// Deagles: only the Desert Eagle, and all the ammunition you want.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>

new const WEAPONS[][] = { "weapon_knife", "weapon_deagle" }

public plugin_init()
{
	register_plugin("Other: Deagles", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	set_task(0.5, "watch", 0, "", 0, "b")
}

public spawned(id)
	if (is_user_alive(id))
		rules(id, "Deagles", "Only the Desert Eagle, with all the ammunition you want. Make it count.")

public watch()
	FOR_ALIVE(id)
	{
		if (keep_weapons(id, WEAPONS, sizeof WEAPONS))
			engclient_cmd(id, "weapon_deagle")
		cs_set_user_bpammo(id, CSW_DEAGLE, 35)
	}
