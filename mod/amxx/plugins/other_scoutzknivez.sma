// Scouts & Knives: only the Scout and the knife, and low gravity.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>

new const WEAPONS[][] = { "weapon_knife", "weapon_scout" }

public plugin_init()
{
	register_plugin("Other: Scouts & Knives", "1.0", "Counter-Strike Nexon: Revived")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	own_weapons()
	set_task(0.5, "watch", 0, "", 0, "b")
}

public spawned(id)
	if (is_user_alive(id))
		rules(id, "Scouts & Knives", "Only Scouts and knives, with low gravity. You can shoot well in the air.")

public watch()
	FOR_ALIVE(id)
	{
		if (keep_weapons(id, WEAPONS, sizeof WEAPONS))
			engclient_cmd(id, "weapon_scout")
		if (cs_get_user_bpammo(id, CSW_SCOUT) < 30)
			cs_set_user_bpammo(id, CSW_SCOUT, 90)
		if (get_user_gravity(id) != 0.35)
			set_user_gravity(id, 0.35)
	}
