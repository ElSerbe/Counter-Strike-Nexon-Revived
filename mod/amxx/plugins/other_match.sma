// Match: Original as it's played in a competition. A round with knives gives the choice of side; then twelve rounds, everybody
// changes side with the money they began with, and the first to thirteen wins. After each round, what each one did to whom.
// The rules are the ones of the leagues of Counter-Strike. Written from scratch.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>

new g_half = 12 // rounds before the sides change; one more wins (the room's win limit, 13 without one)
enum { M_WAIT, M_KNIVES, M_CHOICE, M_FIRST, M_SECOND, M_OVER }
new const KNIFE[][] = { "weapon_knife" }
new const PISTOLS[][] = { "", "weapon_glock18", "weapon_usp" }

new g_state, Float:g_began, g_wins[3], g_first, g_own, g_money, g_choice, g_votes[2], bool:g_voted[33], bool:g_half_now, g_timer
new g_dealt[33][33], g_hits[33][33], g_round_damage[33], g_all_damage[33], g_kills[33], bool:g_clutch, g_round_kills[33]
new bool:g_fresh // the next spawn is with the first money and a pistol

public plugin_init()
{
	register_plugin("Other: Match", "1.0", "Counter-Strike Nexon: Revived")
	g_own = create_cvar("csnz_own_weapons", "0")
	g_timer = get_cvar_num("mp_c4timer")
	set_cvar_num("mp_c4timer", 40)
	register_message(get_user_msgid("VGUIMenu"), "shop_window_now")
	register_clcmd("client_buy_open", "shop_asked_now")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_TakeDamage, "player", "spared", 0, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 1, true)
	create_cvar("csnz_peace", "")
	ask_places()
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	register_clcmd("say /stay", "say_stay")
	register_clcmd("say /switch", "say_switch")
	register_clcmd("say /damage", "say_damage")
	set_task(0.1, "tick", 0, "", 0, "b")
}

public plugin_end()
{
	set_cvar_num("mp_c4timer", g_timer)
	forget_all()
}

// ---- no shop in the round with knives

public shop_asked_now(id)
{
	if (g_state != M_KNIVES)
		return PLUGIN_CONTINUE
	shut_shop(SHUT + id)
	return PLUGIN_HANDLED
}

public shop_window_now(msg, how, id)
{
	if (g_state != M_KNIVES || get_msg_arg_int(1) != 28)
		return PLUGIN_CONTINUE
	if (1 <= id <= MaxClients && !is_user_alive(id) && !task_exists(COME_IN + id))
		set_task(0.4, "come_in", COME_IN + id)
	return PLUGIN_HANDLED
}

// ---- the rounds are Original's: they begin, end and count by themselves

public tick()
{
	new Float:began = get_gamerules_float("CHalfLifeMultiplay", "csnz_round_start")
	if (began != g_began)
	{
		g_began = began
		round_begins()
	}
	else if ((g_state == M_FIRST || g_state == M_SECOND) && (rounds_won(1) != g_wins[1] || rounds_won(2) != g_wins[2]))
		round_ends(rounds_won(1), rounds_won(2))
	if (g_state == M_CHOICE && get_gametime() > g_choice)
		decide()
}

// some seconds before the next one begins
round_ends(t, ct)
{
	report()
	g_wins[1] = t
	g_wins[2] = ct
	if (g_state == M_FIRST && t + ct == g_half)
	{
		g_state = M_SECOND
		set_task(2.0, "half_time")
	}
}

public half_time()
{
	new t = rounds_won(1), ct = rounds_won(2)
	change_sides()
	set_scores(ct, t)
	g_fresh = true
	client_print_color(0, print_team_default, "^4[Match]^1 Half time: the sides change, with the first money again.")
	g_half_now = true
}

bool:both_here()
{
	new n[3]
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
			n[get_user_team(id)]++
	return n[1] && n[2]
}

