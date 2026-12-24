// ---------------------------------------------------------------- crosshair codes
// The share codes of Counter-Strike's own crosshairs, so one made there, or copied from any page of them, works here and the
// other way round. A code is a number in base 57 (its first character is the lowest) written as bytes, the highest first;
// byte 0 is the sum of the others. Read: CSGO-xxxxx-xxxxx-xxxxx-xxxxx-xxxxx (18 bytes, versions 1, 3 and 4) and CS2's
// CS + 44 characters (32 bytes). Ours are written as version 1. The launcher has the same in Crosshair.cs.
struct VcCross
{
    float length = 5, thickness = 1, gap = 0, outline = 1; // in the units of a screen 480 lines high, but the outline (pixels)
    int r = 50, g = 250, b = 50, a = 255;
    int style = 4; // 4 (and 1) still, 5 opens when you shoot, the others open as the aim gets worse
    bool outlined = false, dot = false, tee = false, bars = true;
};

static bool VcBytes(const std::string& code, size_t from, int chars, unsigned char* out, int size)
{
    static const char letters[] = "ABCDEFGHJKLMNOPQRSTUVWXYZabcdefhijkmnopqrstuvwxyz23456789";
    memset(out, 0, size);
    std::string s;
    for (size_t i = from; i < code.size(); i++)
        if (code[i] != '-')
            s += code[i];
    if ((int)s.size() != chars)
        return false;
    for (size_t i = s.size(); i-- > 0;)
    {
        const char* at = strchr(letters, s[i]);
        if (!at || !*at)
            return false;
        int carry = (int)(at - letters);
        for (int k = size - 1; k >= 0; k--)
        {
            carry += out[k] * 57;
            out[k] = (unsigned char)carry;
            carry >>= 8;
        }
        if (carry)
            return false;
    }
    int sum = 0;
    for (int k = 1; k < size; k++)
        sum += out[k];
    return out[0] == (unsigned char)sum;
}

static bool VcReadCode(const std::string& code, VcCross& c)
{
    unsigned char d[32];
    VcCross n;
    auto colour = [&](int at) { n.r = d[at]; n.g = d[at + 1]; n.b = d[at + 2]; n.a = d[at + 3]; };
    // the newer ones are in pixels of the screen they were made on
    auto pixels = [&](int height, int length, int thickness, int gap, int style) {
        float k = 480.0f / (height >= 240 && height <= 8640 ? height : 1080);
        n.length = length * k;
        n.thickness = thickness * k;
        n.gap = gap * k - 4;
        n.bars = style != 6;
        n.dot |= style == 6;
        n.style = style == 3 || style == 4 || style == 8 || style == 9 ? 4 : style == 5 ? 5 : 2;
    };
    if (code.compare(0, 4, "CSGO") == 0 && VcBytes(code, 4, 25, d, 18))
    {
        if (d[1] == 1)
        {
            n.gap = (signed char)d[2] / 10.0f;
            n.outline = d[3] / 2.0f;
            colour(4);
            n.outlined = (d[10] & 8) != 0;
            n.thickness = d[12] / 10.0f;
            n.style = d[13] >> 1 & 7;
            n.dot = (d[13] & 0x10) != 0;
            if (!(d[13] & 0x40)) // "use alpha" off: CS:GO's own 200
                n.a = 200;
            n.tee = (d[13] & 0x80) != 0;
            n.length = d[14] / 10.0f;
            static const int colours[5][3] = { { 250, 50, 50 }, { 50, 250, 50 }, { 250, 250, 50 }, { 50, 50, 250 }, { 50, 250, 250 } };
            int k = d[10] & 7; // 5: its own colour
            if (k < 5)
                n.r = colours[k][0], n.g = colours[k][1], n.b = colours[k][2];
        }
        else if (d[1] == 3 || d[1] == 4)
        {
            unsigned bits = d[10] | d[11] << 8 | d[12] << 16 | (unsigned)d[13] << 24;
            n.outlined = d[1] == 3 ? (d[2] & 0x20) != 0 : (bits >> 28 & 3) != 0;
            n.dot = (d[2] & 0x40) != 0;
            n.tee = (d[2] & 0x80) != 0;
            colour(3);
            pixels(d[14] | d[15] << 8, d[8], bits >> 23 & 31, d[7], d[2] & 15);
        }
        else
            return false;
    }
    else if (code.compare(0, 2, "CS") == 0 && VcBytes(code, 2, 44, d, 32) && d[1] == 1)
    {
        n.dot = (d[4] & 0x40) != 0;
        n.tee = (d[4] & 0x80) != 0;
        colour(5);
        n.outlined = d[13] >> 6 != 0;
        pixels(d[2] | d[3] << 8, d[16], d[13] & 63, (short)(d[14] | d[15] << 8), d[4] & 31);
    }
    else
        return false;
    c = n;
    return true;
}

// the pixels it's made of: x, y (from the middle), width, height, and whether it's the black edge. open: how much more apart
// the bars are than when still; longer: how much longer they are
struct VcRect { int x, y, w, h; bool edge; };
static int VcShape(const VcCross& c, int height, float open, float longer, VcRect* out)
{
    float k = height / 480.0f;
    int length = c.length > 0 ? (int)floorf(c.length * k + longer + 0.5f) : 0, thick = (std::max)(1, (int)floorf(c.thickness * k + 0.5f)), d = (int)floorf((c.gap + 4) * k + open + 0.5f),
        edge = c.outlined ? (std::max)(1, (int)floorf(c.outline + 0.5f)) : 0, half = thick / 2, odd = thick & 1, n = 0;
    VcRect parts[5];
    if (c.bars && length > 0)
    {
        parts[n++] = { -d - length, -half, length, thick, false };
        parts[n++] = { d + odd, -half, length, thick, false };
        if (!c.tee)
            parts[n++] = { -half, -d - length, thick, length, false };
        parts[n++] = { -half, d + odd, thick, length, false };
    }
    if (c.dot)
        parts[n++] = { -half, -half, thick, thick, false };
    int all = 0;
    for (int i = 0; edge && i < n; i++)
        out[all++] = { parts[i].x - edge, parts[i].y - edge, parts[i].w + 2 * edge, parts[i].h + 2 * edge, true };
    for (int i = 0; i < n; i++)
        out[all++] = parts[i];
    return all;
}
