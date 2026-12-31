#ifdef HD2D

#include "hd2d_battle.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstring>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <unordered_map>
#include <utility>

#include "army_troop.h"
#include "battle_arena.h"
#include "battle_board.h"
#include "battle_bridge.h"
#include "battle_catapult.h"
#include "battle_cell.h"
#include "battle_tower.h"
#include "battle_troop.h"
#include "castle.h"
#include "color.h"
#include "config.h"
#include "game_assets.h"
#include "hd2d_api.h"
#include "hd2d_map.h"
#include "hd2d_pictures.h"
#include "icn.h"
#include "image.h"
#include "monster_anim.h"
#include "pal.h"
#include "race.h"
#include "scene.h"
#include "screen.h"
#include "settings.h"
#include "world.h"

namespace
{
    // How far the feet of a unit are above the lower edge of its cell.
    constexpr int32_t feetOffset = 9;

    constexpr uint32_t uidUnit = 0x30000;
    constexpr uint32_t uidHero = 0x32000;
    constexpr uint32_t uidMissile = 0x34000;
    constexpr uint32_t uidObject = 0x36000;
    constexpr uint32_t uidBubble = 0x38000;

    constexpr uint8_t cellReachable = 1;
    constexpr uint8_t cellUnderMouse = 2;
    constexpr uint8_t cellMarked = 4;
    constexpr uint8_t cellMarkedByEnemy = 8;

    // ---------------------------------------------------------------- pictures

    struct Cut
    {
        hd::Img img;
        // Where it is in the image it was cut from: its upper left corner.
        int32_t x{ 0 };
        int32_t y{ 0 };
        bool isCycling{ false };
        // How much of it is red like fire.
        float fire{ 0 };
        int atlas{ -1 };
    };

    struct Source
    {
        const fheroes2::Image & image;
        fheroes2::Rect roi;
        const uint8_t * palette{ nullptr };
    };

    // Images of the game change a lot: palettes for spells, contours. So a picture is known by its look.
    uint64_t getKey( const Source & source )
    {
        const int32_t stride = source.image.width();
        uint64_t key = hd2d::mix( static_cast<uint64_t>( source.roi.width ) << 32 | static_cast<uint32_t>( source.roi.height ),
                                  source.palette == nullptr ? 0 : 1 + static_cast<uint64_t>( source.palette[60] ) );
        const auto add = [&key, &source, stride]( const uint8_t * data ) {
            for ( int32_t y = 0; y < source.roi.height; ++y ) {
                const uint8_t * line = data + static_cast<ptrdiff_t>( source.roi.y + y ) * stride + source.roi.x;
                int32_t x = 0;
                uint64_t part = 0;
                for ( ; x + 8 <= source.roi.width; x += 8 ) {
                    std::memcpy( &part, line + x, 8 );
                    key = hd2d::mix( key, part );
                }
                part = 0;
                std::memcpy( &part, line + x, static_cast<size_t>( source.roi.width - x ) );
                key = hd2d::mix( key, part );
            }
        };
        add( source.image.image() );
        if ( !source.image.singleLayer() ) {
            add( source.image.transform() );
        }
        return key;
    }

    const Cut & getCut( const uint64_t imageKey, const Source & source )
    {
        static std::unordered_map<uint64_t, Cut> cuts;
        static std::unordered_map<uint64_t, bool> cycling;

        const uint32_t cycle = hd2d::colorCycle();
        const auto keyNow = [imageKey, cycle]( const bool isCycling ) { return isCycling ? hd2d::mix( imageKey, cycle + 1 ) : imageKey; };
        if ( const auto known = cycling.find( imageKey ); known != cycling.end() ) {
            const auto found = cuts.find( keyNow( known->second ) );
            if ( found != cuts.end() && found->second.atlas == hd::g_atlas_gen ) {
                return found->second;
            }
        }

        static std::vector<uint32_t> pixels;
        const fheroes2::Rect & roi = source.roi;
        pixels.assign( static_cast<size_t>( roi.width ) * roi.height, 0 );

        Cut result;
        int32_t left = roi.width;
        int32_t right = 0;
        int32_t top = roi.height;
        int32_t bottom = 0;
        float solid = 0;
        float red = 0;
        for ( int32_t y = 0; y < roi.height; ++y ) {
            const ptrdiff_t line = static_cast<ptrdiff_t>( roi.y + y ) * source.image.width() + roi.x;
            for ( int32_t x = 0; x < roi.width; ++x ) {
                // The other values of this layer are see-through or a shadow: ours are real ones.
                if ( !source.image.singleLayer() && source.image.transform()[line + x] != 0 ) {
                    continue;
                }
                uint8_t index = source.image.image()[line + x];
                if ( source.palette != nullptr ) {
                    index = source.palette[index];
                }
                result.isCycling = result.isCycling || ( index >= 214 && index <= 221 ) || ( index >= 231 && index <= 241 );
                pixels[static_cast<size_t>( y ) * roi.width + x] = hd2d::colorOf( index, cycle );
                left = std::min( left, x );
                right = std::max( right, x + 1 );
                top = std::min( top, y );
                bottom = std::max( bottom, y + 1 );
                ++solid;
                if ( const uint32_t color = pixels[static_cast<size_t>( y ) * roi.width + x]; ( color & 255 ) > 70 && ( color & 255 ) > 2 * std::max( color >> 8 & 255, color >> 16 & 255 ) ) {
                    ++red;
                }
            }
        }
        result.fire = red / std::max( solid, 1.F );

        if ( left < right ) {
            // There has to be room for an outline.
            constexpr int32_t margin = 3;
            const int32_t width = right - left + 2 * margin;
            std::vector<uint32_t> cut( static_cast<size_t>( width ) * ( bottom - top + 2 * margin ), 0 );
            for ( int32_t y = top; y < bottom; ++y ) {
                std::copy_n( &pixels[static_cast<size_t>( y ) * roi.width + left], right - left, &cut[static_cast<size_t>( y - top + margin ) * width + margin] );
            }
            result.img = hd::atlas_add( cut.data(), width, bottom - top + 2 * margin );
            result.x = left - margin;
            result.y = top - margin;
        }

        static int atlas = -1;
        if ( atlas != hd::g_atlas_gen ) {
            atlas = hd::g_atlas_gen;
            cuts.clear();
        }
        // Adding it may have made the atlas start over.
        result.atlas = hd::g_atlas_gen;
        cycling[imageKey] = result.isCycling;
        return cuts[keyNow( result.isCycling )] = result;
    }

