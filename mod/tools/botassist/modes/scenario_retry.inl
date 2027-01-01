// The scenario modes' Round Retry could stop working for the rest of a match (#433). R asks for it, and the game notes "asked" so that
// nobody asks twice (rules+0x500): also when the request was never sent, because that person had used another item less than a moment
// before (player+0x1ffc: R is the respawn item's key too). Nothing cleared the note then, and R did nothing until the count ended the
// match. Here the note goes when no new start has come of it, and the next press counts.
static const int RETRY_ASKED = 0x500;   // rules: byte
static const int RETRY_COUNT = 0x1348;  // the match's state (rules+0xc): 9...0 while it can be asked for, -1 no, -2 "Round Failed!"
static const int RETRY_START = 0x1349;  // the seconds until the round starts again, -1: it isn't
static const DWORD RETRY_WAIT = 1500;   // ms the server's answer may take (it comes in about 100)

static void RetryFrame()
{
    static DWORD since = 0;
    const int mode = GameMode();
    if (!g_mpDelta || (mode != 15 && mode != 17 && mode != 59))
    {
        since = 0;
        return;
    }
    unsigned char** at = (unsigned char**)(0x121d3ec4 + g_mpDelta);
    unsigned char* rules = Readable(at, 4) ? *at : nullptr;
    unsigned char* state = rules && Readable(rules, RETRY_ASKED + 1) ? *(unsigned char**)(rules + 0xc) : nullptr;
    if (!state || !Readable(state + RETRY_COUNT, 2) || !rules[RETRY_ASKED] || (signed char)state[RETRY_START] >= 0)
    {
        since = 0;
        return;
    }
    const DWORD now = GetTickCount() | 1;
    if (!since)
        since = now;
    if (now - since < RETRY_WAIT)
        return;
    since = 0;
    rules[RETRY_ASKED] = 0;
    Log("round retry: asked for and nothing came of it (count %d): it can be asked for again", (signed char)state[RETRY_COUNT]);
}