round_begins()
{
	new t = rounds_won(1), ct = rounds_won(2), winner = t > g_wins[1] ? 1 : ct > g_wins[2] ? 2 : 0
	for (new id = 1; id <= MaxClients; id++)
	{
		arrayset(g_dealt[id], 0, sizeof g_dealt[])
		arrayset(g_hits[id], 0, sizeof g_hits[])
		g_round_damage[id] = g_round_kills[id] = 0
	}
	g_clutch = false
	g_wins[1] = t
	g_wins[2] = ct
	if (g_fresh)
		set_task(0.3, "begin_again")
	if (g_half_now)
		set_task(2.0, "second_half")
	switch (g_state)
	{
		case M_WAIT:
		{
			if (!both_here())
				return
			g_state = M_KNIVES
			set_pcvar_num(g_own, 1) // (the AI players don't buy)
			new Float:places[MAX_PLACES][3]
			if (get_places(places) > 0) // (they meet half way instead of waiting for each other)
			{
				set_goal(places[0], 350.0, 0)
				set_task(30.0, "look_for_them")
			}
			set_task(0.3, "knives", 0, "", 0, "a", 3)
			set_task(1.5, "say_knives")
		}
		case M_KNIVES:
		{
			if (!winner) // (it began again: somebody came in)
			{
				set_task(0.3, "knives", 0, "", 0, "a", 3)
				set_task(1.5, "say_knives")
				return
			}
			g_first = winner
			clear_goal()
			g_state = M_CHOICE
			set_cvar_string("csnz_peace", "4294967295 4294967295") // (nobody fights while they choose)
			g_choice = floatround(get_gametime()) + 11
			g_votes[0] = g_votes[1] = 0
			arrayset(g_voted, false, sizeof g_voted)
			set_task(1.2, "ask_all") // (once they are up again)
			set_task(0.3, "knives", 0, "", 0, "a", 3)
		}
		case M_FIRST:
		{
			if (t + ct == g_half - 1)
				tell(0, 255, 200, 60, 0.22, 4.0, "The last round of the half")
		}
		case M_SECOND:
		{
			new most = max(t, ct), limit = g_half + 1
			if (most == limit - 1)
				tell(0, 255, 200, 60, 0.22, 4.0, "%s", t == ct ? "All square. The last round!" : t > ct ? "Match point for the Terrorists" : "Match point for the Counter-Terrorists")
		}
	}
}

public second_half()
{
	g_half_now = false
	tell(0, 120, 220, 255, 0.22, 5.0, "SECOND HALF^n%d : %d", rounds_won(1), rounds_won(2))
}

the_rules(text[], most)
{
	new half = g_state <= M_CHOICE ? rounds_of_half() : g_half
	formatex(text, most, "First to %d rounds. After %d the sides change. At the end of each round, /damage says what you did.", half + 1, half)
}

public say_knives()
{
	if (g_state != M_KNIVES)
		return
	new text[128]
	the_rules(text, charsmax(text))
	client_print_color(0, print_team_default, "^4[Match]^1 %s", text)
	tell(0, 255, 200, 60, 0.3, 6.0, "ROUND WITH KNIVES^nThe side that wins it chooses where to begin")
}

public look_for_them()
	if (g_state == M_KNIVES)
		clear_goal()

public knives()
	if (g_state == M_KNIVES || g_state == M_CHOICE)
		FOR_ALIVE(id)
			keep_weapons(id, KNIFE, 1)

public spawned(id)
{
	if (!is_user_alive(id))
		return
	new text[128]
	the_rules(text, charsmax(text))
	rules(id, "Match", text)
	if (g_state == M_KNIVES || g_state == M_CHOICE)
		set_task(0.2, "knives")
}

// ---- which side

public ask_all()
{
	client_print_color(0, print_team_default, "^4[Match]^1 The %s won the round with knives and choose their side.", g_first == 1 ? "Terrorists" : "Counter-Terrorists")
	tell(0, 255, 200, 60, 0.22, 5.0, "The %s won it and choose their side", g_first == 1 ? "Terrorists" : "Counter-Terrorists")
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && !is_user_bot(id) && get_user_team(id) == g_first)
			ask(id)
}

ask(id)
{
	new m = menu_create("You won the round with knives. Your side:", "answered")
	menu_additem(m, "Stay in this one")
	menu_additem(m, "Change")
	menu_for(id, m, 9)
}

public answered(id, menu, item)
{
	menu_destroy(menu)
	if (0 <= item <= 1)
		vote(id, item)
	return PLUGIN_HANDLED
}

public say_stay(id)
	return vote(id, 0)
public say_switch(id)
	return vote(id, 1)
vote(id, what)
{
	if (g_state != M_CHOICE || get_user_team(id) != g_first)
		return PLUGIN_CONTINUE
	if (g_voted[id])
		return PLUGIN_HANDLED
	g_voted[id] = true
	g_votes[what]++
	new people
	for (new o = 1; o <= MaxClients; o++)
		if (is_user_connected(o) && !is_user_bot(o) && get_user_team(o) == g_first)
			people++
	if (g_votes[0] + g_votes[1] >= people) // (nobody else to wait for)
		g_choice = 0
	return PLUGIN_HANDLED
}

decide()
{
	new bool:change = g_votes[1] > g_votes[0]
	g_state = M_FIRST
	set_pcvar_num(g_own, 0)
	set_cvar_string("csnz_peace", "")
	if (change)
		change_sides()
	set_scores(0, 0)
	g_half = rounds_of_half()
	set_cvar_num("mp_winlimit", g_half + 1)
	for (new id = 1; id <= MaxClients; id++)
	{
		g_all_damage[id] = g_kills[id] = 0
		if (!is_user_connected(id))
			continue
		set_user_frags(id, 0)
		cs_set_user_deaths(id, 0)
		if (!is_user_bot(id) && get_user_team(id) == (change ? 3 - g_first : g_first) && !g_voted[id]) // (the question goes away)
			close_menu(id)
	}
	g_fresh = true
	set_cvar_num("sv_restart", 1) // (the game's own: everything from the beginning, in a second)
	set_task(2.5, "say_begins", change ? 1 : 0)
}

