// Hide'n'Seek: the Terrorists hide, the Counter-Terrorists look for them with knives. Who hides can't hurt anybody and is a bit faster
// for a moment when they are hit; at the end of the time, those who are left win. The sides change when the seekers win.
// The rules are the community's; this is written from scratch.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#include <csnz_modes>
#include <csnz_rounds>

new const KNIFE[][] = { "weapon_knife" }
new const HIDER[][] = { "weapon_knife", "weapon_flashbang" }
const HIDE_TIME = 20
new bool:g_seeker[33], bool:g_swap, Float:g_corner[24][3], g_corners, g_place[33]

public plugin_init()
{
	register_plugin("Other: Hide'n'Seek", "1.0", "Counter-Strike Nexon: Revived")
	own_weapons()
	ask_corners()
	bots_ready()
	rounds_begin("Hide'n'Seek", HIDE_TIME, 150, 7)
	roles_wished("Hider", "Seeker")
	RegisterHam(Ham_TakeDamage, "player", "hurt", 0, true)
	RegisterHam(Ham_Weapon_PrimaryAttack, "weapon_knife", "no_stab", 0)
	RegisterHam(Ham_Weapon_SecondaryAttack, "weapon_knife", "no_stab", 0)
	register_forward(FM_PlayerPreThink, "hop")
}

public round_roles()
{
	new bool:taken[33], all = count_side(0, false), seekers = max(1, (all + 2) / 4), id
	bots_forget()
	if (!g_corners)
		g_corners = corners(g_corner, sizeof g_corner)
	if (g_swap || g_round == 1)
	{
		arrayset(g_seeker, false, sizeof g_seeker)
		for (new i = 0; i < seekers; i++)
			if ((id = next_of(taken, 2)))
				g_seeker[id] = true
	}
	g_swap = false
	new have
	for (id = 1; id <= MaxClients; id++)
		have += playing(id) && g_seeker[id]
	if (!have && (id = next_of(taken, 2)))
		g_seeker[id] = true
	for (id = 1; id <= MaxClients; id++)
		if (playing(id))
		{
			put_in_side(id, g_seeker[id] ? 2 : 1)
			g_place[id] = g_corners ? random(g_corners) : -1
		}
}

public round_arm(id)
{
	cs_set_user_armor(id, 0, CS_ARMOR_NONE)
	if (g_seeker[id])
	{
		keep_weapons(id, KNIFE, sizeof KNIFE)
		if (g_roundState == R_READY)
		{
			set_user_maxspeed(id, 1.0)
			dark(id, g_roundLeft)
			calm(id, true)
		}
		tell(id, 80, 160, 255, 0.24, 6.0, "You seek! They have %d seconds to hide.", HIDE_TIME)
	}
	else
	{
		keep_weapons(id, HIDER, sizeof HIDER)
		engclient_cmd(id, "weapon_knife")
		calm(id, true)
		tell(id, 255, 120, 80, 0.24, 6.0, "Hide! They come in %d seconds.", HIDE_TIME)
		if (is_user_bot(id) && g_place[id] >= 0)
			bot_goal(id, g_corner[g_place[id]], 60.0, 3)
	}
	rules(id, "Hide'n'Seek", "Terrorists hide, Counter-Terrorists seek with knives. Whoever is left at the end wins.")
}

// a black screen while the others hide
dark(id, seconds)
{
	if (is_user_bot(id))
		return
	message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, id)
	write_short(1 << 11)
	write_short(min(seconds, 15) << 12)
	write_short(0)
	write_byte(0)
	write_byte(0)
	write_byte(0)
	write_byte(255)
	message_end()
}

public round_go()
{
	FOR_ALIVE(id)
		if (g_seeker[id])
		{
			calm(id, false)
			ExecuteHamB(Ham_CS_Player_ResetMaxSpeed, id)
			set_user_maxspeed(id, get_user_maxspeed(id) * 1.05)
			if (!is_user_bot(id))
			{
				message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, id)
				write_short(1 << 11)
				write_short(0)
				write_short(0)
				write_byte(0)
				write_byte(0)
				write_byte(0)
				write_byte(0)
				message_end()
			}
		}
	tell(0, 255, 200, 60, 0.24, 3.0, "Ready or not, here they come!")
}

public hurt(id, by, who)
	return 1 <= who <= MaxClients && who != id && (g_roundState != R_PLAY || !g_seeker[who] || g_seeker[id]) ? HAM_SUPERCEDE : HAM_IGNORED

public no_stab(e)
{
	new id = pev(e, pev_owner)
	return 1 <= id <= MaxClients && !g_seeker[id] ? HAM_SUPERCEDE : HAM_IGNORED
}

public round_second(left)
{
	new hidden = count_side(1, true)
	if (!hidden)
	{
		g_swap = true
		round_over(2, "The seekers found everybody!")
		return
	}
	if (left <= 40 && left % 10 == 0) // (the last ones, for a moment: a round isn't left to one good corner)
	{
		new slot
		FOR_ALIVE(o)
			if (!g_seeker[o] && slot < 8)
			{
				for (new id = 1; id <= MaxClients; id++)
					if (is_user_connected(id) && g_seeker[id])
						mark_player(id, slot, o, { 255, 200, 60 }, 3, "Heard here")
				slot++
			}
	}
	if (!count_side(2, true))
	{
		round_over(1, "There are no seekers left: those who hid win.")
		return
	}
	if (left == 45 || left == 20) // (so that it ends: where they are, for a moment)
	{
		tell(0, 255, 90, 90, 0.24, 3.0, "%d still hidden...", hidden)
		client_cmd(0, "spk buttons/blip1")
	}
	seek(left)
}

public round_late()
{
	FOR_ALIVE(id)
		if (!g_seeker[id])
			add_frags(id, 2)
	round_over(1, "The time is over: %d stayed hidden!", count_side(1, true))
}

public round_look(id, line[], len)
	formatex(line, len, "%s   Hidden: %d   Seekers: %d", g_seeker[id] ? "Find them!" : "Stay hidden!", count_side(1, true), count_side(2, true))

// the AI players: who seeks goes from corner to corner, and who hides runs to another when a seeker is close
seek(left)
{
	new Float:me[3], Float:at[3]
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id) || !g_corners)
			continue
		pev(id, pev_origin, me)
		if (g_seeker[id])
		{
			if (g_place[id] < 0 || get_distance_f(me, g_corner[g_place[id]]) < 140.0 || !random(25))
				g_place[id] = random(g_corners)
			bot_goal(id, g_corner[g_place[id]], 100.0, 0)
			continue
		}
		new bool:close
		FOR_ALIVE(o)
			if (g_seeker[o])
			{
				pev(o, pev_origin, at)
				if (get_distance_f(me, at) < 350.0 && sees(o, me))
					close = true
			}
		if (!close || left % 2)
			continue
		// the farthest of a few from the seekers
		new best = g_place[id], Float:value = -1.0
		for (new i = 0; i < 5; i++)
		{
			new k = random(g_corners), Float:v = 1.0e9
			FOR_ALIVE(o)
				if (g_seeker[o])
				{
					pev(o, pev_origin, at)
					v = floatmin(v, get_distance_f(at, g_corner[k]))
				}
			if (v > value && get_distance_f(me, g_corner[k]) > 200.0)
				value = v, best = k
		}
		g_place[id] = best
		if (best >= 0)
			bot_goal(id, g_corner[best], 60.0, 3)
	}
}