    int getShape( const uint64_t imageKey, const Cut & cut, const int kind, const int32_t below, const int32_t foot )
    {
        static std::unordered_map<uint64_t, int> shapes;
        const uint64_t key = hd2d::mix( imageKey, static_cast<uint64_t>( kind ) << 40 | static_cast<uint64_t>( below ) << 20 | static_cast<uint32_t>( foot & 0xfffff ) );
        const auto known = shapes.find( key );
        if ( known != shapes.end() && hd::shape_live( known->second ) ) {
            return hd::shape_slot( known->second );
        }

        hd::Spr sprite = {};
        sprite.u = cut.img.u;
        sprite.v = cut.img.v;
        sprite.w = cut.img.w;
        sprite.h = cut.img.h;
        sprite.layer = cut.img.layer;
        const int number = hd::thing_shape( cut.img.w, cut.img.h, below, foot, kind, [&sprite]( const int x, const int y ) { return hd::atlas_solid( sprite, x, y ); } );
        shapes[key] = number;
        return hd::shape_slot( number );
    }

    // ---------------------------------------------------------------- the battle

    struct Piece
    {
        fheroes2::Image image;
        fheroes2::Point position;
    };

    struct BattleState
    {
        hd2d::BattleField field;
        bool isOn{ false };
        int coverIcn{ ICN::UNKNOWN };
        uint32_t bridgeFrame{ 0 };
        const Battle::Unit * current{ nullptr };
        uint8_t markedCell{ cellMarked };

        std::shared_ptr<const hd::MapData> land;
        // What stands around.
        std::vector<Piece> pieces;

        // Of the picture that is being drawn.
        std::vector<hd::Spr> sprites;
        std::vector<hd::Label> labels;
        std::vector<hd::Body> bodies;
        std::array<uint8_t, hd::HEX_W * hd::HEX_H> cells{};
        fheroes2::Image lines;
        bool hasLines{ false };
        std::array<float, 2> heroFeet{};
        std::array<float, 2> shake{};
        std::array<float, 4> light{};
        float wave{ -1 };

        hd2d::BattlePart::State part;
        // How many pictures the part has already.
        int32_t drawn{ 0 };

        std::vector<uint32_t> units;

        uint32_t getUnitId( const uint32_t id )
        {
            auto found = std::find( units.begin(), units.end(), id );
            if ( found == units.end() ) {
                found = units.insert( units.end(), id );
            }
            // More than this many can't be there at once; the renderer has room for these.
            return uidUnit + static_cast<uint32_t>( found - units.begin() ) % 42 * 8;
        }
    };

    std::unique_ptr<BattleState> battle;

    bool isWanted()
    {
        return hd2d::isActive() && hd::cfg.on != 0 && hd::cfg.battle != 0 && hd::g_atlas_layers > 0;
    }

    bool isMoving( const Battle::Unit & unit )
    {
        switch ( unit.GetAnimationState() ) {
        case Monster_Info::MOVE_START:
        case Monster_Info::MOVING:
        case Monster_Info::MOVE_END:
        case Monster_Info::MOVE_QUICK:
        case Monster_Info::FLY_UP:
        case Monster_Info::FLY_LAND:
            return true;
        default:
            break;
        }
        return false;
    }

    struct Place
    {
        int32_t left{ 0 };
        int32_t top{ 0 };
        bool isFlipped{ false };
        // The row where it stands and, if it's known, the column.
        float foot{ 0 };
        std::optional<float> x;
    };

    hd::Spr * addSprite( const Source & source, const int kind, const Place & place, const int effects, const uint32_t uid )
    {
        const uint64_t key = getKey( source );
        const Cut & cut = getCut( key, source );
        if ( cut.img.w == 0 ) {
            return nullptr;
        }

        const int32_t lowest = place.top + cut.y + cut.img.h;
        const int32_t foot = static_cast<int32_t>( std::lround( place.foot ) );
        const int32_t bottom = ( kind == hd::K_STAND || kind == hd::K_SOFT ) ? std::max( lowest, foot + 28 ) : lowest;

        hd::Spr s = {};
        s.x = static_cast<float>( battle->land->ox + place.left + ( place.isFlipped ? source.roi.width - cut.x - cut.img.w : cut.x ) );
        s.y = static_cast<float>( battle->land->oy + bottom );
        s.u = cut.img.u;
        s.v = cut.img.v;
        s.w = cut.img.w;
        s.h = cut.img.h;
        s.layer = cut.img.layer;
        s.oy = static_cast<int16_t>( bottom - lowest );
        s.fx = static_cast<uint8_t>( effects | ( place.isFlipped ? 128 : 0 ) );
        s.shape = static_cast<uint16_t>( getShape( key, cut, kind, bottom - lowest, bottom - foot ) );
        s.uid = uid;
        s.ex = cut.img.ex;
        s.ey = cut.img.ey + static_cast<float>( bottom - lowest );
        s.emit = cut.img.emit;
        s.glow = cut.img.glow;
        s.ax = place.x ? static_cast<float>( battle->land->ox ) + *place.x : s.x + static_cast<float>( s.w ) / 2;
        s.ay = static_cast<float>( battle->land->oy ) + place.foot;
        s.scale = 1;
        if ( kind == hd::K_THING && battle->land->ground != hd::T_LAVA ) {
            // Orange rocks aren't fire.
            s.emit = 0;
        }
        else if ( cut.img.emit > static_cast<float>( cut.img.w ) * cut.img.h * ( kind == hd::K_SOFT ? 0.03F : 0.10F ) ) {
            s.fx |= hd::FX_GLOW;
        }
        else if ( kind == hd::K_SOFT && cut.fire > 0.5F && battle->part.thing != hd2d::BattleThing::MISSILE ) {
            // Fire spells are red all over. (So is the wood of an arrow.)
            s.fx |= hd::FX_GLOW;
            s.emit = static_cast<float>( cut.img.w ) * cut.img.h * 0.4F;
            s.glow = 0x2868FF;
            s.ex = static_cast<float>( cut.img.w ) / 2;
            s.ey = static_cast<float>( cut.img.h ) / 2 + static_cast<float>( bottom - lowest );
        }
        if ( kind == hd::K_STAND || kind == hd::K_SOFT || ( kind == hd::K_THING && cut.img.w < 140 ) ) {
            s.turn = 1;
        }

        battle->sprites.push_back( s );
        return &battle->sprites.back();
    }

    // ---------------------------------------------------------------- where things are

    struct Landmark
    {
        fheroes2::Point point;
        float foot;
    };

