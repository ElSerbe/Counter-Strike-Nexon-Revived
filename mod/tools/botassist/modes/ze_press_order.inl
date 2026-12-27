// botassist: the players' order of a Zombie Escape map's buttons, when the recordings' clock began again half way. Included by
// zombie_escape.inl before ZeLearnPresses.
//
// Hitchhiking's last part (the station below) starts the recorder's clock again, so its two valves were pressed "26 and 40
// seconds into the round" and came first: the bots looked for them from the start, 3,000 u above, and nobody pressed the
// gate's button. When the first of the list are in boxes of the route (ze_status, 1 to 20) well past those of everything after
// them, they go to its end. None of the other escape maps has that.
static const float ZE_ORDER_NEAR = 300.0f; // a press this close to a box belongs to it
static const int ZE_ORDER_AHEAD = 3, ZE_ORDER_LATER = 3; // boxes further on, and how many later presses must say so

static int ZeBoxOf(V3 p)
{
    int best = 0;
    float bestD = ZE_ORDER_NEAR;
    for (size_t i = 0; i < g_ze.zones.size(); i++)
    {
        float d = ZeBoxDist(p, g_ze.zones[i].lo, g_ze.zones[i].hi);
        if (d <= bestD)
            bestD = d, best = (int)i + 1;
    }
    return best;
}

static void ZeOrderPresses()
{
    std::vector<ZeButton*> all;
    for (auto& b : g_ze.buttons)
        if (b.learned)
            all.push_back(&b);
    std::sort(all.begin(), all.end(), [](const ZeButton* a, const ZeButton* b) { return a->order < b->order; });
    std::vector<int> box;
    for (auto* b : all)
        box.push_back(b->box = ZeBoxOf(b->from));
    // the first of the list whose boxes are all well past the boxes of the rest
    size_t end = 0;
    int least = 1000, from = 0;
    for (size_t n = 1; n < all.size() && box[n - 1]; n++)
    {
        least = (std::min)(least, box[n - 1]);
        int later = 0, most = 0;
        for (size_t k = n; k < all.size(); k++)
            if (box[k])
                later++, most = (std::max)(most, box[k]);
        if (later >= ZE_ORDER_LATER && most + ZE_ORDER_AHEAD <= least)
            end = n, from = least;
    }
    if (!end)
        return;
    std::rotate(all.begin(), all.begin() + end, all.end());
    for (size_t i = 0; i < all.size(); i++)
        all[i]->order = (int)i;
    Log("ZE: the first %d buttons of the players' order are at box %d or further on, past all the others: they go last (the "
        "recordings' clock began again there)", (int)end, from);
}
