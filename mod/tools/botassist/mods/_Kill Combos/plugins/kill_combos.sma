// Kill Combos: "3 COMBO!" over whoever falls, for kills with less than five seconds between them, with another sign for head shots,
// the knife and grenades. Everybody in the room sees it. An example of a mod with a plugin and files of its own.
//
// The idea is ComboSprites', by Chrescoe1, for Counter-Strike 1.6. This is written again for Counter-Strike Nexon: Revived, with
// pictures of its own. GPL 3 or later.
#include <amxmodx>
#include <fakemeta>
#include <hamsandwich>

new const COMBO[] = "sprites/mods/killcombos/combo.spr" // 20 pictures: KILL!, 2 COMBO!, 3 COMBO!...
new const KIND[] = "sprites/mods/killcombos/kind.spr"   // 3 pictures: head shot, knife, grenade
const PICTURES = 20
const Float:TOGETHER = 5.0 // seconds between a kill and the next
const Float:SEEN = 2.5     // seconds each sign is there
new const COLORS[][3] = { { 255, 90, 60 }, { 255, 200, 60 }, { 120, 255, 90 }, { 80, 210, 255 }, { 190, 120, 255 }, { 255, 110, 200 } }

new g_count[33], Float:g_last[33], g_signs[33][2], bool:g_head[33]

// the files have to be ready before the map begins. If one isn't there the match would close, so it's looked for first
public plugin_precache()
{
	precache_model(COMBO)
	precache_model(KIND)
}

public plugin_init()
{
	register_plugin("Kill Combos", "1.0", "ItsYuri")
	RegisterHam(Ham_TraceAttack, "player", "hit", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
}

public client_putinserver(id)
{
	g_count[id] = 0
	g_last[id] = 0.0
	g_signs[id] = { 0, 0 }
}

public hit(victim, attacker, Float:damage, Float:direction[3], trace, bits)
	g_head[victim] = get_tr2(trace, TR_iHitgroup) == HIT_HEAD

public killed(victim, killer)
{
	if (!(1 <= killer <= MaxClients) || killer == victim)
		return
	new Float:now = get_gametime(), Float:at[3], color[3]
	g_count[killer] = now - g_last[killer] < TOGETHER ? g_count[killer] + 1 : 1
	g_last[killer] = now
	pev(victim, pev_origin, at)
	color = COLORS[random(sizeof COLORS)]

	at[2] += 70.0
	sign(killer, 0, at, COMBO, min(g_count[killer], PICTURES) - 1, color)
	new kind = kind_of(victim, killer)
	if (kind >= 0)
	{
		at[2] -= 24.0
		sign(killer, 1, at, KIND, kind, { 255, 255, 255 })
	}
}

// 0 in the head, 1 with the knife, 2 with a grenade, -1 like any other
kind_of(victim, killer)
{
	new by = pev(victim, pev_dmg_inflictor)
	if (by > MaxClients)
		return 2
	if (get_user_weapon(killer) == CSW_KNIFE)
		return 1
	return g_head[victim] ? 0 : -1
}

// one of the pictures of a sprite, at a place. The one before of the same person goes
sign(who, which, const Float:at[3], const file[], picture, const color[3])
{
	take_away(who * 2 + which)
	new e = engfunc(EngFunc_CreateNamedEntity, engfunc(EngFunc_AllocString, "info_target"))
	if (e <= 0)
		return
	engfunc(EngFunc_SetModel, e, file)
	engfunc(EngFunc_SetOrigin, e, at)
	set_pev(e, pev_movetype, MOVETYPE_NOCLIP)
	set_pev(e, pev_solid, SOLID_NOT)
	set_pev(e, pev_velocity, Float:{ 0.0, 0.0, 14.0 })
	set_pev(e, pev_frame, float(picture))
	set_pev(e, pev_scale, which ? 0.3 : 0.4)
	set_pev(e, pev_rendermode, kRenderTransAdd)
	set_pev(e, pev_renderamt, 255.0)
	new Float:c[3]
	for (new i = 0; i < 3; i++)
		c[i] = float(color[i])
	set_pev(e, pev_rendercolor, c)
	g_signs[who][which] = e
	set_task(SEEN, "take_away", who * 2 + which)
}

public take_away(what)
{
	new e = g_signs[what / 2][what % 2]
	remove_task(what)
	if (e && pev_valid(e))
		engfunc(EngFunc_RemoveEntity, e)
	g_signs[what / 2][what % 2] = 0
}
