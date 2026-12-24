// Battle Royale: everyone against everyone with one life, a pistol, and a zone that closes. Outside it hurts. Crates fall with
// better weapons, and who kills somebody keeps theirs. The last one alive wins the round.
// The idea and the zone's stages come from Loner-Strike (https://github.com/jamesontucker/Loner-Strike, GPL 3).
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>

enum { WAITING, PLAYING, OVER }
// how much of the first zone is left, seconds until it closes to that, seconds it takes, and what a second outside costs
new const Float:STAGES[][4] = { { 0.65, 25.0, 25.0, 1.0 }, { 0.38, 20.0, 25.0, 2.0 }, { 0.18, 20.0, 20.0, 4.0 }, { 0.07, 15.0, 15.0, 8.0 }, { 0.0, 15.0, 20.0, 15.0 } }
new const LOOT[][] = { "weapon_m4a1", "weapon_ak47", "weapon_mp5", "weapon_p90", "weapon_famas", "weapon_galil", "weapon_xm1014", "weapon_m3", "weapon_awp", "weapon_scout", "weapon_sg552", "weapon_aug", "weapon_m249" }
new const START[][] = { "weapon_knife", "weapon_usp" }
new const GOLD[3] = { 255, 200, 60 }
new const PINK[3] = { 255, 60, 200 }
const CRATE = 5520 // pev_iuser4 of ours

new g_state, g_ticks, g_time, g_stage, bool:g_closing, g_round
new Float:g_places[MAX_PLACES][3], g_num = -1
new Float:g_center[3], Float:g_first, Float:g_radius, Float:g_from, Float:g_to
new Float:g_spots[48][3], g_nspots, g_model[64]

public plugin_precache()
{
	precache_beam()
	copy(g_model, charsmax(g_model), "models/w_weaponbox.mdl")
	precache_model(g_model)
}

new g_dead[33] // seconds

