// ---------------------------------------------------------------- sprays whose picture isn't in the game (#377)
// The 17 of Muine's and Rock, Paper and Scissors 2 have a sound, an entry in resource/spray.csv and a drawing for the inventory
// (logos/<name>.tga, 64 x 64 on black), but no archive with the picture for the walls. It's made from that drawing, in memory, when the
// game reads its sprays: the black round it is taken off, twice the size, 255 colours and four sizes, in a WAD3 of one picture, byte by
// byte the size of the game's own (22616). The file system hands it out in the place of a real archive of that size (NSP_CARRIER).
// WadFromDrawing has no part of the game in it: tried outside (otro/modtest/spraywad.cpp).
static const size_t NSD_SIZE = 22616;

static bool NsdReadDrawing(const std::vector<unsigned char>& tga, unsigned char (&rgba)[64][64][4])
{
    if (tga.size() < 18 + 64 * 64 * 4 || tga[2] != 2 || tga[16] != 32 || tga[12] != 64 || tga[13] || tga[14] != 64 || tga[15])
        return false;
    const unsigned char* px = tga.data() + 18 + tga[0];
    if (tga.size() < 18u + tga[0] + 64 * 64 * 4)
        return false;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++)
        {
            const unsigned char* p = px + ((tga[17] & 0x20 ? y : 63 - y) * 64 + x) * 4;
            unsigned char* o = rgba[y][x];
            o[0] = p[2], o[1] = p[1], o[2] = p[0], o[3] = p[3];
        }
    return true;
}

static bool WadFromDrawing(const std::vector<unsigned char>& tga, const char* name, std::vector<unsigned char>& wad)
{
    const int N = 128;
    static unsigned char small64[64][64][4];
    if (strlen(name) > 15 || !NsdReadDrawing(tga, small64))
        return false;
    std::vector<unsigned char> rgb(N * N * 3), clear(N * N, 0);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++)
        {
            float fx = (x - 0.5f) / 2, fy = (y - 0.5f) / 2;
            int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
            float ax = fx - x0, ay = fy - y0;
            auto at = [&](int u, int v, int c) { return (float)small64[v < 0 ? 0 : v > 63 ? 63 : v][u < 0 ? 0 : u > 63 ? 63 : u][c]; };
            for (int c = 0; c < 3; c++)
                rgb[(y * N + x) * 3 + c] = (unsigned char)((at(x0, y0, c) * (1 - ax) + at(x0 + 1, y0, c) * ax) * (1 - ay) + (at(x0, y0 + 1, c) * (1 - ax) + at(x0 + 1, y0 + 1, c) * ax) * ay + 0.5f);
            if (at(x / 2, y / 2, 3) < 128)
                clear[y * N + x] = 1;
        }
    // the black that reaches the drawing's edge, and up to three dots of the shade between it and the drawing (dark clothes are left)
    std::vector<int> open;
    int dark = 14;
    auto look = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= N || y >= N)
            return;
        int i = y * N + x;
        if (clear[i] == 2 || (!clear[i] && (rgb[i * 3] > dark || rgb[i * 3 + 1] > dark || rgb[i * 3 + 2] > dark)))
            return;
        clear[i] = 2;
        open.push_back(i);
    };
    for (int i = 0; i < N; i++)
        look(i, 0), look(i, N - 1), look(0, i), look(N - 1, i);
    while (!open.empty())
    {
        int i = open.back(), x = i % N, y = i / N;
        open.pop_back();
        look(x + 1, y), look(x - 1, y), look(x, y + 1), look(x, y - 1);
    }
    dark = 70;
    for (int pass = 0; pass < 3; pass++)
    {
        std::vector<unsigned char> was = clear;
        for (int i = 0; i < N * N; i++)
            if (was[i] == 2)
            {
                int x = i % N, y = i / N;
                look(x + 1, y), look(x - 1, y), look(x, y + 1), look(x, y - 1);
            }
        open.clear();
    }
    // 255 colours: the widest box is cut at its middle colour until there are enough
    std::vector<int> all;
    for (int i = 0; i < N * N; i++)
        if (!clear[i])
            all.push_back(i);
    if (all.empty())
        return false;
    struct Box { int from, to, side, width; };
    auto measure = [&](int from, int to) {
        Box b{ from, to, 0, -1 };
        for (int c = 0; c < 3; c++)
        {
            int lo = 255, hi = 0;
            for (int k = from; k < to; k++)
            {
                int v = rgb[all[k] * 3 + c];
                lo = v < lo ? v : lo, hi = v > hi ? v : hi;
            }
            if (hi - lo > b.width)
                b.width = hi - lo, b.side = c;
        }
        return b;
    };
    std::vector<Box> boxes{ measure(0, (int)all.size()) };
    while (boxes.size() < 255)
    {
        int best = -1;
        for (int k = 0; k < (int)boxes.size(); k++)
            if (boxes[k].width > 0 && boxes[k].to - boxes[k].from > 1 && (best < 0 || boxes[k].width > boxes[best].width))
                best = k;
        if (best < 0)
            break;
        Box b = boxes[best];
        int mid = (b.from + b.to) / 2, side = b.side;
        std::nth_element(all.begin() + b.from, all.begin() + mid, all.begin() + b.to, [&](int l, int r) { return rgb[l * 3 + side] < rgb[r * 3 + side]; });
        boxes[best] = measure(b.from, mid);
        boxes.push_back(measure(mid, b.to));
    }
    unsigned char palette[256 * 3] = {};
    palette[255 * 3 + 2] = 255; // (blue: seen through)
    std::vector<unsigned char> index(N * N, 255);
    for (int k = 0; k < (int)boxes.size(); k++)
    {
        int sum[3] = {}, n = boxes[k].to - boxes[k].from;
        for (int j = boxes[k].from; j < boxes[k].to; j++)
        {
            index[all[j]] = (unsigned char)k;
            for (int c = 0; c < 3; c++)
                sum[c] += rgb[all[j] * 3 + c];
        }
        for (int c = 0; c < 3; c++)
            palette[k * 3 + c] = (unsigned char)(sum[c] / n);
    }
    wad.assign(NSD_SIZE, 0);
    auto word = [&](size_t at, unsigned v) { memcpy(&wad[at], &v, 4); };
    const unsigned lump = 12, size = 22572, info = lump + size;
    memcpy(&wad[0], "WAD3", 4), word(4, 1), word(8, info);
    memcpy(&wad[lump], name, strlen(name)), word(lump + 16, N), word(lump + 20, N);
    unsigned at = 40;
    for (int m = 0; m < 4; m++)
    {
        word(lump + 24 + m * 4, at);
        for (int y = 0; y < N; y += 1 << m)
            for (int x = 0; x < N; x += 1 << m)
                wad[lump + at++] = index[y * N + x];
    }
    wad[lump + at] = 0, wad[lump + at + 1] = 1; // 256 colours
    memcpy(&wad[lump + at + 2], palette, sizeof(palette));
    word(info, lump), word(info + 4, size), word(info + 8, size), word(info + 12, 0x43);
    memcpy(&wad[info + 16], name, strlen(name));
    return true;
}
