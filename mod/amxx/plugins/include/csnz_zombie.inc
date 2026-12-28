// Zombies like those of the game's zombie modes, for a mode of the "Other" section: their body, claws, voice and how they heal
// (Counter-Strike Nexon: Revived, GPL 3 or later). The rest (who they are, their side, what they win) is the mode's.
//   zombies_precache()             in plugin_precache
//   zombies_ready()                in plugin_init
//   make_zombie(id, health)        when they spawn: one of three kinds, always the same one for each player in a match
//   not_zombie(id)                 a person again
//   is_zombie(id), zombie_speed(id)
#if defined _csnz_zombie_included
	#endinput
#endif
#define _csnz_zombie_included

stock const Z_BODIES[][] = { "zombi_origin", "speed_zombi_origin", "heavy_zombi_origin" }
stock const Z_CLAWS[][] = { "models/v_knife_zombi.mdl", "models/v_knife_zombis.mdl", "models/v_knife_zombih.mdl" }
stock const Z_NAMES[][] = { "Regular Zombie", "Light Zombie", "Heavy Zombie" }
stock const Float:Z_HEALTH[] = { 1.0, 0.7, 1.4 }
stock const Float:Z_SPEED[] = { 270.0, 285.0, 255.0 }
stock const Float:Z_GRAVITY[] = { 0.83, 0.72, 0.9 }
stock const Z_SOUNDS[][] = { "zombi/zombi_attack_1.wav", "zombi/zombi_attack_2.wav", "zombi/zombi_attack_3.wav", "zombi/zombi_swing_1.wav", "zombi/zombi_swing_2.wav",
	"zombi/zombi_swing_3.wav", "zombi/zombi_wall_1.wav", "zombi/zombi_wall_2.wav", "zombi/zombi_wall_3.wav", "zombi/zombi_hurt_01.wav", "zombi/zombi_hurt_02.wav",
	"zombi/zombi_hurt_heavy_1.wav", "zombi/zombi_hurt_heavy_2.wav", "zombi/zombi_death_1.wav", "zombi/zombi_death_2.wav", "zombi/zombi_death_heavy_1.wav",
	"zombi/zombi_death_heavy_2.wav", "zombi/zombi_heal.wav", "zombi/zombi_heal_heavy.wav" }
new g_zombies, g_zKind[33], g_zMost[33], Float:g_zHurt[33], Float:g_zMoved[33], bool:g_zThere

stock zombies_precache()
{
	new file[80]
	g_zThere = true
	for (new i = 0; i < sizeof Z_BODIES; i++)
	{
		formatex(file, charsmax(file), "models/player/%s/%s.mdl", Z_BODIES[i], Z_BODIES[i])
		if (!file_exists(file, true) || !file_exists(Z_CLAWS[i], true))
		{
			g_zThere = false
			return
		}
		precache_model(file)
		precache_model(Z_CLAWS[i])
	}
	for (new i = 0; i < sizeof Z_SOUNDS; i++)
		precache_sound(Z_SOUNDS[i])
}

stock zombies_ready()
{
	create_cvar("csnz_zombies", "0") // (botassist: a mod's character isn't put on them)
	for (new i = 1; i < sizeof g_zKind; i++)
		g_zKind[i] = random(sizeof Z_BODIES)
	RegisterHam(Ham_Item_Deploy, "weapon_knife", "zombie_claws", 1)
	RegisterHam(Ham_TakeDamage, "player", "zombie_hurt", 1, true)
	register_forward(FM_EmitSound, "zombie_sound")
	set_task(0.5, "zombies_watch", 0, "", 0, "b")
}

stock bool:is_zombie(id)
	return (g_zombies & (1 << (id & 31))) != 0

stock Float:zombie_speed(id)
	return Z_SPEED[g_zKind[id]]

stock make_zombie(id, health)
{
	new k = g_zKind[id]
	g_zombies |= 1 << (id & 31)
	set_cvar_num("csnz_zombies", g_zombies)
	g_zMost[id] = floatround(health * Z_HEALTH[k])
	g_zMoved[id] = get_gametime()
	set_user_health(id, g_zMost[id])
	cs_set_user_armor(id, 0, CS_ARMOR_NONE)
	set_user_gravity(id, Z_GRAVITY[k])
	zombie_body(id)
	new knife = weapon_of(id, "weapon_knife")
	if (knife > 0)
		zombie_claws(knife)
}

stock not_zombie(id)
{
	if (!is_zombie(id))
		return
	g_zombies &= ~(1 << (id & 31))
	set_cvar_num("csnz_zombies", g_zombies)
	set_user_gravity(id, 1.0)
	if (is_user_connected(id))
		cs_reset_user_model(id)
}

stock zombie_body(id)
{
	new now[32]
	get_user_info(id, "model", now, charsmax(now))
	if (g_zThere && !equal(now, Z_BODIES[g_zKind[id]]))
		cs_set_user_model(id, Z_BODIES[g_zKind[id]])
}

public zombie_claws(weapon)
{
	new id = pev_valid(weapon) ? get_ent_data_entity(weapon, "CBasePlayerItem", "m_pPlayer") : 0
	if (!g_zThere || !(1 <= id <= MaxClients) || !is_zombie(id) || !is_user_alive(id))
		return
	set_pev(id, pev_viewmodel2, Z_CLAWS[g_zKind[id]])
	set_pev(id, pev_weaponmodel2, "")
}

public zombie_hurt(id)
	if (1 <= id <= MaxClients)
		g_zHurt[id] = get_gametime()

// what the game would say of a person with a knife
public zombie_sound(id, channel, const sample[])
{
	if (!g_zThere || !(1 <= id <= MaxClients) || !is_zombie(id))
		return FMRES_IGNORED
	new from = -1, count = 1, bool:heavy = g_zKind[id] == 2
	if (equal(sample, "weapons/knife_", 14))
	{
		if (equal(sample[14], "deploy", 6))
			return FMRES_SUPERCEDE
		from = equal(sample[14], "hitwall", 7) ? 6 : equal(sample[14], "slash", 5) ? 3 : 0
		count = 3
	}
	else if (containi(sample, "player/die") >= 0 || containi(sample, "player/death") >= 0)
		from = heavy ? 15 : 13, count = 2
	else if (containi(sample, "player/bhit") >= 0 || containi(sample, "player/headshot") >= 0 || containi(sample, "player/pl_pain") >= 0)
		from = heavy ? 11 : 9, count = 2
	if (from < 0)
		return FMRES_IGNORED
	emit_sound(id, channel, Z_SOUNDS[from + random(count)], VOL_NORM, ATTN_NORM, 0, PITCH_NORM)
	return FMRES_SUPERCEDE
}

// their body stays on, and they heal when they are left in peace, as in the game's modes
public zombies_watch()
	FOR_ALIVE(id)
	{
		if (!is_zombie(id))
			continue
		zombie_body(id)
		new Float:v[3], Float:now = get_gametime(), left = get_user_health(id)
		pev(id, pev_velocity, v)
		if (v[0] * v[0] + v[1] * v[1] > 400.0)
			g_zMoved[id] = now
		if (left >= g_zMost[id] || now - g_zHurt[id] < 3.0 || now - g_zMoved[id] < 2.0)
			continue
		set_user_health(id, min(g_zMost[id], left + max(20, g_zMost[id] / 12)))
		if (floatround(now * 2.0) % 4 == 0)
			emit_sound(id, CHAN_ITEM, g_zKind[id] == 2 ? "zombi/zombi_heal_heavy.wav" : "zombi/zombi_heal.wav", 0.8, ATTN_NORM, 0, PITCH_NORM)
	}
