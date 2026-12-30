// Instagib (from Quake and Unreal Tournament): a gun whose ray kills with one hit, wherever it hits, goes exactly where the crosshair is and
// needs no reload. Kills without dying in between are announced.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>

new const WEAPONS[][] = { "weapon_knife", "weapon_scout" }
new const COLORS[3][3] = { { 220, 220, 220 }, { 255, 80, 50 }, { 80, 150, 255 } }
new const STREAKS[][] = { "", "", "", "Killing spree", "", "Rampage", "", "", "Dominating", "", "", "", "Unstoppable" }
const Float:WAIT = 0.9 // seconds between shots
new g_streak[33], bool:g_ray

public plugin_precache()
	precache_beam()

public plugin_init()
{
	register_plugin("Other: Instagib", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Weapon_PrimaryAttack, "weapon_scout", "shot", 1)
	set_task(0.5, "watch", 0, "", 0, "b")
}

public plugin_end()
	forget_all()

public spawned(id)
	if (is_user_alive(id))
	{
		g_streak[id] = 0
		rules(id, "Instagib", "One hit kills, wherever it hits. The ray goes exactly where your crosshair is, and never runs out.")
	}

// the weapon's own bullet does nothing: the ray does
public hurt(victim, with, attacker, Float:damage, bits)
{
	if (g_ray || !(1 <= attacker <= MaxClients) || attacker == victim || !(bits & DMG_BULLET))
		return HAM_IGNORED
	return HAM_SUPERCEDE
}

public shot(gun)
{
	new id = pev_valid(gun) == 2 ? pev(gun, pev_owner) : 0
	if (!(1 <= id <= MaxClients) || !is_user_alive(id) || cs_get_weapon_ammo(gun) >= 10) // (it had nothing to shoot, or hasn't)
		return
	cs_set_weapon_ammo(gun, 10)
	set_ent_data_float(gun, "CBasePlayerWeapon", "m_flNextPrimaryAttack", WAIT)
	new Float:from[3], Float:to[3], Float:view[3], Float:ofs[3], team = get_user_team(id)
	pev(id, pev_origin, from)
	pev(id, pev_view_ofs, ofs)
	add_to(from, ofs)
	pev(id, pev_v_angle, view)
	angle_vector(view, ANGLEVECTOR_FORWARD, to)
	for (new i = 0; i < 3; i++)
		to[i] = from[i] + to[i] * 8192.0
	new tr = create_tr2()
	engfunc(EngFunc_TraceLine, from, to, DONT_IGNORE_MONSTERS, id, tr)
	new hit = get_tr2(tr, TR_pHit)
	get_tr2(tr, TR_vecEndPos, to)
	free_tr2(tr)
	from[2] -= 8.0
	beam(0, from, to, COLORS[1 <= team <= 2 ? team : 0], 6, 14, 220)
	if (hit > 0 && pev_valid(hit) && (hit > MaxClients || get_user_team(hit) != team))
	{
		g_ray = true
		ExecuteHamB(Ham_TakeDamage, hit, gun, id, hit > MaxClients ? 300.0 : 1000.0, DMG_ENERGYBEAM | DMG_ALWAYSGIB)
		g_ray = false
	}
}

public killed(victim, killer)
{
	g_streak[victim] = 0
	if (!(1 <= killer <= MaxClients) || killer == victim || !is_user_connected(killer) || get_user_team(killer) == get_user_team(victim))
		return
	new count = ++g_streak[killer], name[32]
	if (count >= sizeof STREAKS || !STREAKS[count][0])
		return
	get_user_name(killer, name, charsmax(name))
	tell(0, 255, 220, 80, 0.24, 2.0, "%s: %s (%d)", STREAKS[count], name, count)
}

public watch()
	FOR_ALIVE(id)
	{
		if (keep_weapons(id, WEAPONS, sizeof WEAPONS))
			engclient_cmd(id, "weapon_scout")
		cs_set_user_bpammo(id, CSW_SCOUT, 90)
	}
