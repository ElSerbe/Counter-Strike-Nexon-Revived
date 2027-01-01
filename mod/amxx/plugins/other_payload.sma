// Payload: a bomb on wheels in the middle of the map. The side that has people beside it, and the other nobody, pushes it along its
// way to the other side's base. Each part of the way into their half gives a point, and getting there blows the base up: 15 more.
// The idea is Team Fortress 2's Payload and Overwatch's Push; none of their code or files is here. The way is worked out by
// botassist for each map ("?way", its other_way.inl).
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

const MOST = 48
const Float:BESIDE = 165.0
const Float:EVERY = 0.1
const Float:LEFT_ALONE = 14.0 // seconds until it starts to go back to the middle by itself
const PARTS = 10              // of each half, a point each
const THERE = 15              // points for getting to their base
const REST = 9
const CART = 5551             // pev_iuser4 of ours
new const COLORS[3][3] = { { 220, 220, 220 }, { 255, 70, 40 }, { 60, 130, 255 } }
new const SIDES[3][] = { "nobody", "Terrorists", "Counter-Terrorists" }
// (the bomb of the game's Villa; its floor is that far under its origin)
new const g_models[][] = { "models/ptn_villa/villa_bomb01.mdl", "models/voxel/common/common_a_barrelbomb01.mdl", "models/w_weaponbox.mdl" }
new const Float:g_floor[] = { 103.0, 0.0, 0.0 }

new Float:g_way[MOST][3], Float:g_far[MOST], g_num = -1, Float:g_len
new g_model, g_class, g_sprite, g_cart, Float:g_pos, g_best[3], g_rest, Float:g_pushed, g_side, g_pushers, bool:g_both
new g_points[3], g_waited, g_did[33]

public plugin_precache()
{
	precache_beam()
	while (g_model < sizeof g_models - 1 && !file_exists(g_models[g_model], true))
		g_model++
	precache_model(g_models[g_model])
	g_sprite = precache_model("sprites/zerogxplode.spr")
}

