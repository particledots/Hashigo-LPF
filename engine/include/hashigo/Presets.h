// Hashigo LPF engine: the factory presets (Logic's preset menu and the panel's). Header only.
//
// Milestone 1 (0.1.0) has one entry, Init (the first-load settings); the level-matched factory presets arrive in
// milestone 2 (0.2.0). A preset sets every control except Pitch Snap, Scale, Key and Quality (and Zoom), which stay as
// they were.

#pragma once
#include "Params.h"

namespace hl
{
namespace presets
{
    struct Info { const char* name; const char* shortName; };
    inline constexpr int kNumPresets = 1;
    inline constexpr Info kInfo[kNumPresets] = { { "Init", "INIT" } };

    inline Params presetParams (int /*index*/, const Params& keep)
    {
        Params p;
        p.snap = keep.snap; p.scale = keep.scale; p.key = keep.key; p.quality = keep.quality;
        return p;
    }
} // namespace presets
} // namespace hl
