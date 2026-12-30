// The 3D renderer, as the rest of fheroes2 sees it. Built without it (no HD2D) every call here is empty and the game is upstream's.
#pragma once

#include <cstdint>
#include <vector>

struct SDL_Window;
union SDL_Event;

namespace hd2d
{
    // Two indices of the palette that no picture of the game uses, 1 to 9, mean "the 3D picture shows here": 1 all of it, more: darker, below a shadow.
    constexpr uint8_t keyColor = 1;
    constexpr uint8_t keyColorLast = 9;

#ifdef HD2D
    // The window is drawn by us, the engine has no renderer of its own.
    bool isActive();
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
#else
    inline bool isActive()
    {
        return false;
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
#endif
}
