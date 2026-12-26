// A first plugin, for every match you host: a kill gives you some health back, and /hello in the chat gets an answer.
// Explained line by line in docs/plugins-tutorial.md. Free to copy (GPL 3 or later).
#include <amxmodx>
#include <fun>
#include <hamsandwich>

new g_heal // the setting "my_first_heal"

// once, when the match's map is loaded
public plugin_init()
{
	register_plugin("My First Plugin", "1.0", "your name")
	g_heal = register_cvar("my_first_heal", "10") // (in the console: my_first_heal 25)
	register_clcmd("say /hello", "said_hello")
	RegisterHam(Ham_Killed, "player", "killed", 1, true) // 1: after it has happened; true: the AI players too
}

// a player wrote /hello
public said_hello(id)
{
	new name[32]
	get_user_name(id, name, charsmax(name))
	client_print(id, print_chat, "Hello, %s! You have %d health.", name, get_user_health(id))
	return PLUGIN_HANDLED // nobody else reads the /hello (with PLUGIN_CONTINUE they would)
}

// somebody died
public killed(victim, killer)
{
	if (!(1 <= killer <= MaxClients) || killer == victim || !is_user_alive(killer)) // (a fall has no killer)
		return
	new heal = get_pcvar_num(g_heal)
	set_user_health(killer, min(100, get_user_health(killer) + heal))
	client_print(killer, print_center, "+%d", heal)
}