public plugin_init()
{
	register_plugin("Other: Battle Royale", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	ask_places()
	RegisterHam(Ham_Spawn, "player", "back", 0, true)
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Killed, "player", "dying", 0, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_forward(FM_Touch, "touched")
	set_task(0.5, "hold", 0, "", 0, "b")
	set_task(1.0, "watch", 0, "", 0, "b")
}

public client_putinserver(id)
	g_held[id] = g_state == PLAYING

public client_disconnected(id)
	g_held[id] = false

public spawned(id)
{
	if (!is_user_alive(id))
		return
	rules(id, "Battle Royale", "One life. Stay inside the zone, open the crates, and be the last one alive.")
	if (g_held[id] && g_state == PLAYING) // (somebody new, or the game let them in)
		set_task(0.1, "leave", id)
	else
		set_task(0.2, "arm", id)
}

public leave(id)
	if (is_user_alive(id) && g_held[id] && g_state == PLAYING)
	{
		user_silentkill(id)
		client_print_color(id, print_team_default, "^4[Battle Royale]^1 You play from the next round.")
	}

public arm(id)
{
	if (!is_user_alive(id))
		return
	keep_weapons(id, START, sizeof START)
	cs_set_user_armor(id, 0, CS_ARMOR_NONE) // (the armor of the last set they bought: the game buys it again by itself)
	cs_set_user_bpammo(id, CSW_USP, 48)
	engclient_cmd(id, "weapon_usp")
}

// nobody hurts anybody between two rounds: the next one begins with everybody
public hurt()
	return g_state == PLAYING ? HAM_IGNORED : HAM_SUPERCEDE

// nobody comes back before the round ends. The game has several rules for it (one for the people, others for the AI players), and
// all of them end here
public back(id)
	return g_state == PLAYING && g_held[id] && pev(id, pev_deadflag) != DEAD_NO ? HAM_SUPERCEDE : HAM_IGNORED

// and for the game they are about to die, so that it doesn't try. (With "now", who had their weapons chosen came back at once: it
// only asks for the time of death to be past)
public hold()
	if (g_state == PLAYING)
		for (new id = 1; id <= MaxClients; id++)
			if (g_held[id] && is_user_connected(id) && !is_user_alive(id))
				put_off(id)

put_off(id)
{
	set_ent_data_float(id, "CBasePlayer", "csnz_flDiedAt", get_gametime() + 1.0)
	set_ent_data_float(id, "CBasePlayer", "m_fDeadTime", get_gametime() + 1.0)
}

public dying(victim, killer)
{
	if (g_state != PLAYING || !(1 <= killer <= MaxClients) || killer == victim || !is_user_alive(killer))
		return
	// what they carried is for who killed them
	new ids[32], num, name[32]
	get_user_weapons(victim, ids, num)
	for (new i = 0; i < num; i++)
	{
		get_weaponname(ids[i], name, charsmax(name))
		if (is_loot(name) && !carries_loot(killer))
			loot(killer, name)
	}
	cs_set_user_armor(killer, min(100, cs_get_user_armor(killer) + 35), CS_ARMOR_VESTHELM)
	set_user_health(killer, min(100, get_user_health(killer) + 25))
}

public killed(victim)
	if (g_state == PLAYING)
	{
		g_held[victim] = true
		g_dead[victim] = 0
		put_off(victim)
		set_task(0.1, "count")
	}

bool:is_loot(const name[])
{
	for (new i = 0; i < sizeof LOOT; i++)
		if (equal(LOOT[i], name))
			return true
	return false
}

bool:carries_loot(id)
{
	for (new i = 0; i < sizeof LOOT; i++)
		if (user_has_weapon(id, get_weaponid(LOOT[i])))
			return true
	return false
}

loot(id, const name[])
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

ham_strip(id, const name[])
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

// ---- crates

// places people have walked through, some way from each other: a crate can stand there
remember()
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

drop_crate()
{
	new found, which = -1, num = min(g_nspots, sizeof g_spots)
	for (new i = 0; i < num; i++)
		if (flat(g_spots[i], g_center) < g_radius * 0.8 && !random(++found))
			which = i
	if (which < 0)
		return
	new e = create_entity_at(g_spots[which])
	if (!e)
		return
	new Float:top[3]
	top = g_spots[which]
	top[2] += 400.0
	beam(0, g_spots[which], top, GOLD, 60, 25, 150)
}

create_entity_at(const Float:at[3])
{
	new e = engfunc(EngFunc_CreateNamedEntity, engfunc(EngFunc_AllocString, "info_target"))
	if (!pev_valid(e))
		return 0
	engfunc(EngFunc_SetModel, e, g_model)
	engfunc(EngFunc_SetSize, e, Float:{ -20.0, -20.0, 0.0 }, Float:{ 20.0, 20.0, 24.0 })
	set_pev(e, pev_solid, SOLID_TRIGGER)
	set_pev(e, pev_movetype, MOVETYPE_TOSS)
	set_pev(e, pev_iuser4, CRATE)
	look_of(e, kRenderFxGlowShell, GOLD, kRenderNormal, 12)
	engfunc(EngFunc_SetOrigin, e, at)
	return e
}

public touched(e, id)
{
	if (!(1 <= id <= MaxClients) || !pev_valid(e) || pev(e, pev_iuser4) != CRATE || !is_user_alive(id))
		return
	set_pev(e, pev_iuser4, 0)
	set_pev(e, pev_solid, SOLID_NOT)
	set_pev(e, pev_flags, pev(e, pev_flags) | FL_KILLME)
	loot(id, LOOT[random(sizeof LOOT)])
	cs_set_user_armor(id, 100, CS_ARMOR_VESTHELM)
	set_user_health(id, min(100, get_user_health(id) + 40))
	client_cmd(id, "spk items/gunpickup2")
}

clear_crates()
{
	new e = -1
	while ((e = engfunc(EngFunc_FindEntityByString, e, "classname", "info_target")) > 0)
		if (pev(e, pev_iuser4) == CRATE)
			set_pev(e, pev_flags, pev(e, pev_flags) | FL_KILLME)
}

// ---- the round

Float:flat(const Float:a[3], const Float:b[3])
	return floatsqroot((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]))

alive(&last = 0)
{
	new num
	FOR_ALIVE(id)
		num++, last = id
	return num
}

begin()
{
	if (g_num < 0)
		g_num = get_places(g_places)
	if (g_num < 0 || alive() < 2)
		return
	if (g_num)
		g_center = g_places[random(g_num)]
	else if (!walked_place(g_center))
		return
	// the first zone holds everybody
	new Float:at[3]
	g_first = 900.0
	FOR_ALIVE(id)
	{
		pev(id, pev_origin, at)
		g_first = floatmax(g_first, flat(at, g_center) + 200.0)
	}
	g_first = floatmin(g_first, 3500.0)
	g_radius = g_from = g_to = g_first
	g_state = PLAYING
	g_round++
	g_stage = -1
	g_closing = true
	g_time = 0
	arrayset(g_held, false, sizeof g_held)
	tell(0, 255, 220, 80, 0.24, 3.0, "Round %d. The last one alive wins!", g_round)
	client_cmd(0, "spk radio/moveout")
}

