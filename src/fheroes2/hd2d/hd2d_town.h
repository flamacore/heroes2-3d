// Towns in 3D. The game draws its town as always: the pictures of its buildings are taken on their way to the screen and stand in the
// 3D landscape. The town then fills the window and the panel with the armies is at the bottom of it.
#pragma once

#include <cstdint>

#include "math_base.h"
#include "screen.h"

namespace fheroes2
{
    class Sprite;
}

namespace hd2d
{
#ifdef HD2D
    // The dialog of a town, as long as this exists.
    class TownDialog
    {
    public:
        TownDialog();
        TownDialog( const TownDialog & ) = delete;
        TownDialog & operator=( const TownDialog & ) = delete;
        ~TownDialog();

        // Whether it fills the window. The area of the original dialog (640 x 480) is then at the bottom, with the 3D picture instead of its upper part.
        bool isOn() const;

        // Until the next events the mouse is where it points at in the town, as if the town were drawn in the dialog's area.
        void mapMouse() const;

        // The building under the mouse, 0: none.
        void setPointedBuilding( const uint32_t building ) const;
    };

    // Where windows of 640 x 480 open: over the panel of a town in 3D, otherwise in the middle.
    int32_t getTownWindowTop();

    // The town is drawn now.
    void startTownPicture( const int race, const fheroes2::Point & offset );

    // What comes next belongs to this building.
    void setTownBuilding( const uint32_t building );

    // A part of the town. True: it was taken, it needs no drawing.
    bool addTownPicture( const fheroes2::Sprite & image, const int icnId, const uint32_t icnIndex, const fheroes2::Point & offset, const uint8_t alpha );

    // It is done: hands it over and leaves room for it on the screen.
    void showTown();
#else
    class TownDialog
    {
    public:
        TownDialog()
        {
            // Do nothing.
        }

        TownDialog( const TownDialog & ) = delete;
        TownDialog & operator=( const TownDialog & ) = delete;

        bool isOn() const
        {
            return false;
        }

        void mapMouse() const
        {
            // Do nothing.
        }

        void setPointedBuilding( const uint32_t /* building */ ) const
        {
            // Do nothing.
        }
    };

    inline int32_t getTownWindowTop()
    {
        return ( fheroes2::Display::instance().height() - fheroes2::Display::DEFAULT_HEIGHT ) / 2;
    }

    inline void startTownPicture( const int /* race */, const fheroes2::Point & /* offset */ )
    {
        // Do nothing.
    }

    inline void setTownBuilding( const uint32_t /* building */ )
    {
        // Do nothing.
    }

    inline bool addTownPicture( const fheroes2::Sprite & /* image */, const int /* icnId */, const uint32_t /* icnIndex */, const fheroes2::Point & /* offset */,
                                const uint8_t /* alpha */ )
    {
        return false;
    }

    inline void showTown()
    {
        // Do nothing.
    }
#endif
}