    // What the catapult hits, where towers and the catapult shoot from: a point in the game's picture and the row where it stands in 3D.
    const std::vector<Landmark> & getLandmarks()
    {
        static const std::vector<Landmark> landmarks = [] {
            using Target = Battle::CastleDefenseStructure;
            std::vector<Landmark> result;
            const std::vector<std::pair<Target, float>> targets{ { Target::WALL1, 104.F },         { Target::WALL2, 190.F },
                                                                 { Target::WALL3, 358.F },         { Target::WALL4, 440.F },
                                                                 { Target::TOWER1, 154.F },        { Target::TOWER2, 404.F },
                                                                 { Target::BRIDGE, 276.F },        { Target::CENTRAL_TOWER, 314.F },
                                                                 { Target::TOP_BRIDGE_TOWER, 236.F }, { Target::BOTTOM_BRIDGE_TOWER, 320.F } };
            for ( const auto & [target, foot] : targets ) {
                result.push_back( { Battle::Catapult::GetTargetPosition( target, true ), foot } );
            }
            result.push_back( { { 410, 70 }, 152.F } );
            result.push_back( { { 410, 320 }, 402.F } );
            result.push_back( { { 560, 170 }, 314.F } );
            result.push_back( { { 30, 290 }, 425.F } );
            return result;
        }();
        return landmarks;
    }

    // The row below a point of the game's picture that belongs to something.
    std::optional<float> getFootBelow( const fheroes2::Point & point )
    {
        std::optional<float> result;
        float nearest = 45 * 45;
        const auto add = [&point, &result, &nearest]( const float x, const float top, const float bottom, const float foot ) {
            const float dx = static_cast<float>( point.x ) - x;
            const float dy = static_cast<float>( point.y ) - std::clamp( static_cast<float>( point.y ), top, bottom );
            if ( dx * dx + dy * dy < nearest ) {
                nearest = dx * dx + dy * dy;
                result = foot;
            }
        };

        for ( const hd::Spr & s : battle->sprites ) {
            if ( ( s.uid >= uidUnit && s.uid < uidMissile ) && ( s.fx & hd::FX_SOFT ) == 0 ) {
                const float bottom = s.y - static_cast<float>( battle->land->oy + s.oy );
                add( s.ax - static_cast<float>( battle->land->ox ), bottom - s.h, bottom, s.ay - static_cast<float>( battle->land->oy ) );
            }
        }
        if ( Battle::Arena::GetCastle() != nullptr ) {
            for ( const Landmark & mark : getLandmarks() ) {
                add( static_cast<float>( mark.point.x ), static_cast<float>( mark.point.y ), static_cast<float>( mark.point.y ), mark.foot );
            }
        }
        return result;
    }

    // The same between two points.
    float getFootOnWay( const hd2d::BattlePart::State & way, const float x, const float y )
    {
        const float dx = static_cast<float>( way.end.x - way.start.x );
        const float dy = static_cast<float>( way.end.y - way.start.y );
        const float length = dx * dx + dy * dy;
        const float progress
            = length < 1 ? 1 : std::clamp( ( ( x - static_cast<float>( way.start.x ) ) * dx + ( y - static_cast<float>( way.start.y ) ) * dy ) / length, 0.F, 1.F );
        return way.startFoot + ( way.endFoot - way.startFoot ) * progress;
    }

    // ---------------------------------------------------------------- the land

    int getTownKind( const int race )
    {
        switch ( race ) {
        case Race::KNGT:
            return 0;
        case Race::BARB:
            return 1;
        case Race::SORC:
            return 2;
        case Race::WRLK:
            return 3;
        case Race::WZRD:
            return 4;
        default:
            break;
        }
        return 5;
    }

    int getTownGround( const int race )
    {
        static constexpr std::array<int, 6> icns{ ICN::CASTBKGK, ICN::CASTBKGB, ICN::CASTBKGS, ICN::CASTBKGW, ICN::CASTBKGZ, ICN::CASTBKGN };
        return icns[getTownKind( race )];
    }

    // The game has all that stands around the field in one picture and the raised ground on it in another one. This takes them apart, into things that don't touch.
    std::vector<Piece> getPieces( const int icn, const bool isBorder )
    {
        std::vector<Piece> pieces;
        if ( icn == ICN::UNKNOWN ) {
            return pieces;
        }

        const fheroes2::Sprite & sprite = Assets::getImage( icn, 0 );
        const int32_t width = sprite.width();
        const int32_t height = sprite.height();
        std::vector<uint8_t> isSeen( static_cast<size_t>( width ) * height, 0 );
        const auto isSolid = [&sprite, width]( const int32_t x, const int32_t y ) { return sprite.transform()[static_cast<ptrdiff_t>( y ) * width + x] == 0; };

        for ( int32_t start = 0; start < width * height; ++start ) {
            if ( isSeen[start] != 0 || !isSolid( start % width, start / width ) ) {
                continue;
            }

            std::vector<int32_t> found{ start };
            isSeen[start] = 1;
            int32_t left = width;
            int32_t right = 0;
            int32_t top = height;
            int32_t bottom = 0;
            for ( size_t i = 0; i < found.size(); ++i ) {
                const int32_t x = found[i] % width;
                const int32_t y = found[i] / width;
                left = std::min( left, x );
                right = std::max( right, x + 1 );
                top = std::min( top, y );
                bottom = std::max( bottom, y + 1 );
                for ( int32_t v = std::max( y - 2, 0 ); v <= std::min( y + 2, height - 1 ); ++v ) {
                    for ( int32_t u = std::max( x - 2, 0 ); u <= std::min( x + 2, width - 1 ); ++u ) {
                        const int32_t next = v * width + u;
                        if ( isSeen[next] == 0 && isSolid( u, v ) ) {
                            isSeen[next] = 1;
                            found.push_back( next );
                        }
                    }
                }
            }

            // What the edge of the screen cuts can't stand anywhere: ours grows there. (And no crumbs.)
            if ( found.size() < 40 || ( isBorder && ( sprite.x() + left <= 0 || sprite.x() + right >= hd::PAINT_W ) ) ) {
                continue;
            }

            Piece piece;
            piece.image.resize( right - left, bottom - top );
            piece.image.reset();
            for ( const int32_t at : found ) {
                const ptrdiff_t to = static_cast<ptrdiff_t>( at / width - top ) * ( right - left ) + at % width - left;
                piece.image.image()[to] = sprite.image()[at];
                piece.image.transform()[to] = 0;
            }
            piece.position = { sprite.x() + left, sprite.y() + top };
            pieces.push_back( std::move( piece ) );
        }
        return pieces;
    }

