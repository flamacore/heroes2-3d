// The adventure map in 3D (see src/engine/hd2d_api.h). Without the renderer nothing of it is there.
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
    bool drawMap( const Interface::GameArea & area, fheroes2::Image & output, const int flags, const bool isEditor );

    // The player whose turn it is sees all of the map: for testing, Ctrl+Shift+R.
    void revealMap();

    // The tile under a point of the screen, -1: none. Nothing: ask the flat map.
    std::optional<int32_t> getTileAt( const fheroes2::Rect & roi, const fheroes2::Point & point );

    // The button that opens the settings of the 3D picture, on phones and tablets. The top right corner of the place for it is given.
    void drawMenuButton( const fheroes2::Point & topRight );

    // True: the mouse is on this button.
    bool processMenuButton();

    // Something else was shown in 3D and is over: the map is behind the picture again.
    void showMapAgain();

    // As long as it exists, the map is dim where a spell cast from a tile does not reach: more than half this distance away.
    class SpellArea
    {
    public:
        SpellArea( const int32_t tileIndex, const int32_t distance );
        SpellArea( const SpellArea & ) = delete;
        SpellArea & operator=( const SpellArea & ) = delete;
        ~SpellArea();

        // False: the map is flat, and the game has to draw it.
        static bool isOn();
        static bool contains( const int32_t tileIndex );
    };
#else
    inline bool drawMap( const Interface::GameArea & /* area */, fheroes2::Image & /* output */, const int /* flags */, const bool /* isEditor */ )
    {
        return false;
    }

    inline void drawMenuButton( const fheroes2::Point & /* topRight */ )
    {
        // Do nothing.
    }

    inline bool processMenuButton()
    {
        return false;
    }

    inline std::optional<int32_t> getTileAt( const fheroes2::Rect & /* roi */, const fheroes2::Point & /* point */ )
    {
        return std::nullopt;
    }

    class SpellArea
    {
    public:
        SpellArea( const int32_t /* tileIndex */, const int32_t /* distance */ ) {}

        static bool isOn()
        {
            return false;
        }

        static bool contains( const int32_t /* tileIndex */ )
        {
            return false;
        }
    };
#endif
}
