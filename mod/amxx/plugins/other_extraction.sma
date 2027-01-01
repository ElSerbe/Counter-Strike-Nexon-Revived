// Extraction: everyone for themselves. Boxes with things of value, and a way out that opens somewhere else each time. Whoever gets
// there with what they carry keeps it, for this match and the next ones, and buys their weapons with it. Whoever dies drops it all.
// There are no rounds: each life is a raid of its own, and who gets out goes in again.
// The idea comes from Loner-Strike's plan for one (https://github.com/jamesontucker/Loner-Strike, GPL 3).
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_loot>
#include <nvault>

const CRATE = 5530 // pev_iuser4 of a box of ours. In pev_iuser3, what it's worth; in pev_iuser2, the weapon in it (LOOT, from 1)
const BAG = 5531   // what somebody dead carried
const MAX_BOXES = 40
const STASH_MOST = 99999
const STASH_FIRST = 2000
const POINT = 500 // a point of the scoreboard
const Float:OPEN = 45.0
const Float:SHUT_FOR = 12.0
const Float:HOLD = 4.0
const Float:WIDE = 120.0

new const START[][] = { "weapon_knife", "weapon_usp" }
new const KIT_NAME[][] = { "Only the pistol", "Pistol and armor", "MP5 and armor", "M3 and armor", "AK-47 and armor", "M4A1 and armor", "AWP and armor" }
new const KIT_GUN[][] = { "", "", "weapon_mp5", "weapon_m3", "weapon_ak47", "weapon_m4a1", "weapon_awp" }
new const KIT_COST[] = { 0, 200, 700, 800, 1400, 1500, 2200 }
// what boxes there are: how many of each ten, what they're worth and their color
new const KIND_WORTH[][2] = { { 250, 600 }, { 700, 1200 }, { 1800, 3000 } }
new const KIND_COLOR[][3] = { { 200, 220, 255 }, { 60, 140, 255 }, { 255, 190, 30 } }
new const RED[3] = { 255, 60, 60 }
new const GREEN[3] = { 60, 255, 110 }

new g_carry[33], g_stash[33], g_out[33], g_kit[33], bool:g_known[33], bool:g_asked[33], Float:g_since[33], Float:g_in[33], g_greed[33], bool:g_lurks[33]
new g_boxes[MAX_BOXES], Float:g_boxAt[MAX_BOXES][3], g_nboxes
new Float:g_exits[MAX_PLACES][3], g_nexits, g_exit = -1, bool:g_open, Float:g_until
new Float:g_sites[24][3], g_nsites = -1
new g_vault, g_ticks, g_put
new g_paid[33] // the weapons paid for this life, from 1 (0: not yet): the game brings everybody back when a match begins, and it cost them twice or three times

public plugin_precache()
{
	precache_beam()
	precache_box()
}

public plugin_init()
{
	register_plugin("Other: Extraction", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	ask_places()
	create_cvar("csnz_goals", "")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "dying", 0, true)
	new const SAY[][] = { "say /kit", "say_team /kit", "say /stash", "say_team /stash" }
	for (new i = 0; i < sizeof SAY; i++)
		register_clcmd(SAY[i], "kits")
	g_vault = nvault_open("csnz_extraction")
	set_task(0.2, "touching", 0, "", 0, "b")
	set_task(1.0, "second", 0, "", 0, "b")
}

public plugin_end()
{
	for (new id = 1; id <= MaxClients; id++)
		save(id)
	if (g_vault != INVALID_HANDLE)
		nvault_close(g_vault)
	forget_all()
}

public client_putinserver(id)
{
	g_carry[id] = g_out[id] = g_kit[id] = 0
	g_stash[id] = STASH_FIRST
	g_known[id] = g_asked[id] = false
	g_paid[id] = 0
	g_in[id] = 0.0
}

public client_disconnected(id)
{
	drop(id)
	save(id)
	g_known[id] = false
}

// ---- what people keep: what they've taken out, and the weapons they go in with