    void makeLand()
    {
        hd::Arena arena;
        const hd2d::BattleField & field = battle->field;

        switch ( field.groundIcn ) {
        case ICN::CBKGDSRT:
            arena.ground = hd::T_SAND;
            arena.top = 96;
            break;
        case ICN::CBKGSNTR:
        case ICN::CBKGSNMT:
            arena.ground = hd::T_SNOW;
            arena.top = 93;
            break;
        case ICN::CBKGSWMP:
            arena.ground = hd::T_SWAMP;
            arena.top = 92;
            break;
        case ICN::CBKGCRCK:
            arena.ground = hd::T_WASTE;
            arena.top = 76;
            break;
        case ICN::CBKGBEAC:
            arena.ground = hd::T_SAND;
            arena.isBeach = true;
            arena.top = 88;
            break;
        case ICN::CBKGLAVA:
            arena.ground = hd::T_LAVA;
            arena.top = 88;
            break;
        case ICN::CBKGDITR:
        case ICN::CBKGDIMT:
            arena.ground = hd::T_DIRT;
            arena.top = 92;
            break;
        case ICN::CBKGWATR:
            arena.ground = hd::T_WATER;
            arena.top = 98;
            break;
        default:
            arena.ground = hd::T_GRASS;
            arena.top = field.groundIcn == ICN::CBKGGRTR ? 97 : 86;
            break;
        }
        arena.hasMountains = field.groundIcn == ICN::CBKGSNMT || field.groundIcn == ICN::CBKGDIMT || field.groundIcn == ICN::CBKGGRMT;
        arena.isSunken = field.isUnderwater;
        arena.seed = static_cast<uint32_t>( field.tileIndex ) * 7919 + world.CountDay();

        fheroes2::Image paint;
        paint._disableTransformLayer();
        paint.resize( hd::PAINT_W, hd::PAINT_H );
        paint.fill( 0 );
        const fheroes2::Sprite & background = Assets::getImage( field.groundIcn, 0 );
        fheroes2::Copy( background, 0, 0, paint, 0, 0, background.width(), background.height() );

        const Castle * castle = Battle::Arena::GetCastle();
        if ( castle != nullptr ) {
            arena.siege = 1 + getTownKind( castle->GetRace() );
            arena.hasMoat = castle->isBuild( BUILD_MOAT );
            const fheroes2::Sprite & ground = Assets::getImage( getTownGround( castle->GetRace() ), 1 );
            fheroes2::Blit( ground, paint, ground.x(), ground.y() );
        }

        const auto getColors = [&paint, &field]() {
            if ( field.isUnderwater ) {
                fheroes2::ApplyPalette( paint, PAL::GetPalette( PAL::PaletteType::BLUISH ) );
            }
            std::vector<uint32_t> colors( static_cast<size_t>( hd::PAINT_W ) * hd::PAINT_H );
            for ( size_t i = 0; i < colors.size(); ++i ) {
                colors[i] = hd2d::colorOf( paint.image()[i], 0 );
            }
            return colors;
        };
        const fheroes2::Image bare = paint;
        arena.bare = getColors();
        paint = bare;

        // What lies on the ground. The pool gets real water.
        for ( const Battle::Cell & cell : *Battle::Arena::GetBoard() ) {
            int icn = ICN::UNKNOWN;
            switch ( cell.GetObject() ) {
            case 0x90:
                icn = ICN::COBJ0016;
                break;
            case 0x9E:
                icn = ICN::COBJ0030;
                break;
            case 0x9F:
                icn = ICN::COBJ0031;
                break;
            default:
                continue;
            }
            const fheroes2::Sprite & sprite = Assets::getImage( icn, 0 );
            const fheroes2::Point at( cell.GetPos().x + cell.GetPos().width / 2 + sprite.x(), cell.GetPos().y + cell.GetPos().height + sprite.y() - feetOffset );
            fheroes2::Blit( sprite, paint, at.x, at.y );
            if ( icn == ICN::COBJ0016 ) {
                arena.ponds.push_back( { static_cast<float>( at.x ) + static_cast<float>( sprite.width() ) / 2,
                                         static_cast<float>( at.y ) + static_cast<float>( sprite.height() ) / 2, static_cast<float>( sprite.width() ) * 0.44F,
                                         static_cast<float>( sprite.height() ) * 0.42F } );
            }
        }
        arena.paint = getColors();
        for ( const Piece & piece : getPieces( battle->coverIcn, false ) ) {
            const int32_t size = piece.image.width() * piece.image.height();
            hd::Mound mound{ piece.position.x, piece.position.y, piece.image.width(), piece.image.height(), std::vector<uint32_t>( static_cast<size_t>( size ), 0 ) };
            for ( int32_t i = 0; i < size; ++i ) {
                if ( piece.image.transform()[i] == 0 ) {
                    mound.px[i] = hd2d::colorOf( piece.image.image()[i], 0 );
                }
            }
            arena.mounds.push_back( std::move( mound ) );
        }
        battle->land = hd::make_arena( arena );

        battle->pieces = getPieces( field.borderIcn, true );
    }

    // ---------------------------------------------------------------- handing it over

    uint32_t getFlagColor( const PlayerColor color )
    {
        switch ( color ) {
        case PlayerColor::BLUE:
            return 0x2050D8;
        case PlayerColor::GREEN:
            return 0x20A030;
        case PlayerColor::RED:
            return 0xD02020;
        case PlayerColor::YELLOW:
            return 0xD8C020;
        case PlayerColor::ORANGE:
            return 0xE88020;
        case PlayerColor::PURPLE:
            return 0x9030B0;
        default:
            break;
        }
        return 0x909090;
    }