public plugin_init()
{
	register_plugin("Other: Payload", "1.0", "Counter-Strike Nexon: Revived")
	set_pcvar_string(create_cvar("csnz_places", ""), "?way")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	g_class = engfunc(EngFunc_AllocString, "info_target")
	bots_ready()
	set_task(EVERY, "roll", 0, "", 0, "b")
	set_task(1.0, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

public client_putinserver(id)
	g_did[id] = 0

public spawned(id)
	if (is_user_alive(id))
		rules(id, "Payload", "Walk beside the bomb and it rolls to THEIR base. It stops with an enemy beside it. Kills give no points.")

public killed()
	put_scores() // (the game has just added the kill)

// Half way, the game changes everybody's side and swaps the two scores: ours are swapped too, and the bomb starts again
put_scores()
{
	new a = team_score(1), b = team_score(2)
	if (abs(a - g_points[2]) + abs(b - g_points[1]) < abs(a - g_points[1]) + abs(b - g_points[2]))
	{
		new other = g_points[1]
		g_points[1] = g_points[2]
		g_points[2] = other
		if (g_cart)
			put_cart()
	}
	set_team_scores(g_points[1], g_points[2])
}

// ---- the way

read_way()
{
	static text[1100]
	new one[48], x[12], y[12], z[12]
	get_cvar_string("csnz_places", text, charsmax(text))
	if (!text[0] || text[0] == '?')
	{
		if (get_gametime() > 25.0)
			g_num = 0
		return
	}
	g_num = 0
	while (g_num < MOST && text[0])
	{
		strtok(text, one, charsmax(one), text, charsmax(text), ';')
		if (parse(one, x, charsmax(x), y, charsmax(y), z, charsmax(z)) < 3)
			break
		g_way[g_num][0] = str_to_float(x)
		g_way[g_num][1] = str_to_float(y)
		g_way[g_num][2] = str_to_float(z)
		g_far[g_num] = g_num ? g_far[g_num - 1] + get_distance_f(g_way[g_num], g_way[g_num - 1]) : 0.0
		g_num++
	}
	if (g_num < 2)
		g_num = 0
	else
		g_len = g_far[g_num - 1]
}

// the point of the floor that far along the way, and where it's going there
at_way(Float:pos, Float:at[3], Float:ahead[3] = { 0.0, 0.0, 0.0 })
{
	new i = 1
	while (i < g_num - 1 && g_far[i] < pos)
		i++
	new Float:part = g_far[i] - g_far[i - 1]
	part = part > 0.1 ? floatclamp((pos - g_far[i - 1]) / part, 0.0, 1.0) : 0.0
	for (new k = 0; k < 3; k++)
	{
		ahead[k] = g_way[i][k] - g_way[i - 1][k]
		at[k] = g_way[i - 1][k] + ahead[k] * part
	}
	new Float:up[3], Float:down[3]
	up = at
	down = at
	up[2] += 44.0
	down[2] -= 80.0
	engfunc(EngFunc_TraceLine, up, down, IGNORE_MONSTERS, 0, 0)
	new Float:fell
	get_tr2(0, TR_flFraction, fell)
	if (fell < 1.0)
		get_tr2(0, TR_vecEndPos, at)
}

put_cart()
{
	g_pos = g_len * 0.5
	g_best[1] = g_best[2] = 0
	g_pushed = get_gametime()
	g_side = g_rest = 0
	if (!g_cart || !pev_valid(g_cart))
	{
		g_cart = engfunc(EngFunc_CreateNamedEntity, g_class)
		if (!pev_valid(g_cart))
		{
			g_cart = 0
			return
		}
		engfunc(EngFunc_SetModel, g_cart, g_models[g_model])
		set_pev(g_cart, pev_solid, SOLID_NOT)
		set_pev(g_cart, pev_movetype, MOVETYPE_NOCLIP)
		set_pev(g_cart, pev_iuser4, CART)
	}
	place_cart(false)
}

place_cart(bool:rolls)
{
	new Float:at[3], Float:ahead[3], Float:angles[3], Float:was[3], Float:goes[3]
	at_way(g_pos, at, ahead)
	at[2] += g_floor[g_model]
	engfunc(EngFunc_VecToAngles, ahead, angles)
	angles[0] = angles[2] = 0.0
	set_pev(g_cart, pev_angles, angles)
	pev(g_cart, pev_origin, was)
	// (its place each time and the speed to the next one: it doesn't go by jumps on the screen)
	if (rolls)
		for (new k = 0; k < 3; k++)
			goes[k] = floatclamp((at[k] - was[k]) / EVERY, -300.0, 300.0)
	else
		engfunc(EngFunc_SetOrigin, g_cart, at)
	set_pev(g_cart, pev_velocity, goes)
}

take_cart()
{
	if (g_cart && pev_valid(g_cart) && pev(g_cart, pev_iuser4) == CART)
		set_pev(g_cart, pev_flags, pev(g_cart, pev_flags) | FL_KILLME)
	g_cart = 0
}

bool:beside(id, const Float:cart[3])
{
	new Float:me[3]
	pev(id, pev_origin, me)
	return floatabs(me[2] - 36.0 - cart[2]) < 90.0 && (me[0] - cart[0]) * (me[0] - cart[0]) + (me[1] - cart[1]) * (me[1] - cart[1]) < BESIDE * BESIDE
}

public roll()
{
	if (!g_cart || g_rest)
		return
	new in[3], Float:cart[3], Float:now = get_gametime()
	at_way(g_pos, cart)
	FOR_ALIVE(id)
	{
		new team = get_user_team(id)
		if (1 <= team <= 2 && beside(id, cart))
			in[team]++
	}
	g_both = in[1] && in[2]
	g_side = g_both ? 0 : in[1] ? 1 : in[2] ? 2 : 0
	g_pushers = g_side ? in[g_side] : 0
	new Float:speed
	if (g_side)
	{
		speed = 52.0 + 18.0 * float(min(g_pushers, 4) - 1)
		if (g_side == 2)
			speed = -speed
		g_pushed = now
	}
	else if (g_both)
		g_pushed = now
	else if (now - g_pushed > LEFT_ALONE && floatabs(g_pos - g_len * 0.5) > 8.0)
		speed = g_pos > g_len * 0.5 ? -20.0 : 20.0
	g_pos = floatclamp(g_pos + speed * EVERY, 0.0, g_len)
	place_cart(speed != 0.0)
	if (!g_side)
		return
	new Float:part = (g_side == 1 ? g_pos - g_len * 0.5 : g_len * 0.5 - g_pos) / (g_len * 0.5)
	new parts = min(floatround(part * PARTS, floatround_floor), PARTS)
	if (parts > g_best[g_side])
	{
		score(g_side, parts - g_best[g_side])
		g_best[g_side] = parts
		FOR_ALIVE(id)
			if (get_user_team(id) == g_side && beside(id, cart))
				add_frags(id, 1), g_did[id]++
	}
	if (part >= 0.999)
		there(g_side, cart)
}

score(side, points)
{
	new most = score_limit()
	g_points[side] = most > 0 ? max(g_points[side], min(most, g_points[side] + points)) : g_points[side] + points
	set_team_scores(g_points[1], g_points[2])
}

there(side, Float:at[3])
{
	score(side, THERE)
	FOR_ALIVE(id)
		if (get_user_team(id) == side && beside(id, at))
			add_frags(id, 3)
	for (new i = 0; i < 4; i++)
	{
		new Float:p[3]
		p = at
		p[0] += random_float(-90.0, 90.0) * float(i > 0)
		p[1] += random_float(-90.0, 90.0) * float(i > 0)
		p[2] += 50.0 + 30.0 * i
		effect_at(p, TE_EXPLOSION)
		write_short(g_sprite)
		write_byte(i ? 30 : 60)
		write_byte(13)
		write_byte(i ? TE_EXPLFLAG_NOSOUND : TE_EXPLFLAG_NONE)
		message_end()
	}
	// (whoever of that base stands next to it)
	FOR_ALIVE(id)
		if (get_user_team(id) != side && beside(id, at))
			user_kill(id, 1)
	take_cart()
	g_rest = REST
	g_side = 0
	tell(0, COLORS[side][0], COLORS[side][1], COLORS[side][2], 0.24, 4.0, "The %s have blown up their base! +%d", SIDES[side], THERE)
	client_print_color(0, print_team_default, "^4[Payload]^1 The %s have taken the bomb to the end. Terrorists %d - %d Counter-Terrorists.", SIDES[side], g_points[1], g_points[2])
	client_cmd(0, "spk ambience/thunder_clap")
}

// ---- once a second

public watch()
{
	if (g_num < 0)
	{
		read_way()
		if (g_num < 0)
			return
		if (g_num)
			put_cart()
	}
	if (!g_num)
	{
		if (g_waited++ % 30 == 0)
			client_print_color(0, print_team_default, "^4[Payload]^1 There's no way for the bomb on this map. Play it on another one, please.")
		return
	}
	put_scores()
	if (g_rest)
	{
		if (--g_rest > 0)
		{
			tell(0, 255, 220, 80, 0.08, 1.2, "Another bomb in %d^nTerrorists %d - %d Counter-Terrorists", g_rest, g_points[1], g_points[2])
			bots()
			return
		}
		put_cart()
		tell(0, 255, 220, 80, 0.24, 3.0, "There's a new bomb in the middle!")
		client_cmd(0, "spk buttons/bell1")
	}
	if (!g_cart)
		return
	heal()
	draw()
	show()
	bots()
}

// (whoever pushes it gets better, slowly)
heal()
{
	new Float:cart[3]
	at_way(g_pos, cart)
	if (g_side)
		FOR_ALIVE(id)
			if (get_user_team(id) == g_side && get_user_health(id) < 100 && beside(id, cart))
				set_user_health(id, min(100, get_user_health(id) + 4))
}

draw()
{
	new Float:a[3], Float:b[3]
	at_way(g_pos, a)
	a[2] += 6.0
	circle(0, a, BESIDE, COLORS[g_side])
	a[2] += 110.0
	mark(0, 0, a, COLORS[g_side], 2, g_both ? "Bomb: both sides!" : "Bomb")
	// the rails, near it: each half in the color of who has to get there
	new Float:from = floatmax(0.0, g_pos - 900.0), Float:to = floatmin(g_len, g_pos + 900.0), Float:step = 150.0
	at_way(from, a)
	a[2] += 4.0
	while (from < to - 1.0)
	{
		from = floatmin(from + step, to)
		at_way(from, b)
		b[2] += 4.0
		beam(0, a, b, COLORS[from > g_len * 0.5 ? 1 : 2], 11, 8, 110)
		a = b
	}
	for (new side = 1; side <= 2; side++) // the two ends
	{
		at_way(side == 1 ? 0.0 : g_len, a)
		a[2] += 6.0
		circle(0, a, 110.0, COLORS[side], 10)
	}
}

show()
{
	new line[32], now[64], here = clamp(floatround(g_pos / g_len * 20.0), 0, 20), way[8], Float:at[3], Float:me[3]
	for (new i = 0; i <= 20; i++)
		line[i] = i == here ? 'O' : i == 10 ? '|' : '-'
	if (g_both)
		copy(now, charsmax(now), "Both sides are beside it: it doesn't move")
	else if (g_side)
		formatex(now, charsmax(now), "Pushed by the %s (%d)", SIDES[g_side], g_pushers)
	else
		copy(now, charsmax(now), "Nobody pushes it")
	at_way(g_pos, at)
	for (new id = 1; id <= MaxClients; id++)
	{
		if (!is_user_connected(id) || is_user_bot(id))
			continue
		if (is_user_alive(id) && beside(id, at))
			copy(way, charsmax(way), "here")
		else
			way_to(id, at, way, charsmax(way))
		pev(id, pev_origin, me)
		tell(id, COLORS[g_side][0], COLORS[g_side][1], COLORS[g_side][2], 0.08, 1.2, "T [%s] CT^nBomb: %s (%d m)   %s^nTerrorists %d - %d Counter-Terrorists",
			line, way, floatround(get_distance_f(me, at) / 40.0), now, g_points[1], g_points[2])
	}
}

// Most of each side go with the bomb. One of five looks at what's ahead of it while there's a mate beside it; with the bomb far into
// their own half, nobody of that side does anything else
bots()
{
	new Float:cart[3], Float:at[3], bool:mates[3]
	at_way(g_rest ? g_len * 0.5 : g_pos, cart)
	FOR_ALIVE(id)
		if (1 <= get_user_team(id) <= 2 && beside(id, cart))
			mates[get_user_team(id)] = true
	cart[2] += 36.0
	new Float:ahead[3][3]
	at_way(floatmin(g_len, g_pos + 650.0), ahead[1])
	at_way(floatmax(0.0, g_pos - 650.0), ahead[2])
	FOR_ALIVE(id)
	{
		new team = get_user_team(id)
		if (!is_user_bot(id) || !(1 <= team <= 2))
			continue
		new Float:lost = team == 1 ? 1.0 - g_pos / g_len : g_pos / g_len
		if (id % 5 == 0 && mates[team] && lost < 0.72 && !g_rest)
		{
			at = ahead[team]
			at[2] += 36.0
			bot_goal(id, at, 260.0, 0)
		}
		else
			bot_goal(id, cart, g_rest ? 420.0 : 135.0, 1)
	}
}
