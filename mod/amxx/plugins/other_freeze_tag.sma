// Freeze Tag: nobody dies. Whoever should is frozen where they stand, until somebody of their side stays next to them for a moment.
// A side that is frozen whole loses the round.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

const Float:NEAR = 95.0
const Float:THAW = 2.5
const Float:MELTS = 45.0 // seconds until the ice melts by itself
new bool:g_ice[33], Float:g_thaw[33], Float:g_since[33], Float:g_safe[33], g_wins[3], g_over, g_helper[33], Float:g_view[33][3], g_saves[33]

public plugin_precache()
	precache_beam()

public plugin_init()
{
	register_plugin("Other: Freeze Tag", "1.0", "Counter-Strike Nexon: Revived")
	bots_ready()
	create_cvar("csnz_freeze_respawn", "1") // who is freed starts again at a beginning of their side, as in Quake; 0: right where they were
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt_after", 1, true)
	register_forward(FM_CmdStart, "command")
	set_task(0.25, "watch", 0, "", 0, "b")
	set_task(1.0, "show", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

public client_putinserver(id)
	g_ice[id] = false

public client_disconnected(id)
{
	g_ice[id] = false
	leave_alone(id, false)
	calm(id, false)
}

public spawned(id)
{
	if (!is_user_alive(id))
		return
	rules(id, "Freeze Tag", "Nobody dies: they freeze. Stand next to a frozen friend to free them. Freeze the whole other side to win the round.")
	melt(id, false)
	g_safe[id] = get_gametime() + 3.0
}

// (more health than any shot takes away: how much they have really left is known after the hit)
new Float:g_had[33]
public hurt(victim, with, attacker, Float:damage, bits)
{
	if (g_ice[victim] || g_over || get_gametime() < g_safe[victim])
		return HAM_SUPERCEDE
	if (!(1 <= attacker <= MaxClients)) // (a pit, a fall: there nobody could free them, so they come back at their beginning)
		return HAM_IGNORED
	pev(victim, pev_health, g_had[victim])
	set_pev(victim, pev_health, g_had[victim] + 5000.0)
	return HAM_IGNORED
}

public hurt_after(victim, with, attacker, Float:damage, bits)
{
	if (g_ice[victim] || g_over || get_gametime() < g_safe[victim] || !is_user_alive(victim) || !(1 <= attacker <= MaxClients))
		return
	new Float:left
	pev(victim, pev_health, left)
	left -= 5000.0
	if (left >= 1.0)
	{
		set_pev(victim, pev_health, left)
		return
	}
	set_pev(victim, pev_health, 1.0)
	freeze(victim)
	if (1 <= attacker <= MaxClients && attacker != victim && is_user_connected(attacker) && get_user_team(attacker) != get_user_team(victim))
	{
		new name[32]
		get_user_name(victim, name, charsmax(name))
		tell(attacker, 120, 210, 255, 0.62, 1.4, "You have frozen %s", name)
		add_frags(attacker, 1)
	}
}

freeze(id)
{
	g_ice[id] = true
	g_since[id] = get_gametime()
	g_thaw[id] = 0.0
	pev(id, pev_v_angle, g_view[id])
	set_pev(id, pev_velocity, Float:{ 0.0, 0.0, 0.0 })
	set_user_rendering(id, kRenderFxGlowShell, 60, 160, 255, kRenderNormal, 60)
	leave_alone(id, true)
	calm(id, true)
	client_cmd(0, "spk debris/bustglass%d", random_num(1, 3))
	message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, id)
	write_short(1 << 12)
	write_short(1 << 12)
	write_short(4) // (it stays)
	write_byte(60)
	write_byte(150)
	write_byte(255)
	write_byte(70)
	message_end()
}

melt(id, bool:say)
{
	new bool:was = g_ice[id]
	g_ice[id] = false
	g_thaw[id] = 0.0
	leave_alone(id, false)
	calm(id, false)
	if (!was)
		return
	set_user_rendering(id)
	set_user_health(id, 100)
	ExecuteHamB(Ham_CS_Player_ResetMaxSpeed, id)
	g_safe[id] = get_gametime() + 1.5
	message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, id)
	write_short(1 << 10)
	write_short(0)
	write_short(0)
	write_byte(60)
	write_byte(150)
	write_byte(255)
	write_byte(70)
	message_end()
	if (say)
	{
		if (get_cvar_num("csnz_freeze_respawn"))
			ExecuteHamB(Ham_CS_RoundRespawn, id)
		tell(id, 120, 255, 160, 0.3, 1.6, "You are free!")
	}
}