    hd::Siege getSiege( const Castle & castle )
    {
        hd::Siege siege;
        siege.town = getTownKind( castle.GetRace() );
        siege.flag = getFlagColor( castle.GetColor() );
        siege.moat = castle.isBuild( BUILD_MOAT ) ? 1 : 0;

        const Battle::Bridge * bridge = Battle::Arena::GetBridge();
        if ( bridge == nullptr || bridge->isDestroyed() ) {
            siege.gate = 0;
        }
        else if ( battle->bridgeFrame != 0 ) {
            // It goes from 21, down, to 23.
            siege.gate = std::clamp( static_cast<int>( battle->bridgeFrame ) - 20, 1, 3 );
        }
        else {
            siege.gate = bridge->isDown() ? 1 : 3;
        }

        const auto getObject = []( const int32_t cell ) { return Battle::Board::GetCell( cell )->GetObject(); };
        constexpr std::array<int32_t, 4> walls{ Battle::Arena::CASTLE_FIRST_TOP_WALL_POS, Battle::Arena::CASTLE_SECOND_TOP_WALL_POS,
                                                Battle::Arena::CASTLE_THIRD_TOP_WALL_POS, Battle::Arena::CASTLE_FOURTH_TOP_WALL_POS };
        for ( size_t i = 0; i < walls.size(); ++i ) {
            siege.part[hd::PART_WALL + i] = static_cast<uint8_t>( std::clamp( getObject( walls[i] ), 0, 2 ) );
        }

        const auto isTowerWhole = [&getObject]( const int32_t cell, const Battle::TowerType type ) {
            const Battle::Tower * tower = Battle::Arena::GetTower( type );
            return getObject( cell ) != 1 && ( tower == nullptr || tower->isValid() );
        };
        siege.part[hd::PART_TOWER] = isTowerWhole( Battle::Arena::CASTLE_TOP_ARCHER_TOWER_POS, Battle::TowerType::TWR_LEFT ) ? 2 : 0;
        siege.part[hd::PART_TOWER + 1] = isTowerWhole( Battle::Arena::CASTLE_BOTTOM_ARCHER_TOWER_POS, Battle::TowerType::TWR_RIGHT ) ? 2 : 0;
        siege.part[hd::PART_GATE] = getObject( Battle::Arena::CASTLE_TOP_GATE_TOWER_POS ) == 1 ? 0 : 2;
        siege.part[hd::PART_GATE + 1] = getObject( Battle::Arena::CASTLE_BOTTOM_GATE_TOWER_POS ) == 1 ? 0 : 2;
        const Battle::Tower * keep = Battle::Arena::GetTower( Battle::TowerType::TWR_CENTER );
        siege.part[hd::PART_KEEP] = ( keep == nullptr || keep->isValid() ) ? 2 : 0;
        return siege;
    }

    // Bolts are drawn as lines: they become pictures in pieces, each of them at its place on the way.
    void takeLines()
    {
        if ( !battle->hasLines ) {
            return;
        }
        battle->hasLines = false;

        constexpr int32_t size = 64;
        for ( int32_t y = 0; y < hd::PAINT_H; y += size ) {
            for ( int32_t x = 0; x < hd::PAINT_W; x += size ) {
                const fheroes2::Rect roi( x, y, std::min( size, hd::PAINT_W - x ), std::min( size, hd::PAINT_H - y ) );
                bool isEmpty = true;
                for ( int32_t v = roi.y; v < roi.y + roi.height && isEmpty; ++v ) {
                    const uint8_t * line = battle->lines.transform() + static_cast<ptrdiff_t>( v ) * hd::PAINT_W + roi.x;
                    isEmpty = std::all_of( line, line + roi.width, []( const uint8_t value ) { return value != 0; } );
                }
                if ( isEmpty ) {
                    continue;
                }

                Place place;
                place.left = roi.x;
                place.top = roi.y;
                place.foot = getFootOnWay( battle->part, static_cast<float>( roi.x + roi.width / 2 ), static_cast<float>( roi.y + roi.height / 2 ) );
                place.foot = std::max( place.foot, static_cast<float>( roi.y + roi.height / 2 ) );
                addSprite( { battle->lines, roi, nullptr }, hd::K_SOFT, place, hd::FX_SOFT | hd::FX_GLOW, 0 );
            }
        }
    }

    // The game's bubbles come with the strip of background they rise before.
    void addBubbles()
    {
        static const std::array<fheroes2::Image, 3> images = [] {
            std::array<fheroes2::Image, 3> result;
            for ( int32_t i = 0; i < 3; ++i ) {
                const int32_t size = 4 + 2 * i;
                const float middle = static_cast<float>( size - 1 ) / 2;
                result[i].resize( size, size );
                result[i].reset();
                for ( int32_t k = 0; k < size * size; ++k ) {
                    const float distance = std::hypot( static_cast<float>( k % size ) - middle, static_cast<float>( k / size ) - middle );
                    if ( ( distance < middle + 0.3F && distance > middle - 0.8F ) || k == size + 1 + i * ( size + 1 ) ) {
                        fheroes2::SetPixel( result[i], k % size, k / size, 10 );
                    }
                }
            }
            return result;
        }();

        constexpr uint32_t count = 48;
        const double time = hd::now();
        for ( uint32_t i = 0; i < count; ++i ) {
            const auto random = [i]( const uint32_t number ) { return static_cast<float>( hd2d::mix( i * 8 + number, 0x9E37 ) % 1000 ) / 1000.F; };
            const double turn = time / static_cast<double>( 5 + 5 * random( 0 ) ) + static_cast<double>( random( 1 ) );
            const float progress = static_cast<float>( turn - std::floor( turn ) );
            const fheroes2::Image & image = images[i % images.size()];

            Place place;
            place.foot = 40 + 400 * random( 2 );
            place.x = -120 + 880 * random( 3 ) + 5 * std::sin( progress * 25 + static_cast<float>( i ) );
            place.left = static_cast<int32_t>( std::lround( *place.x ) ) - image.width() / 2;
            place.top = static_cast<int32_t>( std::lround( place.foot - 8 - 260 * progress ) );
            // A new one isn't the old one that fell down.
            const uint32_t uid = uidBubble + i * 2 + static_cast<uint32_t>( static_cast<int64_t>( turn ) % 2 );
            hd::Spr * s = addSprite( { image, { 0, 0, image.width(), image.height() }, nullptr }, hd::K_SOFT, place, hd::FX_SOFT, uid );
            if ( s != nullptr ) {
                s->fade = static_cast<uint8_t>( 255 - 170 * std::min( { progress * 8, ( 1 - progress ) * 4, 1.F } ) );
            }
        }
    }

