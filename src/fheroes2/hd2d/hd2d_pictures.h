// The game's pictures for the 3D renderer: put together from their parts, cut out, coloured, into its atlas.
#pragma once

#ifdef HD2D

#include <cstdint>
#include <functional>
#include <vector>

#include "image.h"
#include "math_base.h"
#include "scene.h"

namespace hd2d
{
    // The game turns some of its colours in circles: how far, now. 0 .. 19
    uint32_t colorCycle();

    // A colour of the game's palette: red first, opaque.
    uint32_t colorOf( const uint8_t index, const uint32_t cycle );

    // Whether a pixel of this colour is a liquid: hd::LIQ_..
    uint32_t liquidOf( const uint8_t index );

    // An image and where it goes: its upper left corner.
    struct Layer
    {
        const fheroes2::Image * image{ nullptr };
        fheroes2::Point position;
        bool isFlipped{ false };
        // Without the pixels that are painted as water.
        bool isWithoutWater{ false };
    };

    // A picture of something, in the atlas. The canvas: all that it could cover, always the same for one thing, whatever it does.
    struct Picture
    {
        hd::Img img;
        fheroes2::Size canvas;
        int atlas{ -1 };
        bool isCycling{ false };
    };

    // The layers' positions are inside of the canvas. key: names this picture, the same key means the same picture.
    const Picture & getPicture( const uint64_t key, const std::vector<Layer> & layers, const fheroes2::Size & canvas );

    // How deep a picture is. stands: for every column of tiles which rows of them, from below, it stands on (first > last: none).
    int getShape( const uint64_t key, const Picture & picture, const bool isFlat, const std::vector<std::pair<int, int>> & stands );

    // Mixes a number into a key.
    inline uint64_t mix( const uint64_t key, const uint64_t value )
    {
        uint64_t k = ( key ^ value ) * 0x9E3779B97F4A7C15ULL;
        return k ^ ( k >> 29 );
    }

    // A sprite with this picture: left edge of the canvas and its lower one, on the map.
    hd::Spr makeSprite( const Picture & picture, const float left, const float below, const int fx );
}

#endif