public command(id, uc)
{
	if (!g_ice[id] || !is_user_alive(id))
		return FMRES_IGNORED
	set_uc(uc, UC_Buttons, 0)
	set_uc(uc, UC_ForwardMove, 0.0)
	set_uc(uc, UC_SideMove, 0.0)
	set_uc(uc, UC_UpMove, 0.0)
	set_uc(uc, UC_Impulse, 0)
	return FMRES_HANDLED
}

public watch()
{
	new Float:now = get_gametime(), left[3], all[3], Float:me[3], Float:at[3]
	arrayset(g_helper, 0, sizeof g_helper)
	FOR_ALIVE(id)
	{
		new team = get_user_team(id)
		if (!(1 <= team <= 2))
			continue
		all[team]++
		if (!g_ice[id])
		{
			left[team]++
			continue
		}
		set_user_maxspeed(id, 1.0)
		pev(id, pev_origin, me)
		new helper
		FOR_ALIVE(o)
			if (o != id && !g_ice[o] && get_user_team(o) == team)
			{
				pev(o, pev_origin, at)
				if (get_distance_f(me, at) < NEAR)
				{
					helper = o
					break
				}
			}
		if (helper)
		{
			g_thaw[id] += 0.25
			beam(0, at, me, { 120, 210, 255 }, 3, 8, 160)
			if (!is_user_bot(helper))
				tell(helper, 120, 210, 255, 0.62, 0.5, "Freeing... %d%%", floatround(g_thaw[id] / THAW * 100.0))
		}
		else
			g_thaw[id] = floatmax(0.0, g_thaw[id] - 0.1)
		if (g_thaw[id] >= THAW || now - g_since[id] > MELTS)
		{
			melt(id, true)
			left[team]++
			if (helper)
			{
				add_frags(helper, 1)
				g_saves[helper]++
			}
		}
	}
	if (g_over)
	{
		if (--g_over <= 0)
			again()
		return
	}
	bots()
	for (new side = 1; side <= 2; side++)
		if (all[side] && !left[side] && left[3 - side])
		{
			g_wins[3 - side]++
			g_over = 20 // (five seconds)
			set_team_scores(g_wins[1], g_wins[2])
			match_decided(g_wins[3 - side])
			tell(0, 120, 210, 255, 0.24, 4.5, "The %s are all frozen!^nThe round is for the %s.", side == 1 ? "Terrorists" : "Counter-Terrorists", side == 1 ? "Counter-Terrorists" : "Terrorists")
			client_cmd(0, "spk ambience/thunder_clap")
			break
		}
}

again()
{
	g_over = 0
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
		{
			melt(id, false)
			ExecuteHamB(Ham_CS_RoundRespawn, id)
		}
}

// the nearest of theirs that is frozen, for each AI player that is free and has nobody nearer going there
bots()
{
	new bool:busy[33], Float:me[3], Float:at[3]
	FOR_ALIVE(ice)
	{
		if (!g_ice[ice])
			continue
		pev(ice, pev_origin, at)
		for (new n = 0; n < 2; n++) // (two of them for each: one may fall)
		{
			new Float:best = 2500.0, who
			FOR_ALIVE(id)
				if (is_user_bot(id) && !g_ice[id] && !busy[id] && get_user_team(id) == get_user_team(ice))
				{
					pev(id, pev_origin, me)
					new Float:away = get_distance_f(me, at)
					if (away < best)
						best = away, who = id
				}
			if (!who)
				break
			busy[who] = true
			bot_goal(who, at, NEAR - 20.0, best < 500.0 ? 2 : 0)
		}
	}
	FOR_ALIVE(id)
		if (is_user_bot(id) && !busy[id])
			bot_free(id)
}

public show()
{
	new free[3], ice[3]
	FOR_ALIVE(id)
		if (1 <= get_user_team(id) <= 2)
			if (g_ice[id])
				ice[get_user_team(id)]++
			else
				free[get_user_team(id)]++
	if (free[1] + ice[1] && free[2] + ice[2])
		match_rounds(7, 21, false)
	set_team_scores(g_wins[1], g_wins[2])
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && !is_user_bot(id))
		{
			new line[64]
			if (g_ice[id])
				formatex(line, charsmax(line), "^nYou are frozen! Free in %d, or when a friend comes.", max(0, floatround(MELTS - get_gametime() + g_since[id])))
			tell(id, 120, 210, 255, 0.08, 1.2, "Terrorists: %d free, %d frozen   Counter-Terrorists: %d free, %d frozen^nRounds: %d - %d%s", free[1], ice[1], free[2], ice[2], g_wins[1], g_wins[2], line)
		}
}