    void publish()
    {
        if ( battle->land == nullptr ) {
            return;
        }

        const fheroes2::Display & display = fheroes2::Display::instance();
        const hd::MapData & land = *battle->land;

        auto scene = std::make_shared<hd::World>();
        scene->no = hd::scene_no();
        scene->t = hd::now();
        scene->map = battle->land;
        scene->rw = display.width();
        scene->rh = display.height();
        scene->cx = static_cast<float>( land.ox ) + hd::PAINT_W / 2.F;
        scene->cy = static_cast<float>( land.oy + hd::FIELD_Y );
        scene->wn = land.w;
        scene->wm = land.h;
        scene->fog.assign( static_cast<size_t>( land.w ) * land.h, 0 );
        scene->day = world.GetDay();

        const size_t count = battle->sprites.size();
        for ( const Piece & piece : battle->pieces ) {
            Place place;
            place.left = piece.position.x;
            place.top = piece.position.y;
            place.foot = static_cast<float>( piece.position.y + piece.image.height() - 9 );
            addSprite( { piece.image, { 0, 0, piece.image.width(), piece.image.height() }, nullptr }, hd::K_THING, place, 0,
                       uidObject + 0x1000 + static_cast<uint32_t>( &piece - battle->pieces.data() ) );
        }

        if ( battle->field.isUnderwater ) {
            addBubbles();
        }

        // What lies on the ground comes first, what is see-through last.
        for ( const hd::Spr & s : battle->sprites ) {
            if ( ( s.fx & hd::FX_FLAT ) != 0 ) {
                scene->spr.push_back( s );
            }
        }
        scene->flats = static_cast<int>( scene->spr.size() );
        for ( const bool isSoft : { false, true } ) {
            for ( const hd::Spr & s : battle->sprites ) {
                if ( ( s.fx & hd::FX_FLAT ) == 0 && ( ( s.fx & hd::FX_SOFT ) != 0 ) == isSoft ) {
                    scene->spr.push_back( s );
                }
            }
        }
        scene->stands = static_cast<int>( scene->spr.size() ) - scene->flats;
        battle->sprites.resize( count );

        auto state = std::make_shared<hd::Battle>();
        std::copy( battle->cells.begin(), battle->cells.end(), state->hex );
        state->grid = Settings::Get().BattleShowGrid();
        state->labels = battle->labels;
        std::copy( battle->shake.begin(), battle->shake.end(), state->shake );
        std::copy( battle->light.begin(), battle->light.end(), state->light );
        state->wave = battle->wave;
        if ( const Castle * castle = Battle::Arena::GetCastle(); castle != nullptr ) {
            state->siege = getSiege( *castle );
        }
        else if ( land.deck != 0 ) {
            state->siege.ship = 1;
            state->siege.flag = getFlagColor( Settings::Get().CurrentColor() );
        }
        scene->battle = state;
        hd::scene_publish( std::move( scene ) );
    }

    // ---------------------------------------------------------------- what the game draws

    void addUnit( const Source & source, Place & place, const fheroes2::Sprite * sprite, const uint8_t alpha )
    {
        const Battle::Unit & unit = *battle->part.unit;
        const uint32_t uid = battle->getUnitId( unit.GetUID() );
        if ( battle->drawn > 0 ) {
            // Its contour: a line of that colour.
            for ( auto s = battle->sprites.rbegin(); s != battle->sprites.rend(); ++s ) {
                if ( s->uid == uid ) {
                    const uint8_t * transform = source.image.transform();
                    const ptrdiff_t size = static_cast<ptrdiff_t>( source.image.width() ) * source.image.height();
                    const uint8_t * solid = std::find( transform, transform + size, static_cast<uint8_t>( 0 ) );
                    if ( solid != transform + size ) {
                        s->line = hd2d::colorOf( source.image.image()[solid - transform], 0 );
                    }
                    break;
                }
            }
            return;
        }
        if ( sprite == nullptr ) {
            return;
        }

        const fheroes2::Rect & cell = unit.GetRectPosition();
        place.foot = static_cast<float>( place.top - sprite->y() );
        if ( isMoving( unit ) ) {
            // The steps are in the pictures.
            place.x = static_cast<float>( place.left ) + static_cast<float>( sprite->width() ) / 2;
        }
        else {
            const int32_t half = unit.isWide() ? cell.width / 4 : 0;
            place.x = static_cast<float>( place.isFlipped ? place.left + sprite->x() + sprite->width() - 1 - half : place.left - sprite->x() + half );
        }

        const bool isBody = !unit.isValid() && unit.GetAnimationState() == Monster_Info::KILL && unit.isFinishAnimFrame();
        hd::Spr * s = addSprite( source, isBody ? hd::K_FLAT : hd::K_STAND, place, isBody ? hd::FX_FLAT : 0, uid );
        if ( s == nullptr ) {
            return;
        }

        s->fade = static_cast<uint8_t>( 255 - alpha );
        if ( unit.GetID() != Monster::PHOENIX && unit.GetID() != Monster::FIRE_ELEMENT ) {
            // The others are only painted in bright colours.
            s->fx &= static_cast<uint8_t>( ~hd::FX_GLOW );
            s->emit = 0;
        }
        if ( isBody ) {
            return;
        }

        s->creature_def = static_cast<uint32_t>( unit.GetMonsterSprite() ) + 1;
        s->group = static_cast<uint16_t>( unit.GetAnimationState() );
        s->frame = static_cast<uint16_t>( unit.GetFrame() );
        s->frame_count = static_cast<uint16_t>( Assets::getImageCount( unit.GetMonsterSprite() ) );

        // On the bridge over the moat.
        const Battle::Bridge * bridge = Battle::Arena::GetBridge();
        if ( bridge != nullptr && bridge->isDown() && !bridge->isDestroyed() && *place.x > 296 && *place.x < 400 && std::abs( place.foot - 273 ) < 26 ) {
            s->turn = 1 + std::max( 0.F, 3 - hd::land_height( battle->land->land[0], s->ax, s->ay ) );
        }

        if ( unit.isValid() && &unit != battle->current ) {
            const auto getMiddle = []( const int32_t index ) {
                const fheroes2::Rect & rect = Battle::Board::GetCell( index )->GetPos();
                return static_cast<float>( rect.x + rect.width / 2 );
            };
            hd::Body body;
            body.uid = uid;
            body.ax = getMiddle( unit.GetHeadIndex() );
            body.bx = unit.isWide() ? getMiddle( unit.GetTailIndex() ) : body.ax;
            body.y = static_cast<float>( cell.y + cell.height / 2 );
            battle->bodies.push_back( body );
        }
    }

    void addHero( const Source & source, Place & place, const fheroes2::Sprite * sprite )
    {
        if ( sprite == nullptr ) {
            return;
        }

        const bool isRight = battle->part.thing == hd2d::BattleThing::RIGHT_HERO;
        const bool isFlag = battle->part.id != 0;
        if ( !isFlag ) {
            battle->heroFeet[isRight ? 1 : 0] = static_cast<float>( place.top - sprite->y() );
        }
        place.foot = battle->heroFeet[isRight ? 1 : 0];
        place.x = static_cast<float>( place.isFlipped ? place.left + sprite->x() + sprite->width() : place.left - sprite->x() );
        hd::Spr * s = addSprite( source, hd::K_STAND, place, 0, uidHero + ( isRight ? 16 : 0 ) + ( isFlag ? 8 : 0 ) );
        if ( s != nullptr ) {
            s->type = isFlag ? 0 : 1;
        }
    }

