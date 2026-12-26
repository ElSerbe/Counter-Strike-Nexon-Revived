// Weapon Inspect: look at the weapon in your hands. An example of a mod that brings a weapon and a plugin that makes it do more.
//
// Press R (reload) with the magazine full, or type "inspect" in the console: "bind f inspect" puts it on a key.
// If the weapon's model has an animation with "inspect" or "look" in its name, that one is played. If it hasn't, the one of taking it
// out. So it works with the knives and guns for Counter-Strike 1.6 that say they need an inspect plugin.
//
// Made for Counter-Strike Nexon: Revived. GPL 3 or later.
#include <amxmodx>
#include <fakemeta>
#include <hamsandwich>
#include <csnz_weapons>

// what the name of an animation for this has, the first ones first
new const NAMES[][] = { "inspect", "look", "draw", "deploy" }

new Float:g_until[33], Trie:g_known

public plugin_init()
{
	register_plugin("Weapon Inspect", "1.0", "ItsYuri")
	g_known = TrieCreate()
	register_clcmd("inspect", "asked")
	RegisterHam(Ham_Player_PreThink, "player", "keys")
	RegisterHam(Ham_Spawn, "player", "spawned", 1)
}

public spawned(id)
	g_until[id] = 0.0

public asked(id)
{
	inspect(id)
	return PLUGIN_HANDLED // (it isn't for anybody else)
}

// R, just pressed, when there's nothing to load
public keys(id)
{
	if (!(pev(id, pev_button) & IN_RELOAD) || pev(id, pev_oldbuttons) & IN_RELOAD || is_user_bot(id) || !is_user_alive(id))
		return
	new clip, ammo, weapon = get_user_weapon(id, clip, ammo)
	if (weapon && (clip < 0 || clip >= full(id, clip))) // (a knife has no magazine)
		inspect(id)
}

// how many rounds its magazine takes: the most it has been seen with
full(id, clip)
{
	static most[33], Float:model[33]
	new e = weapon_in_hand(id)
	if (model[id] != float(e))
		model[id] = float(e), most[id] = 0
	most[id] = max(most[id], clip)
	return most[id]
}

inspect(id)
{
	if (get_gametime() < g_until[id] || weapon_busy(id))
		return
	new model[128], animation[32]
	pev(id, pev_viewmodel2, model, charsmax(model))
	if (!TrieGetString(g_known, model, animation, charsmax(animation))) // (each model's file is read once)
	{
		for (new i = 0; i < sizeof NAMES && !view_animation_with(model, NAMES[i], animation, charsmax(animation)); i++) {}
		TrieSetString(g_known, model, animation)
	}
	new Float:seconds = animation[0] ? weapon_play(id, animation) : 0.0
	if (seconds <= 0.0)
		return
	g_until[id] = get_gametime() + seconds

	// A weapon of a mod can have something of its own. This mod's says what it is.
	new name[32]
	if (mod_weapon(id, name, charsmax(name)) && equal(name, "inspect_eagle_m"))
		client_print(id, print_center, "Desert Eagle, made for looking at")
}
