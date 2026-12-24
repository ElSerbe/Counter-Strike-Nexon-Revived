// What the modes of the "Other" section share (Counter-Strike Nexon: Revived, GPL 3 or later).
// Only the mode that was chosen is loaded: botassist writes configs/plugins-mode.ini.
#if defined _csnz_modes_included
	#endinput
#endif
#define _csnz_modes_included

#include <amxmodx>
#include <fakemeta>
#include <hamsandwich>
#include <cstrike>
#include <fun>

#define FOR_ALIVE(%1) for (new %1 = 1; %1 <= MaxClients; %1++) if (is_user_alive(%1))

// for plugin_init of a mode that gives everybody their weapons: the game's AI players don't buy theirs
stock own_weapons()
	set_pcvar_num(create_cvar("csnz_own_weapons", "0"), 1)

public plugin_end()
	if (cvar_exists("csnz_own_weapons"))
		set_cvar_num("csnz_own_weapons", 0)

// what a player should carry, and nothing else: whatever came from the shop, the ground or a kit is taken away
stock bool:keep_weapons(id, const names[][], count)
{
	new ids[32], num, bool:right = true
	get_user_weapons(id, ids, num)
	if (num != count)
		right = false
	for (new i = 0; right && i < count; i++)
	{
		new wanted = get_weaponid(names[i]), bool:found
		for (new k = 0; k < num; k++)
			if (ids[k] == wanted)
				found = true
		right = found
	}
	if (right)
		return false
	strip_user_weapons(id)
	for (new i = 0; i < count; i++)
		give_item(id, names[i])
	return true
}

// the weapon's entity a player carries, 0: it isn't there
stock weapon_of(id, const name[])
{
	new e = -1
	while ((e = engfunc(EngFunc_FindEntityByString, e, "classname", name)) > 0)
		if (pev(e, pev_owner) == id)
			return e
	return 0
}

stock tell(id, r, g, b, Float:y, Float:time, const text[], any:...)
{
	new line[192]
	vformat(line, charsmax(line), text, 8)
	set_hudmessage(r, g, b, -1.0, y, 0, 0.0, time, 0.1, 0.3, -1)
	show_hudmessage(id, "%s", line)
}

// the rules, when somebody spawns for the first time
new g_told
stock rules(id, const title[], const text[])
{
	if (is_user_bot(id) || (g_told & (1 << (id & 31))))
		return
	g_told |= 1 << (id & 31)
	tell(id, 255, 200, 60, 0.22, 7.0, "%s^n%s", title, text)
	client_print_color(id, print_team_default, "^4[%s]^1 %s", title, text)
}