    void addEffect( const Source & source, Place & place, const uint8_t alpha )
    {
        const fheroes2::Point middle( place.left + source.roi.width / 2, place.top + source.roi.height / 2 );
        const float bottom = static_cast<float>( place.top + source.roi.height );
        uint32_t uid = 0;

        switch ( battle->part.thing ) {
        case hd2d::BattleThing::ON_UNIT: {
            const uint32_t unit = battle->getUnitId( battle->part.id );
            for ( const hd::Spr & s : battle->sprites ) {
                if ( s.uid == unit ) {
                    place.foot = s.ay - static_cast<float>( battle->land->oy ) + 1;
                }
            }
            break;
        }
        case hd2d::BattleThing::MISSILE:
            place.foot = getFootOnWay( battle->part, static_cast<float>( middle.x ), static_cast<float>( middle.y ) );
            // A ray is a row of them.
            uid = uidMissile + static_cast<uint32_t>( std::count_if( battle->sprites.begin(), battle->sprites.end(), []( const hd::Spr & s ) { return s.uid >= uidMissile && s.uid < uidObject; } ) );
            break;
        case hd2d::BattleThing::ON_CELL: {
            const fheroes2::Rect & cell = Battle::Board::GetCell( static_cast<int32_t>( battle->part.id ) )->GetPos();
            place.foot = static_cast<float>( cell.y + cell.height / 2 + 6 );
            break;
        }
        case hd2d::BattleThing::UPRIGHT:
            place.foot = bottom;
            break;
        default:
            place.foot = getFootBelow( middle ).value_or( std::min( bottom - 10, static_cast<float>( hd::PAINT_H ) ) );
            break;
        }

        if ( place.foot <= 0 ) {
            place.foot = bottom;
        }
        if ( battle->part.thing == hd2d::BattleThing::ANYTHING || battle->part.thing == hd2d::BattleThing::ON_CELL ) {
            // The game draws it over all that it touches.
            for ( const hd::Spr & s : battle->sprites ) {
                const float left = s.x - static_cast<float>( battle->land->ox );
                const float lowest = s.y - static_cast<float>( battle->land->oy + s.oy );
                if ( ( s.fx & ( hd::FX_SOFT | hd::FX_FLAT ) ) == 0 && left < static_cast<float>( place.left + source.roi.width ) && left + s.w > static_cast<float>( place.left )
                     && lowest > static_cast<float>( place.top ) && lowest - s.h < bottom ) {
                    place.foot = std::max( place.foot, s.ay - static_cast<float>( battle->land->oy ) + 1 );
                }
            }
        }
        hd::Spr * s = addSprite( source, hd::K_SOFT, place, hd::FX_SOFT, uid );
        if ( s != nullptr ) {
            s->fade = static_cast<uint8_t>( 255 - alpha );
            if ( battle->part.thing == hd2d::BattleThing::UPRIGHT ) {
                // The storm's stones are only a few pixels large.
                s->scale = 1.8F;
            }
        }
    }
}

namespace hd2d
{
    static void noteDrawing( const fheroes2::Image & in, const int32_t inX, const int32_t inY, const int32_t outX, const int32_t outY, const int32_t width,
                             const int32_t height, const bool isFlipped, const uint8_t alpha, const uint8_t * palette )
    {
        if ( &in == recordedImage ) {
            // All of it gets darker.
            battle->light = { 0, 0, 0, 0.5F };
            return;
        }

        const BattleField & field = battle->field;
        const uint8_t cell = ( &in == field.reachable || &in == field.reachableInGrid ) ? cellReachable
                             : &in == field.marked                                      ? battle->markedCell
                             : &in == field.underMouse                                  ? cellUnderMouse
                                                                                        : 0;
        if ( cell != 0 ) {
            const int32_t index = Battle::Arena::GetBoard()->GetIndexAbsPosition( { outX + width / 2, outY + height / 2 } );
            if ( index >= 0 && index < static_cast<int32_t>( battle->cells.size() ) ) {
                battle->cells[index] |= cell;
            }
            return;
        }

        if ( battle->part.thing == BattleThing::NOTHING || battle->land == nullptr || alpha == 0 ) {
            return;
        }

        Source source{ in, { 0, inY, std::min( width, in.width() - inX ), std::min( height, in.height() - inY ) }, palette };
        source.roi.x = isFlipped ? in.width() - inX - source.roi.width : inX;
        if ( source.roi.width <= 0 || source.roi.height <= 0 || inX < 0 || inY < 0 ) {
            return;
        }

        Place place;
        place.left = outX;
        place.top = outY;
        place.isFlipped = isFlipped;
        const auto * sprite = dynamic_cast<const fheroes2::Sprite *>( &in );

        switch ( battle->part.thing ) {
        case BattleThing::UNIT:
            addUnit( source, place, sprite, alpha );
            break;
        case BattleThing::LEFT_HERO:
        case BattleThing::RIGHT_HERO:
            addHero( source, place, sprite );
            break;
        case BattleThing::OBJECT:
            place.foot = static_cast<float>( outY + source.roi.height - feetOffset );
            addSprite( source, hd::K_THING, place, 0, uidObject + battle->part.id );
            break;
        default:
            addEffect( source, place, alpha );
            break;
        }
        ++battle->drawn;
    }

    static void noteLine( const fheroes2::Point & start, const fheroes2::Point & end, const uint8_t color, const fheroes2::Rect & roi )
    {
        if ( !battle->hasLines ) {
            battle->lines.resize( hd::PAINT_W, hd::PAINT_H );
            battle->lines.reset();
            battle->hasLines = true;
        }
        fheroes2::DrawLine( battle->lines, start, end, color, roi );
    }

    BattlePart::BattlePart( const BattleThing thing, const uint32_t id )
    {
        if ( battle != nullptr ) {
            _previous = battle->part;
            battle->part = {};
            battle->part.thing = thing;
            battle->part.id = id;
            battle->drawn = 0;
        }
    }

    BattlePart::BattlePart( const BattleThing thing, const Battle::Unit & unit )
        : BattlePart( thing, unit.GetUID() )
    {
        if ( battle != nullptr ) {
            battle->part.unit = &unit;
        }
    }

