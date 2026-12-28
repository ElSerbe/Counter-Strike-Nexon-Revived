// ---------------------------------------------------------------- the game's own list of what "New Classic" sells
// The room's arms restriction "New Classic" (and its zombie and [ZHC] kinds) was left open for the AI players: its weapons weren't
// known, so they carried anything while people were kept to the list (#394). hw.dll has it: SharedDataMgr (instance at 0x03f25310)
// keeps a std::map at +0x1d5c, item id -> bits (std::vector<bool>): 0 New Classic, 1 New Classic (Zombie), 2 [ZHC]. Its buy menu asks
// it in 0x02583e70 (vfunc +0x470); an item that isn't there isn't sold.
static bool Readable(const void* p, size_t n);

static int ArmsListBit(int limit)
{
    return limit == 9 || limit == 12 ? 0 : limit == 14 || limit == 15 ? 1 : limit == 16 ? 2 : -1;
}

// 1 it's sold, 0 it isn't, -1 the restriction has no list, or it couldn't be read
static int ArmsListHas(int item, int limit)
{
    int bit = ArmsListBit(limit);
    char* hw = (char*)GetModuleHandleA("hw.dll");
    if (bit < 0 || !hw || !Readable(hw + 0x2225310, 4))
        return -1;
    __try
    {
        char* mgr = *(char**)(hw + 0x2225310);
        if (!mgr || !Readable(mgr + 0x1d5c, 8) || !*(int*)(mgr + 0x1d60))
            return -1;
        char* node = *(char**)(*(char**)(mgr + 0x1d5c) + 4); // (the head's: the root; left +0, parent +4, right +8, end +0xd)
        for (int deep = 0; deep < 64 && !node[0xd]; deep++)
        {
            int key = *(int*)(node + 0x10);
            if (key == item)
                return *(unsigned*)(node + 0x20) > (unsigned)bit && (**(unsigned**)(node + 0x14) >> bit & 1) ? 1 : 0;
            node = *(char**)(node + (item < key ? 0 : 8));
        }
        return 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}
