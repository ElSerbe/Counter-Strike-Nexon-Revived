// Red Rover (from Quake III's servers): whoever is killed plays for the other side from then on. The round is over when a side has
// nobody left, or its time is; whoever made the most kills in it wins it. Nobody waits: they come back at once.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

const ROUND = 180 // seconds
const REST = 7
new g_left = ROUND, g_rest, g_round, g_kills[33], g_won[33], bool:g_moves[33], bool:g_mixing

public plugin_init()
{
	register_plugin("Other: Red Rover", "1.0", "Counter-Strike Nexon: Revived")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	set_task(1.0, "watch", 0, "", 0, "b")
	bots_ready()
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

public client_putinserver(id)
{
	g_kills[id] = g_won[id] = 0
	g_moves[id] = false
}

public client_disconnected(id)
	g_moves[id] = false

public spawned(id)
	if (is_user_alive(id))
		rules(id, "Red Rover", "Whoever is killed changes sides. The round ends when a side has nobody left: whoever has the most kills wins it.")

public hurt(victim, with, attacker, Float:damage, bits)
	return g_rest ? HAM_SUPERCEDE : HAM_IGNORED

public killed(victim, killer)
{
	if (g_mixing || g_rest)
		return
	new team = get_user_team(victim)
	if (!(1 <= team <= 2) || !(1 <= killer <= MaxClients) || killer == victim || !is_user_connected(killer) || get_user_team(killer) == team)
		return
	g_kills[killer]++
	g_moves[victim] = true
	set_task(0.6, "move", victim) // (after what the game does with a death: whose it was, the score)
}

public move(id)
{
	if (!g_moves[id] || !is_user_connected(id) || g_rest)
		return
	g_moves[id] = false
	new team = get_user_team(id)
	if (!(1 <= team <= 2))
		return
	cs_set_user_team(id, team == 1 ? CS_TEAM_CT : CS_TEAM_T, CS_NORESET) // (they keep their character)
	tell(id, team == 1 ? 90 : 255, team == 1 ? 150 : 90, team == 1 ? 255 : 60, 0.3, 2.5, "You are with the %s now!", team == 1 ? "Counter-Terrorists" : "Terrorists")
	alone()
}

count(side)
{
	new num
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && get_user_team(id) == side)
			num++
	return num
}

alone()
{
	new t = count(1), ct = count(2)
	if (t + ct > 1 && (!t || !ct))
		over(t ? "Everybody is a Terrorist!" : "Everybody is a Counter-Terrorist!")
}

best_of(const list[33])
{
	new best
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && list[id] > 0 && (!best || list[id] > list[best]))
			best = id
	return best
}

over(const why[])
{
	if (g_rest)
		return
	g_rest = REST
	new best = best_of(g_kills), name[32]
	if (best)
	{
		get_user_name(best, name, charsmax(name))
		g_won[best]++
		add_frags(best, 3)
		tell(0, 255, 220, 80, 0.24, 5.0, "%s^n%s wins the round with %d kills.", why, name, g_kills[best])
		client_print_color(0, print_team_default, "^4[Red Rover]^1 %s ^3%s^1 wins the round with %d kills (%d rounds won).", why, name, g_kills[best], g_won[best])
	}
	else
		tell(0, 255, 220, 80, 0.24, 5.0, "%s", why)
	client_cmd(0, "spk buttons/bell1")
}

// two sides as even as they can be, by turns from a random one, and everybody at their beginning
again()
{
	new list[33], num, other
	for (new id = 1; id <= MaxClients; id++)
	{
		g_kills[id] = 0
		g_moves[id] = false
		if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
			list[num++] = id
	}
	for (new i = num - 1; i > 0; i--)
	{
		new k = random(i + 1), was = list[i]
		list[i] = list[k]
		list[k] = was
	}
	other = random(2)
	g_mixing = true
	for (new i = 0; i < num; i++)
	{
		new side = (i + other) % 2 + 1
		if (get_user_team(list[i]) != side)
			cs_set_user_team(list[i], side == 1 ? CS_TEAM_T : CS_TEAM_CT, CS_NORESET)
	}
	for (new i = 0; i < num; i++)
		ExecuteHamB(Ham_CS_RoundRespawn, list[i])
	g_mixing = false
	g_left = ROUND
	g_round++
}

public watch()
{
	new t = count(1), ct = count(2)
	if (g_rest)
	{
		if (--g_rest <= 0)
			again()
	}
	else if (t + ct > 1)
	{
		alone()
		bots_close_in(2)
		if (!g_rest && --g_left <= 0)
			over("The time is over!")
	}
	new best = best_of(g_kills), name[32], line[64]
	if (best)
	{
		get_user_name(best, name, charsmax(name))
		formatex(line, charsmax(line), "^nFirst: %s, %d", name, g_kills[best])
	}
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && !is_user_bot(id) && !g_rest)
			tell(id, 255, 220, 80, 0.08, 1.2, "Terrorists: %d   Counter-Terrorists: %d   %d:%02d^nYour kills: %d   Rounds won: %d%s", t, ct, g_left / 60, g_left % 60, g_kills[id], g_won[id], line)
}
