#pragma once
#include <string_view>

namespace fpv
{
// Original monoline lettering. Coordinates are relative to the letter height.
template <class Stroke> void wordmark(Stroke &&stroke, float x, float y, float height, bool compact = false)
{
    const std::string_view letters = compact ? "A" : "AERISFPV";
    unsigned index = 0;
    for (const char letter : letters)
    {
        auto line = [&](float x1, float y1, float x2, float y2) {
            stroke(x + x1 * height, y + y1 * height, x + x2 * height, y + y2 * height, index >= 5);
        };
        switch (letter)
        {
        case 'A':
            line(0, 1, .34f, 0);
            line(.34f, 0, .68f, 1);
            line(.16f, .62f, .52f, .62f);
            break;
        case 'E':
            line(.63f, 0, 0, 0);
            line(0, 0, 0, 1);
            line(0, 1, .63f, 1);
            line(0, .48f, .49f, .48f);
            break;
        case 'R':
            line(0, 1, 0, 0);
            line(0, 0, .5f, 0);
            line(.5f, 0, .65f, .15f);
            line(.65f, .15f, .65f, .38f);
            line(.65f, .38f, .5f, .52f);
            line(.5f, .52f, 0, .52f);
            line(.3f, .52f, .69f, 1);
            break;
        case 'I':
            line(.1f, 0, .58f, 0);
            line(.34f, 0, .34f, 1);
            line(.1f, 1, .58f, 1);
            break;
        case 'S':
            line(.63f, 0, .12f, 0);
            line(.12f, 0, 0, .15f);
            line(0, .15f, 0, .37f);
            line(0, .37f, .12f, .49f);
            line(.12f, .49f, .52f, .49f);
            line(.52f, .49f, .65f, .63f);
            line(.65f, .63f, .65f, .85f);
            line(.65f, .85f, .52f, 1);
            line(.52f, 1, 0, 1);
            break;
        case 'F':
            line(0, 1, 0, 0);
            line(0, 0, .63f, 0);
            line(0, .48f, .49f, .48f);
            break;
        case 'P':
            line(0, 1, 0, 0);
            line(0, 0, .5f, 0);
            line(.5f, 0, .65f, .15f);
            line(.65f, .15f, .65f, .4f);
            line(.65f, .4f, .5f, .55f);
            line(.5f, .55f, 0, .55f);
            break;
        case 'V':
            line(0, 0, .34f, 1);
            line(.34f, 1, .68f, 0);
            break;
        }
        x += height * .94f;
        ++index;
    }
}
inline float wordmark_width(float height)
{
    return height * 7.26f;
}
} // namespace fpv
