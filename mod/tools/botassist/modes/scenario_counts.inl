// The scenario modes' bar of items (medkits, respawns, round retries...) said "x 0" until one was used (#434): the match tells each
// person how many they have once, as they come in (mp.dll 0x10937ab0), and the server's answer with what they own often gets there
// later. So it's told again whenever one of the four numbers isn't the one their screen was given.
static const DWORD MP_TELL_COUNTS = 0x10937ab0;                       // fastcall(pointer to the player's number)
static const int COUNT_AT[4] = { 0x2022, 0x2020, 0x2024, 0x202a };    // (player: short each)

static void CountsFrame()
{
    static DWORD next = 0;
    static int ready = 0; // 1: the function is the one we know, -1: it isn't
    static struct { void* who; short told[4]; DWORD since; } s[33];
    const DWORD now = GetTickCount();
    if ((int)(now - next) < 0 || !g_mpDelta && !ready)
        return;
    next = now + 500;
    if (!ready)
    {
        static const unsigned char code[] = { 0x56, 0x57, 0x8b, 0xf9, 0xff, 0x37, 0xe8 };
        const unsigned char* fn = (const unsigned char*)(MP_TELL_COUNTS + g_mpDelta);
        ready = Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)) ? 1 : -1;
    }
    const int mode = GameMode();
    if (ready < 0 || (mode != 15 && mode != 17 && mode != 59))
        return;
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfEdictOf(i);
        unsigned char* p = e && Vars(e) && (F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) == FL_CLIENT ? (unsigned char*)PrivateOf(e) : nullptr;
        if (!p || !Readable(p + 0x2020, 0x10))
        {
            s[i].who = nullptr;
            continue;
        }
        if (s[i].who != p)
        {
            s[i].who = p, s[i].since = now | 1;
            for (short& n : s[i].told)
                n = -1;
        }
        if (now - s[i].since < 3000 || !Alive(e)) // (their screen has to be there)
            continue;
        bool same = true;
        for (int k = 0; k < 4; k++)
            same = same && s[i].told[k] == *(short*)(p + COUNT_AT[k]);
        if (same)
            continue;
        for (int k = 0; k < 4; k++)
            s[i].told[k] = *(short*)(p + COUNT_AT[k]);
        int number = i;
        ((void(__fastcall*)(int*))(MP_TELL_COUNTS + g_mpDelta))(&number);
        static int reports = 0;
        if (reports++ < 4)
            Log("scenario items told again to player %d: %d %d %d %d", i, s[i].told[0], s[i].told[1], s[i].told[2], s[i].told[3]);
    }
}
