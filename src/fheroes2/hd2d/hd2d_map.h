// The adventure map in 3D (see src/hd2d/hd2d_api.h). Without the renderer nothing of it is there.
#pragma once

#include <cstdint>
#include <optional>

#include "math_base.h"

namespace fheroes2
{
    class Image;
}

namespace Interface
{
    class GameArea;
}

namespace hd2d
{
#ifdef HD2D
    // Hands over what is in sight and leaves room for it in the picture. False: the map is to be drawn as always.
    bool drawMap( const Interface::GameArea & area, fheroes2::Image & output, const int flags );

    // The tile under a point of the screen, -1: none. Nothing: ask the flat map.
    std::optional<int32_t> getTileAt( const fheroes2::Rect & roi, const fheroes2::Point & point );
#else
    inline bool drawMap( const Interface::GameArea & /* area */, fheroes2::Image & /* output */, const int /* flags */ )
    {
        return false;
    }

    inline std::optional<int32_t> getTileAt( const fheroes2::Rect & /* roi */, const fheroes2::Point & /* point */ )
    {
        return std::nullopt;
    }
#endif
}