public say_begins(changed)
{
	tell(0, 120, 255, 120, 0.22, 5.0, "%s^nTHE MATCH BEGINS", changed ? "They change sides" : "They stay in their side")
	client_print_color(0, print_team_default, "^4[Match]^1 They %s. The match begins!", changed ? "change sides" : "stay in their side")
}

rounds_of_half()
{
	new wins = get_cvar_num("mp_winlimit")
	return wins > 1 ? wins - 1 : 12
}

change_sides()
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
			cs_set_user_team(id, get_user_team(id) == 1 ? CS_TEAM_CT : CS_TEAM_T, CS_NORESET)

set_scores(t, ct)
{
	set_rounds_won(t, ct)
	g_wins[1] = t
	g_wins[2] = ct
}

// a pistol and the first money, for everybody
public begin_again()
{
	g_money = max(800, get_cvar_num("mp_startmoney"))
	FOR_ALIVE(id)
	{
		new names[2][24]
		copy(names[0], charsmax(names[]), "weapon_knife")
		copy(names[1], charsmax(names[]), PISTOLS[get_user_team(id)])
		new bool:bomb = bool:user_has_weapon(id, CSW_C4)
		strip_user_weapons(id)
		if (bomb)
		{
			give_item(id, "weapon_c4")
			cs_set_user_plant(id, 1, 0) // (without it the bomb sites don't know who carries it)
		}
		give_item(id, names[0])
		give_item(id, names[1])
		cs_set_user_bpammo(id, get_weaponid(names[1]), get_user_team(id) == 1 ? 40 : 24)
		cs_set_user_armor(id, 0, CS_ARMOR_NONE)
		cs_set_user_money(id, g_money)
	}
	g_fresh = false
}

// ---- what everybody did

public spared()
	return g_state == M_CHOICE ? HAM_SUPERCEDE : HAM_IGNORED

public hurt(victim, with, attacker, Float:damage)
{
	if (!(1 <= attacker <= MaxClients) || attacker == victim || !is_user_connected(attacker) || get_user_team(attacker) == get_user_team(victim))
		return
	static Float:taken
	pev(victim, pev_dmg_take, taken)
	new done = min(100 - g_dealt[attacker][victim], floatround(taken))
	if (done <= 0)
		return
	g_dealt[attacker][victim] += done
	g_hits[attacker][victim]++
	g_round_damage[attacker] += done
	g_all_damage[attacker] += done
}

public killed(victim, killer)
{
	if (1 <= killer <= MaxClients && killer != victim)
		g_kills[killer]++, g_round_kills[killer]++
	if (g_state != M_FIRST && g_state != M_SECOND)
		return
	if (!g_clutch)
	{
		new n[3], last[3]
		FOR_ALIVE(id)
			if (id != victim)
				n[get_user_team(id)]++, last[get_user_team(id)] = id
		for (new s = 1; s <= 2; s++)
			if (n[s] == 1 && n[3 - s] >= 2)
			{
				g_clutch = true
				new name[32]
				get_user_name(last[s], name, charsmax(name))
				client_print_color(0, print_team_default, "^4[Match]^1 %s, alone against %d.", name, n[3 - s])
			}
	}
}

public say_damage(id)
{
	damage_of(id)
	return PLUGIN_HANDLED
}

damage_of(id)
{
	new name[32], lines
	for (new o = 1; o <= MaxClients; o++)
	{
		if (!is_user_connected(o) || (!g_dealt[id][o] && !g_dealt[o][id]))
			continue
		get_user_name(o, name, charsmax(name))
		client_print_color(id, print_team_default, "^4%s^1: you did %d in %d, they did %d in %d", name, g_dealt[id][o], g_hits[id][o], g_dealt[o][id], g_hits[o][id])
		lines++
	}
	if (!lines)
		client_print_color(id, print_team_default, "^4[Match]^1 Nothing in this round.")
}

report()
{
	if (g_state != M_FIRST && g_state != M_SECOND)
		return
	new best, name[32]
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id))
			continue
		if (g_round_damage[id] + g_round_kills[id] * 30 > (best ? g_round_damage[best] + g_round_kills[best] * 30 : 0))
			best = id
		if (!is_user_bot(id) && 1 <= get_user_team(id) <= 2)
		{
			damage_of(id)
			client_print_color(id, print_team_default, "^4[Match]^1 Your damage a round: %d", g_all_damage[id] / max(1, rounds_won(1) + rounds_won(2)))
		}
	}
	if (!best)
		return
	get_user_name(best, name, charsmax(name))
	client_print_color(0, print_team_default, "^4[Match]^1 The best of the round: %s, %d kills and %d damage.", name, g_round_kills[best], g_round_damage[best])
}
