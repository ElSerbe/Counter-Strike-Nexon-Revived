// A first mode for the "Other" section. Moon Pistols: low gravity, a USP for everybody, and a headshot counts as two kills.
// Explained line by line in docs/plugins-tutorial.md. Free to copy (GPL 3 or later).
// It's in the mode list because of this line in a file called configs/modes-mine.txt:
//   my_first_mode | 2 | Moon Pistols | Low gravity and a USP. A headshot counts as two kills. | 23
#include <csnz_modes>

new const WEAPONS[][] = { "weapon_knife", "weapon_usp" }
new bool:g_head[33] // the last hit this player took was in the head

public plugin_init()
{
	register_plugin("Other: Moon Pistols", "1.0", "your name")
	own_weapons() // no shop and no money, and the AI players don't buy: the mode hands out the weapons
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TraceAttack, "player", "hit", 0, true) // 0: before the damage is done
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	set_task(0.5, "watch", 0, "", 0, "b") // "b": again and again, twice a second
}

public spawned(id)
{
	if (!is_user_alive(id)) // (it's called when somebody joins, too)
		return
	set_user_gravity(id, 0.4)
	rules(id, "Moon Pistols", "Low gravity and a USP. A headshot counts as two kills.")
}

// everybody has what the list says and nothing else, and never runs out of bullets
public watch()
	FOR_ALIVE(id)
	{
		if (keep_weapons(id, WEAPONS, sizeof WEAPONS))
			engclient_cmd(id, "weapon_usp")
		cs_set_user_bpammo(id, CSW_USP, 100)
	}

public hit(victim, attacker, Float:damage, Float:direction[3], trace, bits)
	g_head[victim] = get_tr2(trace, TR_iHitgroup) == HIT_HEAD

public killed(victim, killer)
	if (1 <= killer <= MaxClients && killer != victim && is_user_connected(killer) && g_head[victim])
	{
		add_frags(killer, 1)
		tell(killer, 120, 200, 255, 0.62, 1.5, "Headshot! +1")
	}
