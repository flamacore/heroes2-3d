// Battles in 3D. The game draws its battlefield as always, on an image that isn't shown: every picture on the way there becomes a thing
// that stands on the field. Meanwhile the field has a place outside of the screen, where the mouse is put when it is above the 3D picture,
// and the bar with the buttons is at the bottom of the window.
#pragma once

#include <cstdint>

#include "math_base.h"

namespace fheroes2
{
    class Image;
}

namespace Battle
{
    class Unit;
}

namespace hd2d
{
    struct BattleField
    {
        const fheroes2::Image * surface{ nullptr };
        // The shadows of cells that can be reached, without and with the grid, of another unit's cells and of those under the mouse.
        const fheroes2::Image * reachable{ nullptr };
        const fheroes2::Image * reachableInGrid{ nullptr };
        const fheroes2::Image * marked{ nullptr };
        const fheroes2::Image * underMouse{ nullptr };
        int32_t tileIndex{ -1 };
        int groundIcn{ 0 };
        int borderIcn{ 0 };
        bool isUnderwater{ false };
    };

    enum class BattleThing : uint8_t
    {
        // Whatever it is: near which unit or part of the castle it's drawn tells where it stands.
        ANYTHING,
        // It isn't needed in 3D.
        NOTHING,
        // The unit itself.
        UNIT,
        // Something that happens to a unit.
        ON_UNIT,
        LEFT_HERO,
        RIGHT_HERO,
        // A catapult or an obstacle.
        OBJECT,
        // It flies from one point to another one.
        MISSILE,
        // It happens on a cell.
        ON_CELL,
        // It stands where its lower edge is.
        UPRIGHT,
    };

#ifdef HD2D
    // Whether the battle that is on is shown in 3D.
    bool isBattleOn();

    void startBattle( const BattleField & field );
    void endBattle();

    // Whether 3D was switched on or off since the last call.
    bool isBattleSwitched();

    // From here on another picture of the field is drawn.
    // marked: the creature whose reach will be shown.
    void startBattlePicture( const int coverIcn, const uint32_t bridgeFrame, const Battle::Unit * current, const Battle::Unit * marked );

    // It is done: hands it over and leaves room for it on the screen. False: the battle isn't in 3D.
    bool showBattle();

    // What a point of the screen means on the field.
    fheroes2::Point getBattleFieldPoint( const fheroes2::Point & point );

    // The number at a unit. True: it needs no other one.
    bool addBattleLabel( const Battle::Unit & unit, const int indicator );

    // A window next to a unit. True: it got another place.
    bool placeBattleWindow( const fheroes2::Rect & unit, fheroes2::Rect & window );

    // These are for one picture. The ground trembles.
    void shakeBattle( const int32_t x, const int32_t y );

    // All of it gets a colour (parts of 255, more shines), strength: of 255.
    void colorBattle( const int32_t red, const int32_t green, const int32_t blue, const int32_t strength );

    // A wave of death goes over the field and is at this column of it.
    void waveBattle( const int32_t x );

    // What is drawn on the field as long as this exists. The id is the one of a unit or a cell; 1 for the flag of a hero.
    class BattlePart
    {
    public:
        explicit BattlePart( const BattleThing thing, const uint32_t id = 0 );
        BattlePart( const BattleThing thing, const Battle::Unit & unit );
        BattlePart( const fheroes2::Point & start, const fheroes2::Point & end );
        BattlePart( const BattlePart & ) = delete;
        BattlePart & operator=( const BattlePart & ) = delete;
        ~BattlePart();

        struct State
        {
            BattleThing thing{ BattleThing::ANYTHING };
            uint32_t id{ 0 };
            const Battle::Unit * unit{ nullptr };
            fheroes2::Point start;
            fheroes2::Point end;
            // The rows of the field below its ends.
            float startFoot{ 0 };
            float endFoot{ 0 };
        };

    private:
        State _previous;
    };
#else
    inline bool isBattleOn()
    {
        return false;
    }

    inline void startBattle( const BattleField & /* field */ )
    {
        // Do nothing.
    }

    inline void endBattle()
    {
        // Do nothing.
    }

    inline bool isBattleSwitched()
    {
        return false;
    }

    inline void startBattlePicture( const int /* coverIcn */, const uint32_t /* bridgeFrame */, const Battle::Unit * /* current */,
                                    const Battle::Unit * /* marked */ )
    {
        // Do nothing.
    }

    inline bool showBattle()
    {
        return false;
    }

    inline fheroes2::Point getBattleFieldPoint( const fheroes2::Point & point )
    {
        return point;
    }

    inline bool addBattleLabel( const Battle::Unit & /* unit */, const int /* indicator */ )
    {
        return false;
    }

    inline bool placeBattleWindow( const fheroes2::Rect & /* unit */, fheroes2::Rect & /* window */ )
    {
        return false;
    }

    inline void shakeBattle( const int32_t /* x */, const int32_t /* y */ )
    {
        // Do nothing.
    }

    inline void colorBattle( const int32_t /* red */, const int32_t /* green */, const int32_t /* blue */, const int32_t /* strength */ )
    {
        // Do nothing.
    }

    inline void waveBattle( const int32_t /* x */ )
    {
        // Do nothing.
    }

    class BattlePart
    {
    public:
        explicit BattlePart( const BattleThing /* thing */, const uint32_t /* id */ = 0 )
        {
            // Do nothing.
        }

        BattlePart( const BattleThing /* thing */, const Battle::Unit & /* unit */ )
        {
            // Do nothing.
        }

        BattlePart( const fheroes2::Point & /* start */, const fheroes2::Point & /* end */ )
        {
            // Do nothing.
        }

        BattlePart( const BattlePart & ) = delete;
        BattlePart & operator=( const BattlePart & ) = delete;
    };
#endif
}
