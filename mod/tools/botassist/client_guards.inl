// ---------------------------------------------------------------- client.dll: a monster's shot doesn't crash the game
// The game crashed in Zombie Scenario's last chapter, 9-4, in the hallway behind the door the C4 opens (#354, two PCs, crash at client
// 0x02a37942). The client keeps 65 records of 0x298 bytes at 0x03de9230, one for each player; what draws the flash of a model's
// weapon (HUD_StudioEvent, 0x02a378e0) takes the one of whoever shoots, a monster too, with its number among the map's things. Up to
// 4317 that's other memory of the client, whatever is there, and from 4318 on, past its end: that map gets to 4348. Only players
// have a record now; for anything else it's the first, which is nobody's and empty.
static const DWORD CLIENT_FLASH_RECORD = 0x02a37931; // 69 fe 98 02 00 00: imul edi, esi, 0x298 (esi: the number; the flags aren't used)

static __declspec(naked) void FlashRecordStub()
{
    __asm {
        cmp esi, 64
        ja nobody
        imul edi, esi, 298h
        ret
    nobody:
        xor edi, edi
        ret
    }
}

static void GuardClientFlashes(HMODULE client)
{
    unsigned char* site = (unsigned char*)(CLIENT_FLASH_RECORD + VcDelta(client));
    static const unsigned char code[] = { 0x69, 0xfe, 0x98, 0x02, 0x00, 0x00, 0x8d, 0x41, 0x0c };
    if (!Readable(site, sizeof(code)) || memcmp(site, code, sizeof(code)))
    {
        Log("client.dll: unexpected code where a weapon's flash is drawn: no guard for the monsters' (#354)");
        return;
    }
    DWORD old;
    VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old);
    site[0] = 0xe8;
    *(int*)(site + 1) = (int)((unsigned char*)FlashRecordStub - (site + 5));
    site[5] = 0x90;
    VirtualProtect(site, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 6);
    Log("client.dll: the flash of a monster's weapon doesn't read past the players' records (no crash in chapter 9-4)");
}
