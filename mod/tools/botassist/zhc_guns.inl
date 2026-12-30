// ---------------------------------------------------------------- Zombie Hero Classic's own guns, given by themselves
// The game has a second item, "[ZHC] ...", for 93 weapons. It's the same weapon everywhere but in Zombie Hero Classic (58), where it
// takes other numbers (mp.dll's <name>_ZHC_prop_EGM_ZOMBI_3_CLASSIC): what it does to zombies is 0.58 of the normal one's in the
// middle (0.19 to 1.16), and the strongest lose the most (Star Chaser SR 1267 -> 380). So nobody has to choose between two of each
// (a suggestion, 2026-12-30): the pages' lists show the normal one, and who buys it in that mode gets its [ZHC] one.
// { item, its [ZHC] item } (Item.csv: the resource's name with "zhc"; Dark Knight and Paladin by their names)
static const int ZHC_GUNS[][2] = {
    { 164, 9328 }, { 172, 9329 }, { 173, 9330 }, { 176, 9331 }, { 187, 9332 }, { 201, 9333 }, { 213, 9334 }, { 242, 9335 },
    { 245, 9336 }, { 248, 9337 }, { 249, 9338 }, { 261, 9339 }, { 267, 9340 }, { 268, 9341 }, { 270, 9342 }, { 283, 9343 },
    { 306, 9344 }, { 307, 9345 }, { 309, 9346 }, { 322, 9347 }, { 327, 9348 }, { 344, 9349 }, { 346, 9350 }, { 347, 9351 },
    { 359, 9352 }, { 363, 9353 }, { 365, 9354 }, { 367, 9355 }, { 383, 9356 }, { 394, 9357 }, { 395, 9358 }, { 397, 9359 },
    { 407, 9360 }, { 415, 9361 }, { 416, 9362 }, { 422, 9363 }, { 423, 9364 }, { 424, 9365 }, { 427, 9366 }, { 428, 9367 },
    { 430, 9368 }, { 435, 9369 }, { 437, 9370 }, { 466, 9477 }, { 482, 9476 }, { 483, 9483 }, { 487, 9469 }, { 495, 9465 },
    { 504, 9484 }, { 517, 9474 }, { 518, 9464 }, { 523, 9482 }, { 530, 9470 }, { 532, 9475 }, { 538, 9471 }, { 554, 9478 },
    { 556, 9468 }, { 562, 9473 }, { 564, 9466 }, { 577, 9472 }, { 587, 9480 }, { 595, 9481 }, { 598, 9479 }, { 601, 9467 },
    { 609, 9493 }, { 673, 9503 }, { 684, 9496 }, { 711, 9499 }, { 717, 9494 }, { 718, 9495 }, { 752, 9497 }, { 761, 9498 },
    { 764, 9500 }, { 768, 9529 }, { 776, 9502 }, { 784, 9501 }, { 787, 9555 }, { 792, 9552 }, { 804, 9556 }, { 809, 9553 },
    { 810, 9554 }, { 816, 9557 }, { 833, 9558 }, { 841, 9571 }, { 844, 9570 }, { 858, 9559 }, { 867, 9560 }, { 877, 9619 },
    { 891, 9620 }, { 8047, 9692 }, { 8078, 9898 }, { 8108, 9693 }, { 8117, 9714 },
};

static bool ZhcMode() { return GameMode() == 58; }

// the item that weapon is in this match
static int ZhcOf(int item)
{
    if (item > 0 && ZhcMode())
        for (auto& g : ZHC_GUNS)
            if (g[0] == item)
                return g[1];
    return item;
}

static bool ZhcCopy(int item)
{
    for (auto& g : ZHC_GUNS)
        if (g[1] == item)
            return true;
    return false;
}

// a list to draw from with each weapon once: elsewhere the [ZHC] ones are the same guns again
static std::vector<int> ZhcOnce(const std::vector<int>& list)
{
    std::vector<int> out;
    bool mode = ZhcMode();
    for (int x : list)
    {
        int id = ZhcOf(x);
        if ((mode && id != x && std::find(list.begin(), list.end(), id) != list.end()) || (!mode && ZhcCopy(x) && list.size() > 1))
            continue;
        out.push_back(id);
    }
    return out.empty() ? list : out;
}
