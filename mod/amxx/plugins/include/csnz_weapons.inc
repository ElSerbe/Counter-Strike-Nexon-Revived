// The weapons of the mods, and the animations of the one in somebody's hands, for the plugins.
// Counter-Strike Nexon: Revived, GPL 3 or later.
//
// A mod can bring a weapon and a plugin that makes it do more:
//
//	#include <csnz_weapons>
//	...
//	new name[32]
//	if (mod_weapon(id, name, charsmax(name)) && equal(name, "my_gun_m"))
//		weapon_play(id, "inspect")
#if defined _csnz_weapons_included
	#endinput
#endif
#define _csnz_weapons_included

#include <amxmodx>
#include <fakemeta>

// the weapon in somebody's hands (its entity), 0 if there's none
stock weapon_in_hand(id)
{
	new e = is_user_alive(id) ? get_ent_data_entity(id, "CBasePlayer", "m_pActiveItem") : 0
	return e > 0 && pev_valid(e) ? e : 0
}

// is it a weapon of a mod? Its "id" in mod.json goes to name
stock bool:mod_weapon(id, name[], len)
{
	new e = weapon_in_hand(id)
	name[0] = 0
	if (e)
		pev(e, pev_noise3, name, len)
	return name[0] != 0
}

// the number of an animation of a view model by its name, -1 if it hasn't got it, and how many seconds it lasts
stock view_animation(const model[], const name[], &Float:seconds = 0.0)
{
	static Trie:known
	if (known == Invalid_Trie)
		known = TrieCreate()
	new key[160], found[2]
	formatex(key, charsmax(key), "%s|%s", model, name)
	if (!TrieGetArray(known, key, found, 2))
	{
		new e = engfunc(EngFunc_CreateNamedEntity, engfunc(EngFunc_AllocString, "info_target"))
		if (e <= 0)
			return -1
		new Float:rate, bool:loops, Float:ground
		engfunc(EngFunc_SetModel, e, model)
		found[0] = lookup_sequence(e, name, rate, loops, ground)
		found[1] = _:(rate > 0.0 ? 256.0 / rate : 0.0)
		engfunc(EngFunc_RemoveEntity, e)
		TrieSetArray(known, key, found, 2)
	}
	seconds = Float:found[1]
	return found[0]
}

// the first animation of a view model with those letters in its name ("inspect" finds "inspect_1" too): its whole name
stock bool:view_animation_with(const model[], const letters[], name[], len)
{
	new f = fopen(model, "rb", true), count, at, label[32], bool:found
	name[0] = 0
	if (!f)
		return false
	fseek(f, 164, SEEK_SET) // (studiohdr_t: how many, and where they are)
	fread(f, count, BLOCK_INT)
	fread(f, at, BLOCK_INT)
	for (new i = 0; i < min(count, 512) && !found; i++)
	{
		fseek(f, at + i * 176, SEEK_SET)
		if (!fread_blocks(f, label, sizeof label, BLOCK_CHAR))
			break
		label[charsmax(label)] = 0
		if (containi(label, letters) >= 0)
			found = true, copy(name, len, label)
	}
	fclose(f)
	return found
}

// is it being loaded, or has it just fired? (not the moment for another animation)
stock bool:weapon_busy(id)
{
	new e = weapon_in_hand(id)
	return !e || get_ent_data(e, "CBasePlayerWeapon", "m_fInReload") || get_ent_data_float(e, "CBasePlayerWeapon", "m_flNextPrimaryAttack") > 0.0 && !mod_weapon_shots(e)
}

// (a mod's weapon with shots of its own keeps the game's shot waiting always)
stock bool:mod_weapon_shots(e)
{
	new name[4]
	pev(e, pev_noise3, name, charsmax(name))
	return name[0] != 0
}

// plays an animation of the weapon in somebody's hands, by its name. How long it lasts, 0.0 if the weapon hasn't got it.
// The weapon doesn't go back to its rest until it's over; if they shoot or load it, it stops.
stock Float:weapon_play(id, const name[])
{
	new e = weapon_in_hand(id), model[128], Float:seconds
	if (!e)
		return 0.0
	pev(id, pev_viewmodel2, model, charsmax(model))
	new number = model[0] ? view_animation(model, name, seconds) : -1
	if (number < 0)
		return 0.0
	weapon_play_number(id, number, seconds)
	return seconds
}

// the same, by its number in the model
stock weapon_play_number(id, number, Float:seconds)
{
	new e = weapon_in_hand(id)
	if (!e)
		return
	set_pev(id, pev_weaponanim, number)
	message_begin(MSG_ONE, SVC_WEAPONANIM, .player = id)
	write_byte(number)
	write_byte(pev(e, pev_body))
	message_end()
	set_ent_data_float(e, "CBasePlayerWeapon", "m_flTimeWeaponIdle", seconds + 0.1)
	set_pev(e, pev_fuser4, get_gametime() + seconds) // (the ones of the mods look at this)
}