save(id)
{
	if (!g_known[id] || is_user_bot(id) || g_vault == INVALID_HANDLE)
		return
	new name[32], v[24]
	get_user_name(id, name, charsmax(name))
	formatex(v, charsmax(v), "%d %d", g_stash[id], g_kit[id])
	nvault_set(g_vault, name, v)
}

recall(id)
{
	g_known[id] = true
	if (is_user_bot(id))
	{
		g_stash[id] = random_num(500, 5000)
		return
	}
	new name[32], v[24], a[8], b[8], when
	get_user_name(id, name, charsmax(name))
	if (g_vault != INVALID_HANDLE && nvault_lookup(g_vault, name, v, charsmax(v), when) && parse(v, a, charsmax(a), b, charsmax(b)) == 2)
	{
		g_stash[id] = clamp(str_to_num(a), 0, STASH_MOST)
		g_kit[id] = clamp(str_to_num(b), 0, sizeof KIT_COST - 1)
		g_asked[id] = true
	}
}

// ---- going in

public spawned(id)
	if (is_user_alive(id))
	{
		if (!g_known[id])
			recall(id)
		g_carry[id] = 0
		g_in[id] = 0.0
		g_since[id] = get_gametime()
		g_greed[id] = random_num(800, 3000)
		g_lurks[id] = !random(7)
		rules(id, "Extraction", "Open the boxes and take what's in them to the way out while it's open. If you die, you lose it. What you take out buys your weapons: /kit")
		set_task(0.2, "arm", id)
	}

public arm(id)
{
	if (!is_user_alive(id))
		return
	keep_weapons(id, START, sizeof START)
	cs_set_user_armor(id, 0, CS_ARMOR_NONE)
	cs_set_user_bpammo(id, CSW_USP, 48)
	engclient_cmd(id, "weapon_usp")
	if (is_user_bot(id))
	{
		// what they can pay, and not always the best of it
		new most
		if (!g_paid[id]) // (after a few deaths in a row they all had only the pistol: what they find elsewhere isn't seen)
			g_stash[id] = max(g_stash[id], random_num(200, 3000))
		while (most + 1 < sizeof KIT_COST && KIT_COST[most + 1] <= g_stash[id])
			most++
		if (!g_paid[id])
			g_kit[id] = random_num(most / 2, most)
	}
	else if (!g_asked[id])
	{
		kits(id)
		return
	}
	pay_kit(id)
}

pay_kit(id)
{
	new kit = g_paid[id] ? g_paid[id] - 1 : g_kit[id]
	while (!g_paid[id] && KIT_COST[kit] > g_stash[id])
		kit--
	if (kit)
	{
		if (!g_paid[id])
			g_stash[id] -= KIT_COST[kit]
		cs_set_user_armor(id, 100, CS_ARMOR_VESTHELM)
		if (KIT_GUN[kit][0])
			loot(id, KIT_GUN[kit])
	}
	g_paid[id] = kit + 1
	g_since[id] = 0.0 // (once each life)
	if (!is_user_bot(id))
		client_print_color(id, print_team_default, "^4[Extraction]^1 %s, $%d. You have $%d left. ^4/kit^1 to go in with something else.", KIT_NAME[kit], KIT_COST[kit], g_stash[id])
	save(id)
}

public kits(id)
{
	new m = menu_create("Your weapons for the next lives", "chosen"), line[64]
	for (new i = 0; i < sizeof KIT_COST; i++)
	{
		formatex(line, charsmax(line), "%s%s  \y$%d", KIT_COST[i] > g_stash[id] ? "\d" : "", KIT_NAME[i], KIT_COST[i])
		menu_additem(m, line)
	}
	menu_setprop(m, MPROP_PERPAGE, 0)
	menu_setprop(m, MPROP_EXIT, MEXIT_FORCE)
	menu_for(id, m, 15)
	return PLUGIN_HANDLED
}

public chosen(id, m, item)
{
	menu_destroy(m)
	if (item < 0 || item >= sizeof KIT_COST || !is_user_connected(id))
		return PLUGIN_HANDLED
	g_kit[id] = item
	g_asked[id] = true
	// (at once, if they have just come in)
	if (is_user_alive(id) && g_since[id] > 0.0 && get_gametime() - g_since[id] < 25.0 && !g_carry[id])
		pay_kit(id)
	else
	{
		client_print_color(id, print_team_default, "^4[Extraction]^1 %s, from your next life. You have $%d.", KIT_NAME[item], g_stash[id])
		save(id)
	}
	return PLUGIN_HANDLED
}

