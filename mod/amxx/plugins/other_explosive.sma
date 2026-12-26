// Explosive Finish: who dies blows up a moment later. Get away from your kills, and die close to your enemies.
// Counter-Strike Nexon: Revived, GPL 3 or later.
#define OWN_END
#include <csnz_modes>
#include <csnz_bots>

const Float:REACH = 260.0
const Float:MOST = 110.0
new g_sprite, Float:g_at[33][3], g_team[33], bool:g_blast, Float:g_away[33]

public plugin_precache()
	g_sprite = precache_model("sprites/zerogxplode.spr")

public plugin_init()
{
	register_plugin("Other: Explosive Finish", "1.0", "Counter-Strike Nexon: Revived")
	RegisterHam(Ham_Spawn, "player", "spawned", 1, true)
	RegisterHam(Ham_Killed, "player", "killed", 1, true)
	bots_ready()
	set_task(0.3, "watch", 0, "", 0, "b")
}

public plugin_end()
{
	bots_forget()
	forget_all()
}

// the AI players get away from whoever has just died near them (most of the times: they aren't machines), and go back to their own
public watch()
	for (new id = 1; id <= MaxClients; id++)
		if (g_away[id] > 0.0 && (get_gametime() > g_away[id] || !is_user_alive(id)))
			g_away[id] = 0.0, bot_free(id)

run_from(victim, Float:time)
	FOR_ALIVE(id)
	{
		if (!is_user_bot(id) || get_user_team(id) == g_team[victim] || random(100) < 20)
			continue
		new Float:at[3]
		pev(id, pev_origin, at)
		if (get_distance_f(at, g_at[victim]) > REACH + 40.0)
			continue
		bot_goal(id, g_at[victim], REACH + 40.0, 4)
		g_away[id] = get_gametime() + time
	}

public spawned(id)
	if (is_user_alive(id))
		rules(id, "Explosive Finish", "Everyone who dies blows up a second later, and it hurts the enemies around. Keep your distance!")

public killed(victim)
{
	pev(victim, pev_origin, g_at[victim])
	g_team[victim] = get_user_team(victim)
	if (!task_exists(victim))
	{
		new Float:wait = g_blast ? 0.6 : 1.0
		set_task(wait, "blast", victim)
		run_from(victim, wait + 0.2)
	}
}

public client_disconnected(id)
	remove_task(id)

public blast(who)
{
	message_begin(MSG_BROADCAST, SVC_TEMPENTITY)
	write_byte(TE_EXPLOSION)
	write_coord_f(g_at[who][0])
	write_coord_f(g_at[who][1])
	write_coord_f(g_at[who][2] + 20.0)
	write_short(g_sprite)
	write_byte(35)
	write_byte(15)
	write_byte(TE_EXPLFLAG_NONE)
	message_end()
	if (!is_user_connected(who))
		return
	new Float:at[3], Float:far
	g_blast = true // (one that sets off another goes a bit sooner)
	FOR_ALIVE(id)
	{
		if (id == who || get_user_team(id) == g_team[who])
			continue
		pev(id, pev_origin, at)
		far = get_distance_f(at, g_at[who])
		if (far < REACH)
			ExecuteHamB(Ham_TakeDamage, id, who, who, MOST * (1.0 - far / REACH * 0.7), DMG_BLAST)
	}
	g_blast = false
}
