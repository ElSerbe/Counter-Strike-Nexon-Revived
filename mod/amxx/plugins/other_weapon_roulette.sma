// Weapon Roulette: everyone has the same gun, and every half a minute it's another one out of all the game's.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>

const EVERY = 30
new g_weapons[2][32], g_left

public plugin_init()
{
	register_plugin("Other: Weapon Roulette", "1.0", "Counter-Strike Nexon: Revived")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	own_weapons()
	g_weapons[0] = "weapon_knife"
	draw()
	set_task(1.0, "watch", 0, "", 0, "b")
}

public spawned(id)
	if (is_user_alive(id))
		rules(id, "Weapon Roulette", "Everyone has the same gun. Every 30 seconds it changes for another one.")

// guns only: the list says which ones the shop sells as pistols, shotguns, machine guns and rifles
draw()
{
	g_left = EVERY
	new path[128], line[64], id[8], name[32], kind[8], found
	get_localinfo("amxx_datadir", path, charsmax(path))
	add(path, charsmax(path), "/csnz_weapons.txt")
	new f = fopen(path, "rt")
	while (f && !feof(f))
	{
		fgets(f, line, charsmax(line))
		if (parse(line, id, charsmax(id), name, charsmax(name), kind, charsmax(kind)) == 3 && equal(kind, "gun") && !random(++found))
			copy(g_weapons[1], charsmax(g_weapons[]), name)
	}
	if (f)
		fclose(f)
	if (!found)
		g_weapons[1] = "weapon_ak47"
}

public watch()
{
	new bool:changed = --g_left <= 0
	if (changed)
		draw()
	new gun = get_weaponid(g_weapons[1])
	FOR_ALIVE(id)
	{
		if (keep_weapons(id, g_weapons, sizeof g_weapons))
			engclient_cmd(id, g_weapons[1])
		if (gun && cs_get_user_bpammo(id, gun) < 90)
			cs_set_user_bpammo(id, gun, 200)
	}
	if (changed)
		tell(0, 120, 200, 255, 0.24, 3.0, "New weapon!")
	else if (g_left <= 3)
		tell(0, 120, 200, 255, 0.24, 0.9, "New weapon in %d", g_left)
}