// ---- what somebody carries, on the ground

public dying(id, killer)
{
	if (1 <= killer <= MaxClients && killer != id && is_user_alive(killer))
	{
		g_carry[killer] += 150
		set_user_health(killer, min(100, get_user_health(killer) + 20))
	}
	g_paid[id] = 0
	drop(id)
}

drop(id)
{
	new gun
	for (new i = 0; i < sizeof LOOT && !gun; i++)
		if (is_user_alive(id) && user_has_weapon(id, get_weaponid(LOOT[i])))
			gun = i + 1
	if (g_carry[id] > 0 || gun)
	{
		new Float:at[3]
		pev(id, pev_origin, at)
		put_box(at, BAG, g_carry[id], gun, RED, 40.0)
	}
	g_carry[id] = 0
	g_in[id] = 0.0
}

put_box(const Float:at[3], kind, worth, gun, const color[3], Float:lasts)
{
	new e = box_at(at, kind, color)
	if (!e)
		return
	set_pev(e, pev_iuser3, worth)
	set_pev(e, pev_iuser2, gun)
	set_pev(e, pev_fuser4, lasts > 0.0 ? get_gametime() + lasts : 0.0)
	if (g_nboxes < MAX_BOXES)
	{
		g_boxes[g_nboxes] = e
		g_boxAt[g_nboxes++] = at
	}
}

gone(i) // the box i of the list
{
	new e = g_boxes[i]
	set_pev(e, pev_iuser4, 0)
	set_pev(e, pev_solid, SOLID_NOT)
	set_pev(e, pev_flags, pev(e, pev_flags) | FL_KILLME)
	g_boxes[i] = g_boxes[--g_nboxes]
	g_boxAt[i] = g_boxAt[g_nboxes]
}

new_crate()
{
	new found, which = -1, Float:at[3], num = g_nsites > 0 ? g_nsites : min(g_nspots, sizeof g_spots)
	for (new i = 0; i < num; i++)
	{
		at = g_nsites > 0 ? g_sites[i] : g_spots[i]
		new bool:free = true
		for (new k = 0; k < g_nboxes && free; k++)
			free = get_distance_f(at, g_boxAt[k]) > 150.0
		FOR_ALIVE(id) // (not under somebody's nose)
		{
			new Float:me[3]
			pev(id, pev_origin, me)
			if (get_distance_f(me, at) < 350.0)
				free = false
		}
		if (free && !random(++found))
			which = i
	}
	if (which < 0)
		return
	at = g_nsites > 0 ? g_sites[which] : g_spots[which]
	new luck = random(10), kind = luck < 6 ? 0 : luck < 9 ? 1 : 2
	g_put++
	put_box(at, CRATE, random_num(KIND_WORTH[kind][0], KIND_WORTH[kind][1]) / 50 * 50, random(3) ? 0 : 1 + random(sizeof LOOT), KIND_COLOR[kind], 0.0)
}

// ---- five times a second: who is on a box, and who is at the way out

public touching()
{
	new Float:at[3], Float:now = get_gametime()
	FOR_ALIVE(id)
	{
		pev(id, pev_origin, at)
		for (new i = 0; i < g_nboxes; i++)
			if (floatabs(at[2] - g_boxAt[i][2]) < 75.0 && flat(at, g_boxAt[i]) < 55.0)
			{
				take(id, i)
				break
			}
		if (!g_open || flat(at, g_exits[g_exit]) > WIDE || floatabs(at[2] - g_exits[g_exit][2]) > 90.0 || !g_carry[id])
			g_in[id] = 0.0
		else if (g_in[id] <= 0.0)
			g_in[id] = now
		else if (now - g_in[id] >= HOLD)
			get_out(id)
	}
}

Float:flat(const Float:a[3], const Float:b[3])
	return floatsqroot((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]))

