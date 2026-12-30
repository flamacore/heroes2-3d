#ifdef HD2D

#include "hd2d_pictures.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <unordered_map>

#include "image_palette.h"
#include "pal.h"

namespace
{
    bool isCyclingColor( const uint8_t index )
    {
        return ( index >= 214 && index <= 221 ) || ( index >= 231 && index <= 241 );
    }

    struct Content
    {
        std::vector<uint32_t> pixels;
        bool isCycling{ false };
    };

    void compose( Content & content, const std::vector<hd2d::Layer> & layers, const fheroes2::Size & canvas, const uint32_t cycle )
    {
        content.pixels.assign( static_cast<size_t>( canvas.width ) * canvas.height, 0 );
        content.isCycling = false;

        for ( const hd2d::Layer & layer : layers ) {
            const int32_t width = layer.image->width();
            const int32_t height = layer.image->height();
            const uint8_t * index = layer.image->image();
            const uint8_t * transform = layer.image->singleLayer() ? nullptr : layer.image->transform();

            for ( int32_t y = std::max( 0, -layer.position.y ); y < std::min( height, canvas.height - layer.position.y ); ++y ) {
                for ( int32_t x = std::max( 0, -layer.position.x ); x < std::min( width, canvas.width - layer.position.x ); ++x ) {
                    const size_t from = static_cast<size_t>( y ) * width + ( layer.isFlipped ? width - 1 - x : x );
                    // Shadows have a transform of their own kind: ours are real ones.
                    if ( transform != nullptr && transform[from] != 0 ) {
                        continue;
                    }
                    if ( layer.isWithoutWater && hd2d::liquidOf( index[from] ) == hd::LIQ_WATER ) {
                        continue;
                    }

                    content.pixels[static_cast<size_t>( y + layer.position.y ) * canvas.width + x + layer.position.x] = hd2d::colorOf( index[from], cycle );
                    content.isCycling = content.isCycling || isCyclingColor( index[from] );
                }
            }
        }
    }
}

namespace hd2d
{
    uint32_t colorCycle()
    {
        return static_cast<uint32_t>( std::fmod( hd::now() / 0.22, 20.0 ) );
    }

    uint32_t colorOf( const uint8_t index, const uint32_t cycle )
    {
        static const std::vector<uint32_t> colors = [] {
            const auto palette = fheroes2::getNormalizedRGBGamePalette();
            std::vector<uint32_t> result;
            for ( uint32_t step = 0; step < 20; ++step ) {
                for ( const uint8_t id : PAL::GetCyclingPalette( step ) ) {
                    result.push_back( palette[id].getRGBA() );
                }
            }
            return result;
        }();

        return colors[static_cast<size_t>( cycle % 20 ) * 256 + index];
    }

    uint32_t liquidOf( const uint8_t index )
    {
        if ( index >= 231 && index <= 241 ) {
            return hd::LIQ_WATER;
        }
        if ( index >= 214 && index <= 217 ) {
            return hd::LIQ_LAVA;
        }
        return hd::LIQ_NONE;
    }

    const Picture & getPicture( const uint64_t key, const std::vector<Layer> & layers, const fheroes2::Size & canvas )
    {
        static std::unordered_map<uint64_t, Picture> pictures;
        static std::unordered_map<uint64_t, bool> cycling;
        static Content content;

        // Most pictures have none of the colours that move.
        const auto known = cycling.find( key );
        const uint32_t cycle = colorCycle();
        const auto keyNow = [key, cycle]( const bool isCycling ) { return isCycling ? mix( key, cycle + 1 ) : key; };

        if ( known != cycling.end() ) {
            const auto found = pictures.find( keyNow( known->second ) );
            if ( found != pictures.end() && found->second.atlas == hd::g_atlas_gen ) {
                return found->second;
            }
        }

        compose( content, layers, canvas, cycle );
        cycling[key] = content.isCycling;

        int32_t left = canvas.width;
        int32_t right = 0;
        int32_t top = canvas.height;
        int32_t bottom = 0;
        for ( int32_t y = 0; y < canvas.height; ++y ) {
            for ( int32_t x = 0; x < canvas.width; ++x ) {
                if ( content.pixels[static_cast<size_t>( y ) * canvas.width + x] != 0 ) {
                    left = std::min( left, x );
                    right = std::max( right, x + 1 );
                    top = std::min( top, y );
                    bottom = std::max( bottom, y + 1 );
                }
            }
        }

        Picture result;
        result.canvas = canvas;
        result.isCycling = content.isCycling;
        if ( left < right ) {
            std::vector<uint32_t> cut( static_cast<size_t>( right - left ) * ( bottom - top ) );
            for ( int32_t y = top; y < bottom; ++y ) {
                std::copy_n( &content.pixels[static_cast<size_t>( y ) * canvas.width + left], right - left, &cut[static_cast<size_t>( y - top ) * ( right - left )] );
            }
            result.img = hd::atlas_add( cut.data(), right - left, bottom - top );
            result.img.ox = static_cast<int16_t>( left );
            result.img.oy = static_cast<int16_t>( canvas.height - bottom );
            result.img.ex += static_cast<float>( result.img.ox );
            result.img.ey += static_cast<float>( result.img.oy );
        }
        // Adding it may have made the atlas start over.
        result.atlas = hd::g_atlas_gen;

        static int atlas = -1;
        if ( atlas != hd::g_atlas_gen ) {
            atlas = hd::g_atlas_gen;
            pictures.clear();
        }
        return pictures[keyNow( content.isCycling )] = result;
    }

    int getShape( const uint64_t key, const Picture & picture, const bool isFlat, const std::vector<std::pair<int, int>> & stands )
    {
        static std::unordered_map<uint64_t, int> shapes;
        const auto known = shapes.find( key );
        if ( known != shapes.end() && hd::shape_live( known->second ) ) {
            return hd::shape_slot( known->second );
        }

        const int columns = std::max( picture.canvas.width / 32, 1 );
        std::vector<int> first( columns, 1 );
        std::vector<int> last( columns, 0 );
        for ( size_t i = 0; i < std::min<size_t>( stands.size(), columns ); ++i ) {
            first[i] = stands[i].first;
            last[i] = stands[i].second;
        }

        const hd::Spr sprite = makeSprite( picture, 0, 0, 0 );
        const int number = hd::shape_make( picture.canvas.width, picture.canvas.height, isFlat, first.data(), last.data(),
                                           [&sprite]( const int x, const int y ) { return hd::atlas_solid( sprite, x - sprite.ox, y - sprite.oy ); } );
        shapes[key] = number;
        return hd::shape_slot( number );
    }

    hd::Spr makeSprite( const Picture & picture, const float left, const float below, const int fx )
    {
        hd::Spr s = {};
        s.x = left;
        s.y = below;
        s.u = picture.img.u;
        s.v = picture.img.v;
        s.w = picture.img.w;
        s.h = picture.img.h;
        s.ox = picture.img.ox;
        s.oy = picture.img.oy;
        s.layer = picture.img.layer;
        s.fx = static_cast<uint8_t>( fx );
        s.shape = 0xffff;
        s.ex = picture.img.ex;
        s.ey = picture.img.ey;
        s.emit = picture.img.emit;
        s.glow = picture.img.glow;
        s.ax = left + static_cast<float>( picture.canvas.width ) / 2;
        s.ay = below;
        return s;
    }
}

#endif
