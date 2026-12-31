// The 3D renderer, as the rest of fheroes2 sees it. Built without it (no HD2D) every call here is empty and the game is upstream's.
#pragma once

#include <cstdint>
#include <vector>

#include "math_base.h"

struct SDL_Window;
union SDL_Event;

namespace fheroes2
{
    class Image;
}

namespace hd2d
{
    // Two indices of the palette that no picture of the game uses, 1 to 9, mean "the 3D picture shows here": 1 all of it, more: darker, below a shadow.
    constexpr uint8_t keyColor = 1;
    constexpr uint8_t keyColorLast = 9;

#ifdef HD2D
    // The window is drawn by us, the engine has no renderer of its own.
    bool isActive();
    // The window has to be made with these flags of SDL as well.
    uint32_t windowFlags();
    // From now on; false: this computer can't, all stays as it is.
    bool attach( SDL_Window * window, const int32_t gameWidth, const int32_t gameHeight );
    // The game ends, its window goes.
    void detach();
    // A new picture of the game: 32 bits, blue first.
    void show( const void * pixels, const int32_t width, const int32_t height, const int32_t pitch );
    // The picture's colours: puts the key ones in.
    void setKeyColors( std::vector<uint32_t> & palette );
    // The same for a palette that dims the picture.
    void dimKeyColors( std::vector<uint8_t> & palette, const uint8_t alpha );
    // An event of the window: the mouse gets its place in the game's picture; true: it was meant for us.
    bool handleEvent( SDL_Event & event );
    // Opens the window with our settings.
    void openSettings();
    bool isSettingsOpen();
    // To be called when that changes: the mouse pointer is to be drawn anew.
    void setPointerUpdater( void ( *updater )() );
    void setVSync( const bool enable );

    // What is drawn on this image is told to us as well: the field of a battle. The game sets all three (the tools have no battles).
    inline const fheroes2::Image * recordedImage = nullptr;
    inline bool isRecorded( const fheroes2::Image & image )
    {
        return &image == recordedImage;
    }

    inline void ( *recordDrawing )( const fheroes2::Image & in, const int32_t inX, const int32_t inY, const int32_t outX, const int32_t outY, const int32_t width,
                                    const int32_t height, const bool isFlipped, const uint8_t alpha, const uint8_t * palette )
        = nullptr;
    inline void ( *recordLine )( const fheroes2::Point & start, const fheroes2::Point & end, const uint8_t color, const fheroes2::Rect & roi ) = nullptr;
#else
    inline bool isActive()
    {
        return false;
    }

    inline uint32_t windowFlags()
    {
        return 0;
    }

    inline bool attach( SDL_Window * /* window */, const int32_t /* gameWidth */, const int32_t /* gameHeight */ )
    {
        return false;
    }

    inline void detach()
    {
        // Do nothing.
    }

    inline void show( const void * /* pixels */, const int32_t /* width */, const int32_t /* height */, const int32_t /* pitch */ )
    {
        // Do nothing.
    }

    inline void setKeyColors( std::vector<uint32_t> & /* palette */ )
    {
        // Do nothing.
    }

    inline void dimKeyColors( std::vector<uint8_t> & /* palette */, const uint8_t /* alpha */ )
    {
        // Do nothing.
    }

    inline bool handleEvent( SDL_Event & /* event */ )
    {
        return false;
    }

    inline void openSettings()
    {
        // Do nothing.
    }

    inline bool isSettingsOpen()
    {
        return false;
    }

    inline void setPointerUpdater( void ( * /* updater */ )() )
    {
        // Do nothing.
    }

    inline void setVSync( const bool /* enable */ )
    {
        // Do nothing.
    }

    inline bool isRecorded( const fheroes2::Image & /* image */ )
    {
        return false;
    }

    inline void recordDrawing( const fheroes2::Image & /* in */, const int32_t /* inX */, const int32_t /* inY */, const int32_t /* outX */, const int32_t /* outY */,
                               const int32_t /* width */, const int32_t /* height */, const bool /* isFlipped */, const uint8_t /* alpha */,
                               const uint8_t * /* palette */ )
    {
        // Do nothing.
    }

    inline void recordLine( const fheroes2::Point & /* start */, const fheroes2::Point & /* end */, const uint8_t /* color */, const fheroes2::Rect & /* roi */ )
    {
        // Do nothing.
    }
#endif
}