take(id, i)
{
	new e = g_boxes[i], worth, gun
	if (pev_valid(e))
	{
		worth = pev(e, pev_iuser3)
		gun = pev(e, pev_iuser2)
	}
	gone(i)
	g_carry[id] += worth
	if (gun && !carries_loot(id))
		loot(id, LOOT[gun - 1])
	else if (worth)
		tell(id, 255, 220, 80, 0.62, 2.0, "+ $%d", worth)
	set_user_health(id, min(100, get_user_health(id) + 10))
	client_cmd(id, "spk items/gunpickup2")
}

get_out(id)
{
	new worth = g_carry[id], name[32]
	g_carry[id] = 0
	g_in[id] = 0.0
	g_paid[id] = 0
	g_out[id] += worth
	g_stash[id] = min(STASH_MOST, g_stash[id] + worth)
	save(id)
	get_user_name(id, name, charsmax(name))
	log_amx("Extraction: %s got out with $%d ($%d in this match)", name, worth, g_out[id])
	client_print_color(0, print_team_default, "^4[Extraction]^1 %s got out with ^4$%d^1 ($%d in this match).", name, worth, g_out[id])
	tell(id, 120, 255, 120, 0.3, 4.0, "You got out with $%d!^nYou have $%d for your weapons", worth, g_stash[id])
	client_cmd(id, "spk radio/rounddraw")
	strip_user_weapons(id)
	set_user_health(id, 100)
	ExecuteHamB(Ham_CS_RoundRespawn, id) // (and in again, somewhere else)
}

// ---- once a second

public second()
{
	g_ticks++
	remember()
	places()
	new Float:now = get_gametime()
	for (new i = g_nboxes - 1; i >= 0; i--)
	{
		new Float:until
		if (pev_valid(g_boxes[i]))
		{
			pev(g_boxes[i], pev_fuser4, until)
			if (until <= 0.0 || until > now)
				continue
			gone(i)
		}
		else
		{
			g_boxes[i] = g_boxes[--g_nboxes]
			g_boxAt[i] = g_boxAt[g_nboxes]
		}
	}
	new crates, people = 0
	for (new i = 0; i < g_nboxes; i++)
		if (pev(g_boxes[i], pev_iuser4) == CRATE)
			crates++
	FOR_ALIVE(id)
		people++
	// (the first ones at once; later one every four seconds or so for ten players, for what there is to take not to grow without end)
	if (people && crates < min(8 + people / 2, 20) && (g_put < 8 + people / 2 || g_ticks % max(2, 40 / people) == 0))
		new_crate()
	way_out(now)
	for (new id = 1; id <= MaxClients; id++)
		if (is_user_connected(id) && 1 <= get_user_team(id) <= 2)
		{
			if (get_user_frags(id) != g_out[id] / POINT) // (what counts is what you take out)
			{
				set_user_frags(id, g_out[id] / POINT)
				send_score(id)
			}
			if (!is_user_bot(id))
				show(id, now)
		}
	send_bots(now)
}

places() // the ways out first, and then the corners for the boxes
{
	if (!g_nexits)
	{
		new num = get_places(g_exits)
		if (num > 0)
		{
			g_nexits = num
			ask_corners()
		}
		else if (!num && g_nspots > 12) // nobody knows this map: where people have been
		{
			for (new i = 0; i < 4; i++)
				g_exits[i] = g_spots[i * (min(g_nspots, sizeof g_spots) / 4)]
			g_nexits = 4
			g_nsites = 0
		}
		return
	}
	if (g_nsites < 0)
	{
		new text[8]
		get_cvar_string("csnz_places", text, charsmax(text))
		if (text[0] != '?')
			g_nsites = corners(g_sites, sizeof g_sites)
	}
}