    BattlePart::BattlePart( const fheroes2::Point & start, const fheroes2::Point & end )
        : BattlePart( BattleThing::MISSILE )
    {
        if ( battle != nullptr && battle->land != nullptr ) {
            State & part = battle->part;
            part.start = start;
            part.end = end;
            part.startFoot = getFootBelow( start ).value_or( static_cast<float>( start.y + 40 ) );
            part.endFoot = getFootBelow( end ).value_or( static_cast<float>( end.y + 40 ) );
        }
    }

    BattlePart::~BattlePart()
    {
        if ( battle != nullptr ) {
            takeLines();
            battle->part = _previous;
        }
    }

    bool isBattleOn()
    {
        return battle != nullptr && battle->isOn;
    }

    void startBattle( const BattleField & field )
    {
        battle = std::make_unique<BattleState>();
        battle->field = field;
        isBattleSwitched();
    }

    void endBattle()
    {
        recordedImage = nullptr;
        battle.reset();
        showMapAgain();
    }

    bool isBattleSwitched()
    {
        if ( battle == nullptr || battle->isOn == isWanted() ) {
            return false;
        }
        battle->isOn = !battle->isOn;
        recordDrawing = noteDrawing;
        recordLine = noteLine;
        recordedImage = battle->isOn ? battle->field.surface : nullptr;
        return true;
    }

    void startBattlePicture( const int coverIcn, const uint32_t bridgeFrame, const Battle::Unit * current, const Battle::Unit * marked )
    {
        if ( !isBattleOn() ) {
            return;
        }
        battle->coverIcn = coverIcn;
        battle->bridgeFrame = bridgeFrame;
        battle->current = current;
        battle->markedCell
            = ( current != nullptr && marked != nullptr && marked->GetCurrentColor() != current->GetCurrentColor() ) ? cellMarkedByEnemy : cellMarked;
        if ( battle->land == nullptr ) {
            makeLand();
        }

        battle->sprites.clear();
        battle->labels.clear();
        battle->bodies.clear();
        battle->cells.fill( 0 );
        battle->shake.fill( 0 );
        battle->light.fill( 0 );
        if ( battle->field.isUnderwater ) {
            battle->light = { 0.45F, 0.95F, 1.45F, 0.34F };
        }
        battle->wave = -1;
    }

    bool showBattle()
    {
        if ( !isBattleOn() ) {
            return false;
        }

        fheroes2::Display & display = fheroes2::Display::instance();
        fheroes2::Fill( display, 0, 0, display.width(), display.height(), keyColor );
        takeLines();
        publish();
        return true;
    }

    fheroes2::Point getBattleFieldPoint( const fheroes2::Point & point )
    {
        const fheroes2::Display & display = fheroes2::Display::instance();
        float x = 0;
        float y = 0;
        if ( !hd::battle_pick( ( static_cast<float>( point.x ) + 0.5F ) / static_cast<float>( display.width() ),
                               ( static_cast<float>( point.y ) + 0.5F ) / static_cast<float>( display.height() ), battle->bodies, x, y ) ) {
            return { -1, -1 };
        }
        return { static_cast<int32_t>( x ), static_cast<int32_t>( y ) };
    }

    bool addBattleLabel( const Battle::Unit & unit, const int indicator )
    {
        if ( !isBattleOn() ) {
            return false;
        }
        if ( battle->land == nullptr ) {
            return true;
        }

        const fheroes2::Rect & cell = unit.GetRectPosition();
        const bool isReflected = unit.isReflect();
        const int32_t next = Battle::Board::GetIndexDirection( unit.GetHeadIndex(), isReflected ? Battle::CellDirection::LEFT : Battle::CellDirection::RIGHT );
        const bool isFree = Battle::Board::isValidIndex( next ) && next / Battle::Board::widthInCells == unit.GetHeadIndex() / Battle::Board::widthInCells
                            && Battle::Board::GetCell( next )->GetUnit() == nullptr;
        // Before it, if there is room.
        const int32_t offset = isFree ? std::max( unit.animation.getTroopCountOffset( isReflected ), 0 ) + 4 : -12;

        hd::Label label;
        label.x = static_cast<float>( battle->land->ox + ( isReflected ? cell.x - offset : cell.x + cell.width + offset ) );
        label.y = static_cast<float>( battle->land->oy + cell.y + cell.height - feetOffset + 1 );
        label.n = static_cast<int>( unit.GetCount() );
        label.hp = std::clamp( static_cast<float>( unit.GetHitPointsLeft() ) / static_cast<float>( std::max( unit.GetMonster().GetHitPoints(), 1U ) ), 0.F, 1.F );
        switch ( indicator ) {
        case 12:
            label.col = 0x2C8A2C;
            break;
        case 13:
            label.col = 0x209098;
            break;
        case 14:
            label.col = 0x2C2CB0;
            break;
        default:
            label.col = 0x9A2F5A;
            break;
        }
        battle->labels.push_back( label );
        return true;
    }

    bool placeBattleWindow( const fheroes2::Rect & unit, fheroes2::Rect & window )
    {
        if ( !isBattleOn() || battle->land == nullptr ) {
            return false;
        }

        const fheroes2::Display & display = fheroes2::Display::instance();
        const auto project = [&unit, &display]( const int32_t x ) {
            float u = 0;
            float v = 0;
            float distance = 0;
            hd::camera_project( hd::hd_camera(), static_cast<float>( battle->land->ox + x ), static_cast<float>( battle->land->oy + unit.y + unit.height - feetOffset ), 50,
                                u, v, distance );
            return fheroes2::Point( static_cast<int32_t>( u * static_cast<float>( display.width() ) ), static_cast<int32_t>( v * static_cast<float>( display.height() ) ) );
        };
        const fheroes2::Point right = project( unit.x + unit.width );
        window.x = right.x + 8;
        window.y = std::clamp( right.y - window.height / 2, 0, display.height() - window.height );
        if ( window.x + window.width > display.width() ) {
            window.x = project( unit.x ).x - 8 - window.width;
        }
        return true;
    }

    void shakeBattle( const int32_t x, const int32_t y )
    {
        if ( isBattleOn() ) {
            battle->shake = { static_cast<float>( x ), static_cast<float>( y ) };
        }
    }

    void colorBattle( const int32_t red, const int32_t green, const int32_t blue, const int32_t strength )
    {
        if ( isBattleOn() ) {
            battle->light = { static_cast<float>( red ) / 255, static_cast<float>( green ) / 255, static_cast<float>( blue ) / 255, static_cast<float>( strength ) / 255 };
        }
    }

    void waveBattle( const int32_t x )
    {
        if ( isBattleOn() ) {
            battle->wave = static_cast<float>( x );
        }
    }

}

#endif
