// Hot Potato: somebody carries a bomb that nobody can put out. It goes to whoever they touch, and it takes with it the one who has it
// when its time is over. The last one alive wins. No guns.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_rounds>

new const KNIFE[][] = { "weapon_knife" }
const READY_TIME = 6
const Float:TOUCH = 62.0
new g_has, g_gave, Float:g_goesOff, Float:g_free, Float:g_beep, bool:g_ours, g_sprite, g_next, g_places_num, Float:g_places[24][3], g_goes[33]

public plugin_precache()
{
	precache_beam()
	g_sprite = precache_model("sprites/zerogxplode.spr")
}

public plugin_init()
{
	register_plugin("Other: Hot Potato", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	ask_corners()
	bots_ready()
	rounds_begin("Hot Potato", READY_TIME, 900, 5, true)
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	set_task(0.1, "look", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

public hurt(id, by, who, Float:damage, bits)
	return g_ours || bits & DMG_DROWN ? HAM_IGNORED : HAM_SUPERCEDE

public round_roles()
{
	bots_forget()
	g_has = g_gave = 0
	if (!g_places_num)
		g_places_num = corners(g_places, sizeof g_places)
}

public round_arm(id)
{
	rules(id, "Hot Potato", "Whoever has the bomb: touch somebody and it's theirs. When its time is over it takes who has it. The last one alive wins.")
	keep_weapons(id, KNIFE, sizeof KNIFE)
	set_user_rendering(id)
	leave_alone(id, true)
	calm(id, true)
	g_goes[id] = random(24)
}

public round_go()
	g_next = 2

give(id, Float:time)
{
	if (g_has && is_user_connected(g_has))
	{
		set_user_rendering(g_has)
		set_user_maxspeed(g_has, 250.0)
	}
	g_gave = g_has
	g_has = id
	g_free = get_gametime() + 0.9
	if (time > 0.0)
		g_goesOff = get_gametime() + time
	set_user_rendering(id, kRenderFxGlowShell, 255, 40, 20, kRenderNormal, 40)
	tell(id, 255, 60, 30, 0.3, 1.6, "You have the bomb! Touch somebody!")
	client_cmd(id, "spk buttons/blip2")
	if (g_gave && is_user_connected(g_gave))
		tell(g_gave, 120, 255, 120, 0.3, 1.2, "It's not yours any more. Run!")
}

public look()
{
	if (g_roundState != R_PLAY || !g_has)
		return
	new Float:now = get_gametime(), Float:me[3], Float:at[3]
	if (!is_user_alive(g_has))
	{
		g_has = 0
		g_next = 3
		return
	}
	pev(g_has, pev_origin, me)
	new Float:left = g_goesOff - now
	if (left <= 0.0)
	{
		new who = g_has, name[32]
		get_user_name(who, name, charsmax(name))
		g_has = 0
		g_next = 4
		effect_at(me, TE_EXPLOSION)
		write_short(g_sprite)
		write_byte(35)
		write_byte(15)
		write_byte(TE_EXPLFLAG_NONE)
		message_end()
		set_user_rendering(who)
		g_ours = true
		ExecuteHamB(Ham_TakeDamage, who, who, who, 1000.0, DMG_BLAST)
		g_ours = false
		if (is_user_alive(who)) // (the armor can take it all)
			user_kill(who, 1)
		client_print_color(0, print_team_default, "^4[Hot Potato]^1 The bomb has taken %s. %d left.", name, count_side(0, true))
		return
	}
	if (now >= g_beep)
	{
		g_beep = now + floatclamp(left / 14.0, 0.15, 1.0)
		emit_sound(g_has, CHAN_ITEM, "weapons/c4_beep1.wav", VOL_NORM, ATTN_NORM, 0, left < 5.0 ? 130 : PITCH_NORM)
	}
	if (now < g_free)
		return
	FOR_ALIVE(id)
	{
		if (id == g_has || id == g_gave && now < g_free + 0.8)
			continue
		pev(id, pev_origin, at)
		if (get_distance_f(me, at) < TOUCH)
		{
			give(id, 0.0)
			return
		}
	}
}

public round_second(left)
{
	new alive = count_side(0, true)
	if (alive < 2)
	{
		new name[32] = "Nobody"
		FOR_ALIVE(id)
		{
			get_user_name(id, name, charsmax(name))
			add_frags(id, 5)
		}
		g_has = 0
		round_over(0, "%s is the last one alive!", name)
		return
	}
	if (!g_has && --g_next <= 0)
	{
		new who[32], num
		get_players(who, num, "a")
		give(who[random(num)], 14.0 + 2.0 * min(alive, 8))
		tell(0, 255, 90, 40, 0.24, 2.5, "There's a new bomb!")
	}
	bots()
	set_task(0.5, "chase")
}

public chase()
	if (g_roundState == R_PLAY && g_has)
		bots()

bots()
{
	new Float:bomb[3], Float:at[3], Float:me[3]
	if (g_has)
		pev(g_has, pev_origin, bomb)
	FOR_ALIVE(id)
	{
		if (g_has == id)
			set_user_maxspeed(id, 285.0) // (a bit faster than the rest: somebody has to be caught)
		if (!is_user_bot(id))
			continue
		pev(id, pev_origin, me)
		if (id == g_has)
		{
			new Float:best = 1.0e9, who
			FOR_ALIVE(o)
			{
				if (o == id || o == g_gave && count_side(0, true) > 2)
					continue
				pev(o, pev_origin, at)
				if (get_distance_f(me, at) < best)
					best = get_distance_f(me, at), who = o
			}
			if (who)
			{
				// (a second goes by until the next order: to where they will be, not to where they were)
				new Float:goes[3]
				pev(who, pev_origin, at)
				pev(who, pev_velocity, goes)
				new Float:ahead = floatmin(0.7, best / 400.0)
				at[0] += goes[0] * ahead
				at[1] += goes[1] * ahead
				bot_goal(id, at, 30.0, 3)
			}
		}
		else if (g_has && get_distance_f(me, bomb) < 600.0)
			bot_goal(id, bomb, 620.0, 4)
		else if (g_places_num) // (from one end of the map to another: nobody hides in a corner for ever)
		{
			new i = g_goes[id] % g_places_num
			if (get_distance_f(me, g_places[i]) < 200.0 || random(20) == 0)
				i = g_goes[id] = random(g_places_num)
			bot_goal(id, g_places[i], 150.0, 0)
		}
		else
			bot_free(id)
	}
}

public round_late()
	round_over(0, "Nobody wins this one.")

public round_look(id, line[], len)
{
	new alive = count_side(0, true)
	if (g_roundState != R_PLAY || !g_has)
		formatex(line, len, "Alive: %d", alive)
	else if (g_has == id)
		formatex(line, len, "YOU HAVE THE BOMB: %d   Alive: %d", max(0, floatround(g_goesOff - get_gametime(), floatround_ceil)), alive)
	else
	{
		new name[32], way[8], Float:at[3], Float:me[3]
		get_user_name(g_has, name, charsmax(name))
		mark_player(id, 0, g_has, { 255, 90, 40 }, 2, "The bomb")
		pev(g_has, pev_origin, at)
		pev(id, pev_origin, me)
		way_to(id, at, way, charsmax(way))
		formatex(line, len, "%s has the bomb: %d   %s (%d m)   Alive: %d", name, max(0, floatround(g_goesOff - get_gametime(), floatround_ceil)), way,
			floatround(get_distance_f(me, at) / 40.0), alive)
	}
}