public count()
{
	new last
	if (g_state != PLAYING || alive(last) > 1)
		return
	g_state = OVER
	g_time = 6
	clear_goal()
	clear_crates()
	if (last)
	{
		new name[32]
		get_user_name(last, name, charsmax(name))
		add_frags(last, 5)
		tell(0, 120, 255, 120, 0.24, 5.0, "%s wins round %d!", name, g_round)
	}
	else
		tell(0, 220, 220, 220, 0.24, 5.0, "Nobody is left in round %d.", g_round)
}

public watch()
{
	remember()
	if (g_state == WAITING)
	{
		if (g_time++ > 4)
			begin()
		return
	}
	if (g_state == OVER)
	{
		if (--g_time > 0)
			return
		arrayset(g_held, false, sizeof g_held)
		for (new id = 1; id <= MaxClients; id++)
			if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
			{
				strip_if_alive(id)
				ExecuteHamB(Ham_CS_RoundRespawn, id)
			}
		g_state = WAITING
		g_time = 1
		return
	}
	zone()
	if (g_state != PLAYING)
		return
	if (!(g_ticks++ % 14))
		drop_crate()
	for (new id = 1; id <= MaxClients; id++)
		if (g_held[id] && is_user_connected(id) && !is_user_bot(id) && !is_user_alive(id) && ++g_dead[id] > 3)
			watch_another(id)
	draw()
	count()
}
strip_if_alive(id)
	if (is_user_alive(id))
		strip_user_weapons(id)

zone()
{
	if (--g_time <= 0)
	{
		if (g_closing && g_stage + 1 < sizeof STAGES) // closed: wait for the next
		{
			g_closing = false
			g_radius = g_from = g_to
			g_time = floatround(STAGES[++g_stage][1])
			g_to = g_first * STAGES[g_stage][0]
		}
		else if (!g_closing)
		{
			g_closing = true
			g_time = floatround(STAGES[g_stage][2])
			tell(0, 255, 90, 90, 0.24, 2.5, "The zone is closing!")
			client_cmd(0, "spk buttons/button2")
		}
	}
	if (g_closing && g_stage >= 0 && g_time > 0)
		g_radius = g_to + (g_from - g_to) * g_time / STAGES[g_stage][2]
	// (they go in a bit before it reaches them)
	set_goal(g_center, floatmax(g_closing ? g_radius * 0.8 : g_radius * 0.92, 60.0), 2)
	new Float:at[3], Float:hurt = STAGES[max(g_stage, 0)][3]
	FOR_ALIVE(id)
	{
		pev(id, pev_origin, at)
		if (flat(at, g_center) <= g_radius)
			continue
		if (!is_user_bot(id))
			fade(id)
		if (get_user_health(id) > hurt)
			set_user_health(id, get_user_health(id) - floatround(hurt))
		else
			user_kill(id, 1)
	}
}

fade(id)
{
	message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, id)
	write_short(1 << 12)
	write_short(0)
	write_short(0)
	write_byte(255)
	write_byte(0)
	write_byte(120)
	write_byte(70)
	message_end()
}

draw()
{
	new left = alive(), Float:me[3], Float:a[3], Float:b[3], Float:turn, way[8], zone_is[32]
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		pev(id, pev_origin, me)
		new Float:off = flat(me, g_center)
		// the wall, where it's nearest to them
		if (floatabs(off - g_radius) < 1300.0 && g_radius > 20.0)
		{
			new Float:mid = floatatan2(me[1] - g_center[1], me[0] - g_center[0], degrees), Float:step = floatmin(30.0, 110.0 / g_radius * 57.3)
			for (new i = -5; i <= 5; i++)
			{
				turn = mid + step * i
				a[0] = b[0] = g_center[0] + g_radius * floatcos(turn, degrees)
				a[1] = b[1] = g_center[1] + g_radius * floatsin(turn, degrees)
				a[2] = me[2] - 60.0
				b[2] = me[2] + 200.0
				beam(id, a, b, PINK, 11, 20, 130)
			}
		}
		way_to(id, g_center, way, charsmax(way))
		if (g_closing && g_time > 0)
			formatex(zone_is, charsmax(zone_is), "closing, %d", g_time)
		else if (!g_closing)
			formatex(zone_is, charsmax(zone_is), "closes in %d", g_time)
		else
			copy(zone_is, charsmax(zone_is), "closed")
		if (off > g_radius && is_user_alive(id))
			tell(id, 255, 60, 60, 0.08, 1.2, "OUTSIDE THE ZONE! It is %s, %d m   %d alive", way, floatround((off - g_radius) / 40.0) + 1, left)
		else
			tell(id, 255, 170, 230, 0.08, 1.2, "%d alive   Zone: %s   Its middle: %s", left, zone_is, way)
	}
}
