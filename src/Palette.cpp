/*---------------------------------------------------------*\
| Palette.cpp                                               |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "Palette.h"

#include <algorithm>
#include <limits>

namespace hi75c
{

constexpr int    REFINE_PASSES   = 4;
constexpr double REUSE_TOLERANCE = 1.2;

typedef std::array<unsigned int, KEY_COUNT> Assignment;

static int Channel(const Color& c, int channel)
{
    return(channel == 0 ? c.r : (channel == 1 ? c.g : c.b));
}

static int Distance(const Color& a, const Color& b)
{
    const int dr = a.r - b.r;
    const int dg = a.g - b.g;
    const int db = a.b - b.b;

    return(dr * dr + dg * dg + db * db);
}

/*---------------------------------------------------------*\
| Repeatedly halve the box with the widest color range      |
\*---------------------------------------------------------*/
static std::vector<Color> MedianCut(const Frame& frame, unsigned int max_colors)
{
    std::vector<std::vector<Color>> boxes(1, std::vector<Color>(frame.begin(), frame.end()));

    while(boxes.size() < max_colors)
    {
        std::size_t widest_box     = 0;
        int         widest_channel = 0;
        int         widest_range   = 0;

        for(std::size_t box = 0; box < boxes.size(); box++)
        {
            for(int channel = 0; channel < 3; channel++)
            {
                auto range = std::minmax_element(boxes[box].begin(), boxes[box].end(),
                    [channel](const Color& a, const Color& b) { return(Channel(a, channel) < Channel(b, channel)); });

                const int width = Channel(*range.second, channel) - Channel(*range.first, channel);

                if(width > widest_range)
                {
                    widest_box     = box;
                    widest_channel = channel;
                    widest_range   = width;
                }
            }
        }

        if(widest_range == 0)
        {
            break;
        }

        std::vector<Color>& box = boxes[widest_box];

        std::sort(box.begin(), box.end(),
            [widest_channel](const Color& a, const Color& b) { return(Channel(a, widest_channel) < Channel(b, widest_channel)); });

        std::vector<Color> upper(box.begin() + box.size() / 2, box.end());
        box.resize(box.size() / 2);
        boxes.push_back(std::move(upper));
    }

    std::vector<Color> palette;

    for(const std::vector<Color>& box : boxes)
    {
        palette.push_back(box[box.size() / 2]);
    }

    return(palette);
}

static double Assign(const Frame& frame, const std::vector<Color>& palette, Assignment& assignment)
{
    double error = 0;

    for(unsigned int key = 0; key < KEY_COUNT; key++)
    {
        int best = std::numeric_limits<int>::max();

        for(unsigned int entry = 0; entry < palette.size(); entry++)
        {
            const int distance = Distance(frame[key], palette[entry]);

            if(distance < best)
            {
                best            = distance;
                assignment[key] = entry;
            }
        }

        error += best;
    }

    return(error);
}

/*---------------------------------------------------------*\
| Lloyd iterations. Returns the remaining squared error.    |
\*---------------------------------------------------------*/
static double Refine(const Frame& frame, std::vector<Color>& palette, Assignment& assignment)
{
    for(int pass = 0; pass < REFINE_PASSES; pass++)
    {
        Assign(frame, palette, assignment);

        std::vector<std::array<unsigned int, 4>> sums(palette.size(), std::array<unsigned int, 4>{});

        for(unsigned int key = 0; key < KEY_COUNT; key++)
        {
            std::array<unsigned int, 4>& sum = sums[assignment[key]];

            sum[0] += frame[key].r;
            sum[1] += frame[key].g;
            sum[2] += frame[key].b;
            sum[3] += 1;
        }

        for(std::size_t entry = 0; entry < palette.size(); entry++)
        {
            const std::array<unsigned int, 4>& sum = sums[entry];

            if(sum[3] > 0)
            {
                palette[entry].r = (uint8_t)((sum[0] + sum[3] / 2) / sum[3]);
                palette[entry].g = (uint8_t)((sum[1] + sum[3] / 2) / sum[3]);
                palette[entry].b = (uint8_t)((sum[2] + sum[3] / 2) / sum[3]);
            }
        }
    }

    return(Assign(frame, palette, assignment));
}

std::vector<ColorGroup> PaletteReducer::Reduce(const Frame& frame, unsigned int max_colors)
{
    max_colors = std::max(1u, max_colors);

    /*-----------------------------------------------------*\
    | Exact grouping, given up once there are too many      |
    | colors                                                |
    \*-----------------------------------------------------*/
    std::vector<Color> palette;
    Assignment         assignment{};
    bool               exact = true;

    for(unsigned int key = 0; key < KEY_COUNT && exact; key++)
    {
        const std::size_t entry = std::find(palette.begin(), palette.end(), frame[key]) - palette.begin();

        if(entry == palette.size())
        {
            if(palette.size() == max_colors)
            {
                exact = false;
                break;
            }

            palette.push_back(frame[key]);
        }

        assignment[key] = (unsigned int)entry;
    }

    if(!exact)
    {
        palette            = MedianCut(frame, max_colors);
        const double error = Refine(frame, palette, assignment);

        if(previous.size() == max_colors)
        {
            Assignment   reused_assignment{};
            const double reused_error = Refine(frame, previous, reused_assignment);

            if(reused_error <= error * REUSE_TOLERANCE)
            {
                palette    = previous;
                assignment = reused_assignment;
            }
        }
    }

    previous = palette;

    std::vector<ColorGroup> groups(palette.size());

    for(std::size_t entry = 0; entry < palette.size(); entry++)
    {
        groups[entry].color = palette[entry];
    }

    for(unsigned int key = 0; key < KEY_COUNT; key++)
    {
        groups[assignment[key]].keys.push_back(KEYS[key].index);
    }

    groups.erase(std::remove_if(groups.begin(), groups.end(), [](const ColorGroup& group) { return(group.keys.empty()); }), groups.end());

    return(groups);
}

}
