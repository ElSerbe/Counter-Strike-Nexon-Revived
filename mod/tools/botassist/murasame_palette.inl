// Palette-only recoloring of three Murasame world effects, from the user's
// own game files. The studio header, meshes, indices and texture pixels
// remain byte-for-byte the original; only the selected RGB palette changes.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

static double MraPaletteRound(double value)
{
    const double whole = std::floor(value);
    const double remainder = value - whole;
    return whole + (remainder > .5 || (remainder == .5 && std::fmod(whole, 2.) != 0.));
}

static bool MraOrangePalette(std::vector<unsigned char>& data, const char* texture)
{
    if (data.size() < 244 || std::memcmp(data.data(), "IDST", 4) != 0)
        return false;
    auto number = [&](size_t offset) {
        uint32_t value;
        std::memcpy(&value, data.data() + offset, sizeof(value));
        return value;
    };
    const size_t textures = number(180), descriptors = number(184);
    if (!textures || textures > 256 || descriptors > data.size() ||
        textures > (data.size() - descriptors) / 80)
        return false;
    for (size_t i = 0; i < textures; ++i)
    {
        const size_t at = descriptors + i * 80;
        const char* name = (const char*)data.data() + at;
        if (!std::memchr(name, 0, 64) || std::strcmp(name, texture))
            continue;
        const size_t width = number(at + 68), height = number(at + 72), pixels = number(at + 76);
        if (!width || !height || pixels > data.size() ||
            width > (data.size() - pixels) / height)
            return false;
        const size_t start = pixels + width * height;
        if (data.size() - start < 256 * 3)
            return false;
        for (size_t j = 0; j < 256; ++j)
        {
            unsigned char* rgb = data.data() + start + j * 3;
            const double r = rgb[0] / 255., g = rgb[1] / 255., b = rgb[2] / 255.;
            const double vmax = (std::max)({r, g, b}), vmin = (std::min)({r, g, b});
            const double range = vmax - vmin;
            if (range == 0.)
                continue;
            const double saturation = range / vmax;
            const double rc = (vmax - r) / range, gc = (vmax - g) / range, bc = (vmax - b) / range;
            const double sector = r == vmax ? bc - gc : g == vmax ? 2. + rc - bc : 4. + gc - rc;
            double hue = std::fmod(sector / 6., 1.);
            if (hue < 0.) hue += 1.;
            if (hue < .60 || hue > .94 || saturation < .12)
                continue;
            const double orange = .095 * 6.;
            rgb[0] = (unsigned char)MraPaletteRound(vmax * 255.);
            rgb[1] = (unsigned char)MraPaletteRound(vmax * (1. - saturation * (1. - orange)) * 255.);
            rgb[2] = (unsigned char)MraPaletteRound(vmax * (1. - saturation) * 255.);
        }
        return true;
    }
    return false;
}
