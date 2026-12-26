// Paintball: the gun throws balls of paint you can see coming, and get out of the way of. Two hits and out.
// The idea comes from the Paintball mods of Counter-Strike and Loner-Strike (https://github.com/jamesontucker/Loner-Strike); none
// of their code is here.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <csnz_bots>

const BALL = 5521 // pev_iuser4 of ours
const Float:SPEED = 2200.0
const Float:HIT = 55.0
new const WEAPONS[][] = { "weapon_knife", "weapon_mp5" }
new const COLORS[3][3] = { { 255, 255, 255 }, { 255, 50, 40 }, { 255, 230, 40 } } // the Terrorists' red, the others' yellow
new const PALETTE[3] = { 0, 70, 195 }                                             // the same in the game's palette
new const MARKS[3][6][] = { { "", "", "", "", "", "" }, { "{blood1", "{blood2", "{blood3", "{blood4", "{blood5", "{blood6" },
	{ "{yblood1", "{yblood2", "{yblood3", "{yblood4", "{yblood5", "{yblood6" } }
new g_marks[3][6], g_clip[33], bool:g_ours, g_class

public plugin_precache()
	precache_model("sprites/dot.spr")

public plugin_init()
{
	register_plugin("Other: Paintball", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	bots_aim("lead 2200 0.35") // (SPEED, and the balls' gravity)
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "damaged", 0, true)
	register_forward(FM_PlayerPostThink, "thinks")
	register_forward(FM_Touch, "touched")
	g_class = engfunc(EngFunc_AllocString, "info_target")
	for (new t = 1; t <= 2; t++)
		for (new i = 0; i < 6; i++)
			g_marks[t][i] = engfunc(EngFunc_DecalIndex, MARKS[t][i])
	set_task(0.5, "watch", 0, "", 0, "b")
}

public spawned(id)
{
	g_clip[id] = 0
	if (is_user_alive(id))
		rules(id, "Paintball", "The balls of paint take a moment to arrive: aim ahead of them, and move. Two hits and out.")
}

public watch()
	FOR_ALIVE(id)
	{
		if (keep_weapons(id, WEAPONS, sizeof WEAPONS))
			engclient_cmd(id, "weapon_mp5")
		cs_set_user_bpammo(id, CSW_MP5NAVY, 120)
	}

// the gun's bullets do nothing: only the paint does
public damaged(victim, inflictor, attacker, Float:damage, bits)
	return !g_ours && 1 <= attacker <= MaxClients && attacker != victim && get_user_weapon(attacker) == CSW_MP5NAVY ? HAM_SUPERCEDE : HAM_IGNORED

public thinks(id)
{
	if (!is_user_alive(id) || get_user_weapon(id) != CSW_MP5NAVY)
	{
		g_clip[id] = 0
		return
	}
	new e = weapon_of(id, "weapon_mp5")
	if (!e)
		return
	new clip = cs_get_weapon_ammo(e)
	if (clip < g_clip[id])
		shoot(id)
	g_clip[id] = clip
}

shoot(id)
{
	new e = engfunc(EngFunc_CreateNamedEntity, g_class)
	if (!pev_valid(e))
		return
	new Float:eye[3], Float:up[3], Float:view[3], Float:kick[3], Float:ahead[3], team = get_user_team(id)
	pev(id, pev_origin, eye)
	pev(id, pev_view_ofs, up)
	add_to(eye, up)
	pev(id, pev_v_angle, view)
	pev(id, pev_punchangle, kick)
	add_to(view, kick)
	engfunc(EngFunc_MakeVectors, view)
	global_get(glb_v_forward, ahead)
	for (new i = 0; i < 3; i++)
	{
		eye[i] += ahead[i] * 20.0
		ahead[i] = ahead[i] * SPEED + random_float(-25.0, 25.0)
	}
	engfunc(EngFunc_SetModel, e, "sprites/dot.spr")
	engfunc(EngFunc_SetSize, e, Float:{ -1.0, -1.0, -1.0 }, Float:{ 1.0, 1.0, 1.0 })
	engfunc(EngFunc_SetOrigin, e, eye)
	set_pev(e, pev_iuser4, BALL)
	set_pev(e, pev_iuser3, team)
	set_pev(e, pev_owner, id)
	set_pev(e, pev_solid, SOLID_BBOX)
	set_pev(e, pev_movetype, MOVETYPE_TOSS)
	set_pev(e, pev_gravity, 0.35)
	set_pev(e, pev_scale, 0.35)
	set_pev(e, pev_velocity, ahead)
	look_of(e, kRenderFxNone, COLORS[team], kRenderTransAdd, 255)
}

public touched(e, other)
{
	if (!pev_valid(e) || pev(e, pev_iuser4) != BALL)
		return
	new Float:at[3], owner = pev(e, pev_owner), team = pev(e, pev_iuser3)
	if (other && other == owner)
		return
	pev(e, pev_origin, at)
	set_pev(e, pev_iuser4, 0)
	set_pev(e, pev_solid, SOLID_NOT)
	set_pev(e, pev_flags, pev(e, pev_flags) | FL_KILLME)
	effect_at(at, TE_PARTICLEBURST)
	write_short(18)
	write_byte(PALETTE[team])
	write_byte(3)
	message_end()
	if (1 <= other <= MaxClients)
	{
		if (is_user_alive(other) && is_user_connected(owner) && get_user_team(other) != team)
		{
			g_ours = true
			ExecuteHamB(Ham_TakeDamage, other, owner, owner, HIT, DMG_BULLET)
			g_ours = false
		}
		return
	}
	// the mark on the wall
	new Float:going[3], Float:to[3]
	pev(e, pev_velocity, going)
	for (new i = 0; i < 3; i++)
		to[i] = at[i] + going[i] * 0.02
	engfunc(EngFunc_TraceLine, at, to, IGNORE_MONSTERS, e, 0)
	get_tr2(0, TR_vecEndPos, to)
	new decal = g_marks[team][random(6)]
	if (decal < 0)
		return
	effect_at(to, decal > 255 ? TE_WORLDDECALHIGH : TE_WORLDDECAL)
	write_byte(decal & 255)
	message_end()
}
