// ---------------------------------------------------------------- the taunts' menus that skip a number (#436)
// The game's titles.txt has two wrong lists, for three characters (classes 105, 109 and 145): CSO_EmotionL goes "1, 2, 4, 4" and
// CSO_EmotionN "1, 2, 2, 4". The keys are right, only the numbers written there aren't. The server keeps each character's list in a
// table, 256 bytes a class at +0x688 of *(*(0x121d3ec4) + 0x1f8): how many taunts, then the name of the text to show. A text without
// "#" is shown as it is, so the two of them go there written out.
static const DWORD MP_CLASS_TABLES = 0x121d3ec4;
static const int TAUNT_TABLE = 0x688, TAUNT_SIZE = 0x100, TAUNT_CLASSES = 0xa7;

static void TauntMenusFrame()
{
    static void* done = nullptr;
    unsigned char* rules = *(unsigned char**)(MP_CLASS_TABLES + g_mpDelta);
    if (!rules || done == rules)
        return;
    done = rules;
    unsigned char* table = Readable(rules + 0x1f8, 4) ? *(unsigned char**)(rules + 0x1f8) : nullptr;
    if (!table || !Readable(table + TAUNT_TABLE, TAUNT_SIZE * TAUNT_CLASSES))
        return;
    static const char* const texts[][2] = {
        { "#CSO_EmotionL", "\\rEmotions\\w\n\n1. \"Greet\"\n2. \"Cheer\"\n3. \"Angry\"\n4. \"Joke\"\n0. Cancel\n" },
        { "#CSO_EmotionN", "\\rEmotions\\w\n\n1. \"Greeting\"\n2. \"Charming\"\n3. \"Provoke\"\n4. \"Love\"\n0. Cancel\n" },
    };
    int fixed = 0;
    for (int c = 0; c < TAUNT_CLASSES; c++)
    {
        unsigned char* row = table + TAUNT_TABLE + c * TAUNT_SIZE;
        for (const auto& t : texts)
            if (*(int*)row == 4 && !strncmp((char*)row + 4, t[0], TAUNT_SIZE - 4))
            {
                strcpy_s((char*)row + 4, TAUNT_SIZE - 4, t[1]);
                fixed++;
            }
    }
    if (fixed)
        Log("taunts: the menus of %d characters numbered right", fixed);
}