way_out(Float:now)
{
	if (!g_nexits || now < g_until)
		return
	if (g_exit >= 0 && !g_open)
	{
		g_open = true
		g_until = now + OPEN
		client_cmd(0, "spk radio/moveout")
		for (new id = 1; id <= MaxClients; id++)
			if (is_user_connected(id) && !is_user_bot(id))
				tell(id, 120, 255, 120, 0.24, 3.0, "The way out is open!")
		return
	}
	// the next one: another, and not next to the last
	new last = g_exit, found
	for (new i = 0; i < g_nexits; i++)
		if (i != last && (last < 0 || g_nexits < 3 || flat(g_exits[i], g_exits[last]) > 800.0) && !random(++found))
			g_exit = i
	if (!found)
		g_exit = (last + 1) % g_nexits
	g_open = false
	g_until = now + SHUT_FOR
	client_cmd(0, "spk buttons/button2")
}

show(id, Float:now)
{
	new Float:me[3], way[8], left = max(0, floatround(g_until - now))
	pev(id, pev_origin, me)
	if (g_exit < 0)
	{
		tell(id, 200, 220, 255, 0.08, 1.2, "You carry $%d and have $%d", g_carry[id], g_stash[id])
		return
	}
	new Float:far_ = flat(me, g_exits[g_exit])
	way_to(id, g_exits[g_exit], way, charsmax(way))
	if (g_in[id] > 0.0)
		tell(id, 120, 255, 120, 0.08, 1.2, "Getting out with $%d... %d", g_carry[id], max(1, floatround(HOLD - (now - g_in[id]), floatround_ceil)))
	else if (g_open)
		tell(id, left < 12 ? 255 : 120, left < 12 ? 120 : 255, 120, 0.08, 1.2, "You carry $%d and have $%d^nWay out: %s, %d m, %d seconds more", g_carry[id], g_stash[id], way, floatround(far_ / 40.0), left)
	else
		tell(id, 200, 220, 255, 0.08, 1.2, "You carry $%d and have $%d^nNext way out: %s, %d m, opens in %d", g_carry[id], g_stash[id], way, floatround(far_ / 40.0), left)
	mark(id, 0, g_exits[g_exit], g_open ? GREEN : RED, 2, g_open ? "Way out" : "Next way out")
	if (far_ > 3000.0)
		return
	new Float:a[3], Float:b[3]
	a = g_exits[g_exit]
	b = a
	a[2] -= 30.0
	b[2] += 900.0
	beam(id, a, b, g_open ? GREEN : RED, 11, 40, 130)
	if (far_ < 1200.0)
		circle(id, a, WIDE, g_open ? GREEN : RED, 12)
}

// ---- the AI players: the box they would do best to go for, and the way out when they carry enough, or are badly hurt

send_bots(Float:now)
{
	static text[1500], one[64], bool:taken[MAX_BOXES]
	text[0] = 0
	arrayset(taken, false, sizeof taken)
	new Float:left = g_until - now, Float:me[3]
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id))
			continue
		pev(id, pev_origin, me)
		new bool:enough = g_carry[id] >= g_greed[id] || (g_carry[id] > 300 && get_user_health(id) < 45)
		if (g_exit >= 0 && (enough || g_in[id] > 0.0 || g_lurks[id]))
		{
			new Float:walk = flat(me, g_exits[g_exit]) * 1.4 / 230.0
			if (!g_open || walk + HOLD < left) // (they get there in time)
			{
				formatex(one, charsmax(one), "%d %.0f %.0f %.0f %d 1;", id, g_exits[g_exit][0], g_exits[g_exit][1], g_exits[g_exit][2], enough || g_carry[id] > 0 && g_in[id] > 0.0 ? 70 : 450)
				add(text, charsmax(text), one)
				continue
			}
		}
		new which = -1, Float:best, Float:score
		for (new i = 0; i < g_nboxes; i++)
		{
			if (taken[i] || !pev_valid(g_boxes[i]))
				continue
			score = (200.0 + pev(g_boxes[i], pev_iuser3)) / (400.0 + get_distance_f(me, g_boxAt[i]))
			if (score > best)
				best = score, which = i
		}
		if (which < 0)
			continue
		taken[which] = true
		formatex(one, charsmax(one), "%d %.0f %.0f %.0f 30 0;", id, g_boxAt[which][0], g_boxAt[which][1], g_boxAt[which][2])
		add(text, charsmax(text), one)
	}
	set_cvar_string("csnz_goals", text)
}
