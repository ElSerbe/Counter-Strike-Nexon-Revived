// botassist: the mark on a player's command. Included by botassist.cpp before HookedClientCommand.
//
// The engine puts a mark up (hw +0x219d1e8) before it hands a player's command to the game, and ClientCommand takes it down
// with its first look at it: a marked "respawn", "rehegren" or "buy_spawn" came from outside and is refused. A command that
// botassist kept for itself (the orders menu's key C, its numbers, "/guns"...) never got to that look, so the mark stayed up,
// and the next command was taken for a player's. When that was the "respawn" the rules say for a dead player at the end of
// their wait, it was refused, and they say it only once: whoever had looked at the orders menu while dead never came back
// (#362, Zombie Shelter with nine AI players).
static const DWORD MP_ENGINE_SHARE = 0x121d3ec4; // the engine's shared state; +0x1f0 its data manager, vfunc 0x190 the look

static void TakeCommandMark()
{
    __try
    {
        unsigned char* share = *(unsigned char**)(MP_ENGINE_SHARE + g_mpDelta);
        void* manager = share ? *(void**)(share + 0x1f0) : nullptr;
        if (manager)
            ((bool(__thiscall*)(void*))(*(void***)manager)[0x190 / 4])(manager);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}
