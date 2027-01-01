// Boxes and the weapons in them, for the modes where you find yours (Counter-Strike Nexon: Revived, GPL 3 or later).
// They call precache_box() in plugin_precache, have csnz_modes included first, and tell a box of theirs by its pev_iuser4.
#if defined _csnz_loot_included
	#endinput
#endif
#define _csnz_loot_included

new const LOOT[][] = { "weapon_m4a1", "weapon_ak47", "weapon_mp5", "weapon_p90", "weapon_famas", "weapon_galil", "weapon_xm1014", "weapon_m3", "weapon_awp", "weapon_scout", "weapon_sg552", "weapon_aug", "weapon_m249" }

new Float:g_spots[48][3], g_nspots, g_model[64]

stock precache_box()
{
	copy(g_model, charsmax(g_model), "models/w_weaponbox.mdl")
	precache_model(g_model)
}

// ---- one of these weapons at a time

stock bool:is_loot(const name[])
{
	for (new i = 0; i < sizeof LOOT; i++)
		if (equal(LOOT[i], name))
			return true
	return false
}

stock bool:carries_loot(id)
{
	for (new i = 0; i < sizeof LOOT; i++)
		if (user_has_weapon(id, get_weaponid(LOOT[i])))
			return true
	return false
}

stock loot(id, const name[])
{
	for (new i = 0; i < sizeof LOOT; i++) // (one at a time)
		if (user_has_weapon(id, get_weaponid(LOOT[i])))
		{
			engclient_cmd(id, "weapon_knife")
			ham_strip(id, LOOT[i])
		}
	give_item(id, name)
	new gun = get_weaponid(name)
	cs_set_user_bpammo(id, gun, gun == CSW_AWP || gun == CSW_SCOUT ? 20 : gun == CSW_M3 || gun == CSW_XM1014 ? 24 : 90)
	engclient_cmd(id, name)
	tell(id, 120, 255, 120, 0.62, 2.0, "%s", name[7])
}

stock ham_strip(id, const name[])
{
	new e = weapon_of(id, name)
	if (!e)
		return
	ExecuteHamB(Ham_Weapon_RetireWeapon, e)
	if (ExecuteHamB(Ham_RemovePlayerItem, id, e))
	{
		user_has_weapon(id, get_weaponid(name), 0)
		ExecuteHamB(Ham_Item_Kill, e)
	}
}

// ---- boxes

// places people have walked through, some way from each other: a crate can stand there
stock remember()
{
	new Float:at[3]
	FOR_ALIVE(id)
	{
		if (!(pev(id, pev_flags) & FL_ONGROUND) || (pev(id, pev_flags) & FL_DUCKING))
			continue
		pev(id, pev_origin, at)
		new bool:known
		for (new i = 0; i < min(g_nspots, sizeof g_spots) && !known; i++)
			known = get_distance_f(at, g_spots[i]) < 250.0
		if (!known)
			g_spots[g_nspots++ % sizeof g_spots] = at
	}
}

// (somebody opens it by touching it: FM_Touch, or by how near they are)
stock box_at(const Float:at[3], kind, const color[3])
{
	new e = engfunc(EngFunc_CreateNamedEntity, engfunc(EngFunc_AllocString, "info_target"))
	if (!pev_valid(e))
		return 0
	engfunc(EngFunc_SetModel, e, g_model)
	// (never wider than 32: from there the engine moves it with the hull for big things, which in many places begins inside the floor,
	// and a third of the boxes sank slowly through it)
	engfunc(EngFunc_SetSize, e, Float:{ -16.0, -16.0, 0.0 }, Float:{ 16.0, 16.0, 24.0 })
	set_pev(e, pev_solid, SOLID_TRIGGER)
	set_pev(e, pev_movetype, MOVETYPE_TOSS)
	set_pev(e, pev_iuser4, kind)
	look_of(e, kRenderFxGlowShell, color, kRenderNormal, 12)
	engfunc(EngFunc_SetOrigin, e, at)
	return e
}
