// VIP: one of the Counter-Terrorists is somebody important, with a pistol and good armor, who has to get to the way out. The rest of
// their side takes them there and the Terrorists have to stop them. One life a round.
// (Counter-Strike had it in its as_ maps; here any map does)
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_rounds>

new const ONES[][] = { "weapon_knife", "weapon_usp" }
const READY_TIME = 8
const ROUND_TIME = 150
const Float:REACH = 120.0
new g_vip, Float:g_exit[3], bool:g_there, g_job[33], g_ticks

public plugin_precache()
	precache_beam()

public plugin_init()
{
	register_plugin("Other: VIP", "1.0", "Counter-Strike Nexon: Revived")
	ask_corners()
	bots_ready()
	register_clcmd("client_buy_open", "vip_asked")
	rounds_begin("VIP", READY_TIME, ROUND_TIME, 7)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
}

// (the VIP has a pistol and nothing else: no window of weapon sets)
public vip_asked(id)
{
	if (id != g_vip)
		return PLUGIN_CONTINUE
	shut_shop(SHUT + id)
	return PLUGIN_HANDLED
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

// where a side comes in
bool:beginning(const name[], Float:at[3])
{
	new e = engfunc(EngFunc_FindEntityByString, -1, "classname", name)
	if (e <= 0)
		return false
	pev(e, pev_origin, at)
	return true
}

public round_roles()
{
	bots_forget()
	new bool:taken[33], Float:places[24][3], Float:home[3], num = corners(places, 24)
	for (new id = 1; id <= MaxClients; id++)
	{
		taken[id] = !playing(id) || get_user_team(id) != 2
		g_job[id] = random(100)
	}
	g_vip = next_of(taken)
	// one of the three places farthest from where they begin
	g_there = false
	if (num && beginning("info_player_start", home))
	{
		for (new n = random(3); n >= 0 && num > 0; n--)
		{
			new best, Float:most
			for (new i = 0; i < num; i++)
				if (get_distance_f(places[i], home) > most)
					most = get_distance_f(places[i], home), best = i
			g_exit = places[best]
			g_there = true
			if (num > 3)
				places[best] = places[--num]
		}
	}
	else
		g_there = walked_place(g_exit)
}

public round_arm(id)
{
	rules(id, "VIP", "The Counter-Terrorists have to take their VIP to the green way out marked on the screen. It's also won by getting rid of the whole other side. One life a round.")
	if (id != g_vip)
	{
		set_user_rendering(id)
		return
	}
	keep_weapons(id, ONES, sizeof ONES)
	cs_set_user_bpammo(id, CSW_USP, 60)
	cs_set_user_armor(id, 200, CS_ARMOR_VESTHELM)
	set_user_rendering(id, kRenderFxGlowShell, 60, 255, 120, kRenderNormal, 14)
	if (!is_user_bot(id) && !task_exists(SHUT + id))
		set_task(0.4, "shut_shop", SHUT + id, "", 0, "a", 4)
	tell(id, 60, 255, 120, 0.24, 6.0, "You are the VIP!^nGet to the green WAY OUT, behind your friends.")
}

public round_go()
{
	if (!g_vip || !is_user_alive(g_vip))
	{
		round_over(1, "There's no VIP this time.")
		return
	}
	new name[32]
	get_user_name(g_vip, name, charsmax(name))
	tell(0, 60, 255, 120, 0.24, 4.0, "The VIP is %s", name)
}

public killed(victim, killer)
{
	if (victim != g_vip || g_roundState != R_PLAY)
		return
	set_user_rendering(victim)
	if (1 <= killer <= MaxClients && killer != victim && is_user_connected(killer))
		add_frags(killer, 2)
	round_over(1, "The VIP is dead. The Terrorists win!")
}

public round_late()
	round_over(1, "The VIP hasn't got out in time. The Terrorists win!")

public round_second(left)
{
	g_ticks++
	if (!g_there || !is_user_connected(g_vip) || !is_user_alive(g_vip))
	{
		round_over(1, "The VIP is gone. The Terrorists win!")
		return
	}
	keep_weapons(g_vip, ONES, sizeof ONES)
	if (!count_side(1, true))
	{
		round_over(2, "Nobody is left to stop the VIP. The Counter-Terrorists win!")
		return
	}
	new Float:at[3], Float:low[3], Float:top[3]
	pev(g_vip, pev_origin, at)
	low = g_exit
	low[2] -= 24.0
	circle(0, low, REACH, { 60, 255, 120 }, 14)
	circle(0, low, REACH * 0.6, { 60, 255, 120 }, 10)
	top = low
	top[2] += 220.0
	beam(0, low, top, { 60, 255, 120 }, 11, 26, 110)
	if (floatabs(at[2] - g_exit[2]) < 100.0 && floatsqroot((at[0] - g_exit[0]) * (at[0] - g_exit[0]) + (at[1] - g_exit[1]) * (at[1] - g_exit[1])) < REACH)
	{
		add_frags(g_vip, 3)
		FOR_ALIVE(id)
			if (id != g_vip && get_user_team(id) == 2)
				add_frags(id, 1)
		round_over(2, "The VIP is out! The Counter-Terrorists win!")
		return
	}
	show_way()
	bots(at, left)
}

// the way out on everybody's screen, over what's in between; and for their side, the VIP
show_way()
{
	new Float:over[3]
	over = g_exit
	over[2] += 30.0
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		mark(id, 0, over, { 60, 255, 120 }, 3, id == g_vip ? "GET OUT HERE" : get_user_team(id) == 2 ? "Way out" : "Way out: guard it")
		if (get_user_team(id) == 2)
			mark_player(id, 1, g_vip, { 255, 220, 80 }, 3, "VIP")
	}
}

// the VIP lets the others go first; they go around them or ahead, to the way out. Of the Terrorists, some wait there and the rest look
// for them
bots(const Float:at[3], left)
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id))
			continue
		if (id == g_vip)
		{
			if (left < ROUND_TIME - 7)
				bot_goal(id, g_exit, REACH - 40.0, 2)
		}
		else if (get_user_team(id) == 2)
		{
			if (g_job[id] < 35)
				bot_goal(id, g_exit, 380.0, 1)
			else
				bot_goal(id, at, 230.0, 0)
		}
		else if (g_job[id] < 50)
			bot_goal(id, g_exit, 550.0, 1)
		else if (g_job[id] < 80 && g_ticks % 4 == 0) // (they hear where the shots are)
			bot_goal(id, at, 700.0, 0)
	}

public round_look(id, line[], len)
{
	if (!g_there)
		return
	if (g_roundState == R_READY && is_user_alive(g_vip))
		show_way()
	new way[8], Float:me[3]
	way_to(id, g_exit, way, charsmax(way))
	pev(id, pev_origin, me)
	new metres = floatround(get_distance_f(me, g_exit) / 40.0)
	if (id == g_vip)
		formatex(line, len, "The way out is %s (%d m)", way, metres)
	else if (get_user_team(id) == 2)
		formatex(line, len, "Take the VIP to the way out: %s (%d m)", way, metres)
	else
		formatex(line, len, "Stop the VIP. The way out is %s (%d m)", way, metres)
}
