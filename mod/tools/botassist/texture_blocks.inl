// Pictures compressed in blocks (DXT1 and DXT5), made half as wide and high without the graphics card: four blocks of 4x4 pixels
// are read, each square of four pixels becomes one, and the sixteen that are left are written as one block.
struct TbPixel
{
    int r, g, b, a;
};

static TbPixel TbColor(unsigned c)
{
    int r = c >> 11 & 31, g = c >> 5 & 63, b = c & 31;
    return { r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, 255 };
}

// the colours a block has to choose from; in DXT1, with the first one not above the second, the fourth is see-through
static void TbColors(unsigned c0, unsigned c1, bool dxt1, TbPixel out[4])
{
    TbPixel a = out[0] = TbColor(c0), b = out[1] = TbColor(c1);
    if (dxt1 && c0 <= c1)
    {
        out[2] = { (a.r + b.r) / 2, (a.g + b.g) / 2, (a.b + b.b) / 2, 255 };
        out[3] = { 0, 0, 0, 0 };
        return;
    }
    out[2] = { (2 * a.r + b.r) / 3, (2 * a.g + b.g) / 3, (2 * a.b + b.b) / 3, 255 };
    out[3] = { (a.r + 2 * b.r) / 3, (a.g + 2 * b.g) / 3, (a.b + 2 * b.b) / 3, 255 };
}

static void TbAlphas(int a0, int a1, int out[8])
{
    out[0] = a0, out[1] = a1;
    int steps = a0 > a1 ? 7 : 5;
    for (int i = 1; i < steps; i++)
        out[i + 1] = ((steps - i) * a0 + i * a1) / steps;
    if (steps == 5)
        out[6] = 0, out[7] = 255;
}

static void TbRead(const unsigned char* block, bool dxt1, TbPixel out[16])
{
    const unsigned char* c = dxt1 ? block : block + 8;
    TbPixel colors[4];
    TbColors(c[0] | c[1] << 8, c[2] | c[3] << 8, dxt1, colors);
    for (int i = 0; i < 16; i++)
        out[i] = colors[c[4 + i / 4] >> i % 4 * 2 & 3];
    if (dxt1)
        return;
    int alphas[8];
    TbAlphas(block[0], block[1], alphas);
    unsigned long long bits = 0;
    for (int i = 0; i < 6; i++)
        bits |= (unsigned long long)block[2 + i] << 8 * i;
    for (int i = 0; i < 16; i++)
        out[i].a = alphas[bits >> 3 * i & 7];
}

static void TbWrite(const TbPixel in[16], bool dxt1, unsigned char* block)
{
    TbPixel lo = { 255, 255, 255, 255 }, hi = { 0, 0, 0, 0 };
    bool holes = false;
    for (int i = 0; i < 16; i++)
    {
        lo.a = (std::min)(lo.a, in[i].a), hi.a = (std::max)(hi.a, in[i].a);
        if (dxt1 && in[i].a < 128)
        {
            holes = true;
            continue;
        }
        lo.r = (std::min)(lo.r, in[i].r), hi.r = (std::max)(hi.r, in[i].r);
        lo.g = (std::min)(lo.g, in[i].g), hi.g = (std::max)(hi.g, in[i].g);
        lo.b = (std::min)(lo.b, in[i].b), hi.b = (std::max)(hi.b, in[i].b);
    }
    if (hi.r < lo.r)
        lo.r = lo.g = lo.b = 0, hi = { 0, 0, 0, hi.a };
    // (red and blue may go the other way than green: the diagonal of the box that the colours follow)
    int cr = 0, cb = 0, mr = (lo.r + hi.r) / 2, mg = (lo.g + hi.g) / 2, mb = (lo.b + hi.b) / 2;
    for (int i = 0; i < 16; i++)
        if (!dxt1 || in[i].a >= 128)
            cr += (in[i].r - mr) * (in[i].g - mg), cb += (in[i].b - mb) * (in[i].g - mg);
    if (cr < 0)
        std::swap(lo.r, hi.r);
    if (cb < 0)
        std::swap(lo.b, hi.b);
    unsigned c0 = hi.r >> 3 << 11 | hi.g >> 2 << 5 | hi.b >> 3, c1 = lo.r >> 3 << 11 | lo.g >> 2 << 5 | lo.b >> 3;
    if ((c0 < c1) != holes)
        std::swap(c0, c1);
    TbPixel colors[4];
    TbColors(c0, c1, dxt1, colors);
    unsigned char* c = dxt1 ? block : block + 8;
    c[0] = (unsigned char)c0, c[1] = (unsigned char)(c0 >> 8), c[2] = (unsigned char)c1, c[3] = (unsigned char)(c1 >> 8);
    int choices = dxt1 && c0 <= c1 ? 3 : 4;
    for (int y = 0; y < 4; y++)
    {
        unsigned row = 0;
        for (int x = 0; x < 4; x++)
        {
            const TbPixel& p = in[y * 4 + x];
            int best = 3, least = INT_MAX;
            if (!dxt1 || p.a >= 128)
                for (int k = 0; k < choices; k++)
                {
                    int r = p.r - colors[k].r, g = p.g - colors[k].g, b = p.b - colors[k].b, far1 = r * r * 2 + g * g * 4 + b * b;
                    if (far1 < least)
                        least = far1, best = k;
                }
            row |= best << x * 2;
        }
        c[4 + y] = (unsigned char)row;
    }
    if (dxt1)
        return;
    int alphas[8];
    TbAlphas(hi.a, lo.a, alphas);
    unsigned long long bits = 0;
    for (int i = 0; i < 16; i++)
    {
        int best = 0;
        for (int k = 1; k < 8; k++)
            if (abs(in[i].a - alphas[k]) < abs(in[i].a - alphas[best]))
                best = k;
        bits |= (unsigned long long)best << 3 * i;
    }
    block[0] = (unsigned char)hi.a, block[1] = (unsigned char)lo.a;
    for (int i = 0; i < 6; i++)
        block[2 + i] = (unsigned char)(bits >> 8 * i);
}

// half the size, in "out" (w and h, the size it comes with, are 8 or more and divisible by 8)
static void TbHalf(const unsigned char* in, int w, int h, bool dxt1, unsigned char* out)
{
    int size = dxt1 ? 8 : 16, across = w / 4;
    for (int y = 0; y < h / 8; y++)
        for (int x = 0; x < w / 8; x++, out += size)
        {
            TbPixel p[16];
            for (int k = 0; k < 4; k++)
            {
                TbPixel b[16];
                TbRead(in + ((y * 2 + k / 2) * across + x * 2 + k % 2) * size, dxt1, b);
                for (int i = 0; i < 4; i++)
                {
                    const TbPixel *q = b + i / 2 * 8 + i % 2 * 2, *all[4] = { q, q + 1, q + 4, q + 5 };
                    TbPixel sum = {};
                    int seen = 0;
                    for (auto one : all)
                    {
                        sum.a += one->a;
                        if (!dxt1 || one->a)
                            sum.r += one->r, sum.g += one->g, sum.b += one->b, seen++;
                    }
                    seen = (std::max)(seen, 1);
                    p[(k / 2 * 2 + i / 2) * 4 + k % 2 * 2 + i % 2] = { sum.r / seen, sum.g / seen, sum.b / seen, sum.a / 4 };
                }
            }
            TbWrite(p, dxt1, out);
        }
}
