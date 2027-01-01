#ifdef HD2D

#include "hd2d_map.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "color.h"
#include "game.h"
#include "game_assets.h"
#include "game_interface.h"
#include "ground.h"
#include "hd2d_api.h"
#include "hd2d_pictures.h"
#include "heroes.h"
#include "icn.h"
#include "image.h"
#include "interface_gamearea.h"
#include "localevent.h"
#include "map_object_info.h"
#include "maps.h"
#include "maps_tiles.h"
#include "maps_tiles_helper.h"
#include "maps_tiles_render.h"
#include "monster.h"
#include "monster_anim.h"
#include "mp2.h"
#include "players.h"
#include "route.h"
#include "screen.h"
#include "settings.h"
#include "skill.h"
#include "spell.h"
#include "til.h"
#include "ui_button.h"
#include "ui_object_rendering.h"
#include "world.h"

#include "config.h"
#include "host.h"

namespace
{
    constexpr int32_t tileSize = fheroes2::tileWidthPx;

    std::shared_ptr<const hd::World> shownWorld;

    // In tiles, see SpellArea. Empty: there is none.
    fheroes2::Rect spellArea;

    // The kinds of things that the renderer knows by a number.
    constexpr uint16_t typeHero = 0x22;
    constexpr uint16_t typeMonster = 54;
    constexpr uint16_t typeBoat = 8;
    constexpr uint16_t typeReef = 147;
    constexpr uint16_t typeOther = 1000;

    // ---------------------------------------------------------------- the ground

    uint16_t getGroundKind( const Maps::Tile & tile )
    {
        switch ( tile.GetGround() ) {
        case Maps::Ground::WATER:
            return hd::T_WATER;
        case Maps::Ground::GRASS:
            return hd::T_GRASS;
        case Maps::Ground::SNOW:
            return hd::T_SNOW;
        case Maps::Ground::SWAMP:
            return hd::T_SWAMP;
        case Maps::Ground::LAVA:
            return hd::T_LAVA;
        case Maps::Ground::DESERT:
        case Maps::Ground::BEACH:
            return hd::T_SAND;
        case Maps::Ground::WASTELAND:
            return hd::T_WASTE;
        default:
            break;
        }
        return hd::T_DIRT;
    }

    const fheroes2::Sprite * getPartImage( const Maps::ObjectPart & part )
    {
        if ( part.icnType == MP2::OBJ_ICN_TYPE_UNKNOWN || part.icnIndex == 255 ) {
            return nullptr;
        }

        const int icn = MP2::getIcnIdFromObjectIcnType( part.icnType );
        switch ( icn ) {
        case ICN::UNKNOWN:
        case ICN::BOAT32:
        case ICN::MINIHERO:
        case ICN::MONS32:
            // These are drawn whole, not by tiles.
            return nullptr;
        default:
            break;
        }

        return &Assets::getImage( icn, part.icnIndex );
    }

    uint32_t getPartKey( const Maps::ObjectPart & part )
    {
        return static_cast<uint32_t>( part.icnType ) << 8 | part.icnIndex;
    }

    MP2::MapObjectType getPartType( const Maps::ObjectPart & part )
    {
        return Maps::getObjectTypeByIcn( part.icnType, part.icnIndex );
    }

    struct PartContent
    {
        // Pixels that are neither see-through nor a shadow, and those of them that are liquid.
        int32_t solid{ 0 };
        int32_t liquid{ 0 };
    };

    const PartContent & getPartContent( const Maps::ObjectPart & part )
    {
        static std::unordered_map<uint32_t, PartContent> known;
        const auto [it, isNew] = known.try_emplace( getPartKey( part ) );
        if ( isNew ) {
            if ( const fheroes2::Sprite * image = getPartImage( part ); image != nullptr && !image->empty() ) {
                for ( int32_t i = 0; i < image->width() * image->height(); ++i ) {
                    if ( image->singleLayer() || image->transform()[i] == 0 ) {
                        ++it->second.solid;
                        it->second.liquid += ( hd2d::liquidOf( image->image()[i] ) != hd::LIQ_NONE );
                    }
                }
            }
        }
        return it->second;
    }

    // What of an object lies in the ground: lakes, craters, cracks, the yard of a castle. The ground is drawn with it.
    bool isGroundPart( const Maps::ObjectPart & part, const std::unordered_set<uint32_t> & lakes )
    {
        switch ( part.layerType ) {
        case Maps::TERRAIN_LAYER:
            return true;
        case Maps::SHADOW_LAYER:
            return getPartContent( part ).solid > 0;
        default:
            break;
        }
        return lakes.count( part._uid ) > 0;
    }

    bool isLakePart( const Maps::ObjectPart & part )
    {
        if ( part._uid == 0 ) {
            return false;
        }

        switch ( getPartType( part ) ) {
        case MP2::OBJ_WATER_LAKE:
        case MP2::OBJ_LAVAPOOL:
        case MP2::OBJ_FROZEN_LAKE:
        case MP2::OBJ_SWAMPY_LAKE:
        case MP2::OBJ_TAR_PIT:
        case MP2::OBJ_ABYSS:
        case MP2::OBJ_CRATER:
        case MP2::OBJ_WATERING_HOLE:
        case MP2::OBJ_NON_ACTION_WATERING_HOLE:
        case MP2::OBJ_TROLL_BRIDGE:
        case MP2::OBJ_NON_ACTION_TROLL_BRIDGE:
            return true;
        case MP2::OBJ_NOTHING_SPECIAL:
            return getPartContent( part ).liquid > 40;
        default:
            break;
        }
        return false;
    }

    template <typename Function>
    void forEachGroundPart( const Maps::Tile & tile, const Function & function )
    {
        const auto & main = tile.getMainObjectPart();
        for ( const auto & part : tile.getGroundObjectParts() ) {
            if ( part.icnType != MP2::OBJ_ICN_TYPE_FLAG32 ) {
                function( part );
            }
        }
        if ( main.icnType != MP2::OBJ_ICN_TYPE_UNKNOWN ) {
            function( main );
        }
        for ( const auto & part : tile.getGroundObjectParts() ) {
            if ( part.icnType == MP2::OBJ_ICN_TYPE_FLAG32 ) {
                function( part );
            }
        }
    }

    struct Ground
    {
        std::shared_ptr<const hd::MapData> data;
        std::unordered_set<uint32_t> lakes;
        uint64_t hash{ 0 };
        double checked{ -1 };
        int32_t width{ 0 };
        int32_t height{ 0 };
    };

    class GroundBuilder
    {
    public:
        explicit GroundBuilder( hd::MapData & map )
            : _map( map )
        {
            // Do nothing.
        }

        // The number of a picture of 32 x 32 pixels, from what lies above each other. 0: it's empty.
        uint16_t add( const uint64_t key, const fheroes2::Image * base, const std::vector<const Maps::ObjectPart *> & parts )
        {
            const auto [it, isNew] = _known.try_emplace( key, static_cast<uint16_t>( 0 ) );
            if ( !isNew || _map.n >= 0x3ffe ) {
                return it->second;
            }

            std::vector<uint32_t> pixels( static_cast<size_t>( tileSize ) * tileSize, 0 );
            const auto put = [&pixels]( const fheroes2::Image & image, const int32_t offsetX, const int32_t offsetY, const bool isIce ) {
                for ( int32_t y = std::max( 0, -offsetY ); y < std::min( image.height(), tileSize - offsetY ); ++y ) {
                    for ( int32_t x = std::max( 0, -offsetX ); x < std::min( image.width(), tileSize - offsetX ); ++x ) {
                        const size_t from = static_cast<size_t>( y ) * image.width() + x;
                        if ( !image.singleLayer() && image.transform()[from] != 0 ) {
                            continue;
                        }
                        const uint8_t index = image.image()[from];
                        const uint32_t liquid = ( isIce && index >= 152 && index <= 160 ) ? static_cast<uint32_t>( hd::LIQ_ICE ) : hd2d::liquidOf( index );
                        pixels[static_cast<size_t>( y + offsetY ) * tileSize + x + offsetX] = ( hd2d::colorOf( index, 0 ) & 0xffffff ) | liquid << 24;
                    }
                }
            };

            if ( base != nullptr ) {
                put( *base, 0, 0, false );
            }
            for ( const Maps::ObjectPart * part : parts ) {
                if ( const fheroes2::Sprite * image = getPartImage( *part ); image != nullptr && !image->empty() ) {
                    put( *image, image->x(), image->y(), getPartType( *part ) == MP2::OBJ_FROZEN_LAKE );
                }
            }

            if ( std::all_of( pixels.begin(), pixels.end(), []( const uint32_t pixel ) { return pixel == 0; } ) ) {
                return 0;
            }

            // 14 bits are the picture's number, the other two turn it over. No map known has a quarter of that.
            if ( _map.n == 0x3fff ) {
                return 1;
            }

            _map.px.insert( _map.px.end(), pixels.begin(), pixels.end() );
            it->second = static_cast<uint16_t>( ++_map.n );
            return it->second;
        }

    private:
        hd::MapData & _map;
        std::unordered_map<uint64_t, uint16_t> _known;
    };

    void buildGround( Ground & ground )
    {
        static uint32_t id = 0;
        const double begin = hd::now();

        auto map = std::make_shared<hd::MapData>();
        map->id = ++id;
        map->w = world.w();
        map->h = world.h();
        map->cell.resize( static_cast<size_t>( map->w ) * map->h * 4 );

        ground.lakes.clear();
        for ( int32_t i = 0; i < map->w * map->h; ++i ) {
            forEachGroundPart( world.getTile( i ), [&ground]( const Maps::ObjectPart & part ) {
                if ( isLakePart( part ) ) {
                    ground.lakes.insert( part._uid );
                }
            } );
        }

        GroundBuilder builder( *map );
        std::vector<const Maps::ObjectPart *> onLand;
        std::vector<const Maps::ObjectPart *> streams;
        std::vector<const Maps::ObjectPart *> roads;
        for ( int32_t i = 0; i < map->w * map->h; ++i ) {
            const Maps::Tile & tile = world.getTile( i );
            uint16_t * cell = &map->cell[static_cast<size_t>( i ) * 4];
            onLand.clear();
            streams.clear();
            roads.clear();

            uint64_t landKey = 1;
            uint64_t streamKey = 2;
            uint64_t roadKey = 3;
            for ( const Maps::ObjectLayerType layer : { Maps::TERRAIN_LAYER, Maps::BACKGROUND_LAYER, Maps::SHADOW_LAYER, Maps::OBJECT_LAYER } ) {
                forEachGroundPart( tile, [&]( const Maps::ObjectPart & part ) {
                    if ( part.layerType != layer || !isGroundPart( part, ground.lakes ) ) {
                        return;
                    }
                    if ( part._uid != 0 && ground.lakes.count( part._uid ) > 0 ) {
                        // Water is a layer of its own, that rivers are in.
                        streams.push_back( &part );
                        streamKey = hd2d::mix( streamKey, getPartKey( part ) );
                        return;
                    }
                    if ( part.icnType == MP2::OBJ_ICN_TYPE_ROAD ) {
                        roads.push_back( &part );
                        roadKey = hd2d::mix( roadKey, getPartKey( part ) );
                    }
                    else if ( part.icnType == MP2::OBJ_ICN_TYPE_STREAM ) {
                        streams.push_back( &part );
                        streamKey = hd2d::mix( streamKey, getPartKey( part ) );
                    }
                    else {
                        onLand.push_back( &part );
                        landKey = hd2d::mix( landKey, getPartKey( part ) );
                    }
                } );
            }
            for ( const Maps::ObjectPart & part : tile.getTopObjectParts() ) {
                if ( ground.lakes.count( part._uid ) > 0 ) {
                    streams.push_back( &part );
                    streamKey = hd2d::mix( streamKey, getPartKey( part ) );
                }
            }

            const uint32_t flags = tile.getTerrainFlags() & 0x3;
            const uint32_t imageIndex = tile.getTerrainImageIndex();
            if ( onLand.empty() ) {
                cell[0] = builder.add( hd2d::mix( landKey, imageIndex ), &Assets::getTileImage( TIL::GROUND32, imageIndex, 0 ), {} );
                if ( cell[0] != 0 ) {
                    cell[0] |= static_cast<uint16_t>( ( flags & 2 ) << 13 | ( flags & 1 ) << 15 );
                }
            }
            else {
                cell[0] = builder.add( hd2d::mix( landKey, imageIndex << 2 | flags ), &Assets::getTileImage( TIL::GROUND32, imageIndex, flags ), onLand );
            }
            if ( !streams.empty() ) {
                cell[1] = builder.add( streamKey, nullptr, streams );
            }
            if ( !roads.empty() ) {
                cell[2] = builder.add( roadKey, nullptr, roads );
            }
            cell[3] = getGroundKind( tile );
        }

        hd::make_land( *map, 0 );
        hd::logf( "map: %d x %d, %d pictures of the ground, %.0f ms", map->w, map->h, map->n, ( hd::now() - begin ) * 1000 );
        ground.data = std::move( map );
    }

    const Ground & getGround()
    {
        static Ground ground;

        const double now = hd::now();
        if ( ground.data && ground.width == world.w() && ground.height == world.h() && now >= ground.checked && now - ground.checked < 1 ) {
            return ground;
        }

        // Another game, or something was dug up.
        uint64_t hash = hd2d::mix( world.w(), world.h() );
        for ( int32_t i = 0; i < world.w() * world.h(); ++i ) {
            const Maps::Tile & tile = world.getTile( i );
            hash = hd2d::mix( hash, static_cast<uint64_t>( tile.getTerrainImageIndex() ) << 2 | ( tile.getTerrainFlags() & 0x3 ) );
            forEachGroundPart( tile, [&hash]( const Maps::ObjectPart & part ) {
                if ( part.layerType != Maps::OBJECT_LAYER && getPartContent( part ).solid > 0 ) {
                    hash = hd2d::mix( hash, getPartKey( part ) );
                }
            } );
        }

        if ( !ground.data || hash != ground.hash ) {
            buildGround( ground );
            ground.hash = hash;
            ground.width = world.w();
            ground.height = world.h();
        }
        ground.checked = now;
        return ground;
    }

    // ---------------------------------------------------------------- what stands on it

    // Fires, portals, wells: they shine.
    bool isGlowing( const int type )
    {
        switch ( type ) {
        case MP2::OBJ_NON_ACTION_DAEMON_CAVE:
        case MP2::OBJ_NON_ACTION_FAERIE_RING:
        case MP2::OBJ_NON_ACTION_CAMPFIRE:
        case MP2::OBJ_NON_ACTION_GENIE_LAMP:
        case MP2::OBJ_NON_ACTION_STONE_LITHS:
        case MP2::OBJ_NON_ACTION_MAGIC_WELL:
        case MP2::OBJ_NON_ACTION_MAGIC_GARDEN:
        case MP2::OBJ_VOLCANO:
        case MP2::OBJ_NON_ACTION_BARRIER:
        case MP2::OBJ_NON_ACTION_FIRE_ALTAR:
        case MP2::OBJ_NON_ACTION_AIR_ALTAR:
        case MP2::OBJ_NON_ACTION_EARTH_ALTAR:
        case MP2::OBJ_NON_ACTION_WATER_ALTAR:
            return true;
        default:
            break;
        }
        return false;
    }

    // The middle of a volcano's crater or of a windmill's sails, seen from the upper left corner of its main tile, and which of the renderer's columns of
    // smoke rises there (0: none).
    struct Landmark
    {
        MP2::ObjectIcnType icn;
        uint8_t index;
        uint8_t vent;
        fheroes2::Point middle;
    };

    constexpr std::array<Landmark, 7> landmarks{ { { MP2::OBJ_ICN_TYPE_OBJNLAV3, 245, 1, { 20, -35 } },
                                                   { MP2::OBJ_ICN_TYPE_OBJNLAV2, 31, 2, { 19, -18 } },
                                                   { MP2::OBJ_ICN_TYPE_OBJNLAV2, 80, 3, { 5, -15 } },
                                                   { MP2::OBJ_ICN_TYPE_OBJNLAVA, 76, 4, { 28, -4 } },
                                                   { MP2::OBJ_ICN_TYPE_OBJNGRA2, 55, 0, { 26, -15 } },
                                                   { MP2::OBJ_ICN_TYPE_OBJNSNOW, 128, 0, { 26, -15 } },
                                                   { MP2::OBJ_ICN_TYPE_OBJNDIRT, 185, 0, { 26, -15 } } } };

    // Someone lives there: windows that are lit after dark.
    bool isInhabited( const int type )
    {
        static const std::set<int> types{ MP2::OBJ_NON_ACTION_ALCHEMIST_LAB,    MP2::OBJ_NON_ACTION_GAZEBO,
                                          MP2::OBJ_NON_ACTION_ARCHER_HOUSE,     MP2::OBJ_NON_ACTION_GOBLIN_HUT,
                                          MP2::OBJ_NON_ACTION_DWARF_COTTAGE,    MP2::OBJ_NON_ACTION_PEASANT_HUT,
                                          MP2::OBJ_NON_ACTION_STABLES,          MP2::OBJ_NON_ACTION_ALCHEMIST_TOWER,
                                          MP2::OBJ_NON_ACTION_DRAGON_CITY,      MP2::OBJ_NON_ACTION_LIGHTHOUSE,
                                          MP2::OBJ_NON_ACTION_WATER_WHEEL,      MP2::OBJ_NON_ACTION_MINE,
                                          MP2::OBJ_NON_ACTION_SAWMILL,          MP2::OBJ_NON_ACTION_ORACLE,
                                          MP2::OBJ_NON_ACTION_SHRINE_FIRST_CIRCLE, MP2::OBJ_NON_ACTION_DESERT_TENT,
                                          MP2::OBJ_NON_ACTION_CASTLE,           MP2::OBJ_NON_ACTION_WAGON_CAMP,
                                          MP2::OBJ_NON_ACTION_HUT_OF_MAGI,      MP2::OBJ_NON_ACTION_WINDMILL,
                                          MP2::OBJ_NON_ACTION_RANDOM_TOWN,      MP2::OBJ_NON_ACTION_RANDOM_CASTLE,
                                          MP2::OBJ_NON_ACTION_WATCH_TOWER,      MP2::OBJ_NON_ACTION_TREE_HOUSE,
                                          MP2::OBJ_NON_ACTION_TREE_CITY,        MP2::OBJ_NON_ACTION_FORT,
                                          MP2::OBJ_NON_ACTION_TRADING_POST,     MP2::OBJ_NON_ACTION_WITCH_DOCTORS_HUT,
                                          MP2::OBJ_NON_ACTION_TEMPLE,           MP2::OBJ_NON_ACTION_HILL_FORT,
                                          MP2::OBJ_NON_ACTION_HALFLING_HOLE,    MP2::OBJ_NON_ACTION_MERCENARY_CAMP,
                                          MP2::OBJ_NON_ACTION_SHRINE_SECOND_CIRCLE, MP2::OBJ_NON_ACTION_SHRINE_THIRD_CIRCLE,
                                          MP2::OBJ_NON_ACTION_CITY_OF_DEAD,     MP2::OBJ_NON_ACTION_WITCHS_HUT,
                                          MP2::OBJ_NON_ACTION_XANADU,           MP2::OBJ_NON_ACTION_MAGELLANS_MAPS,
                                          MP2::OBJ_NON_ACTION_OBSERVATION_TOWER, MP2::OBJ_NON_ACTION_FREEMANS_FOUNDRY,
                                          MP2::OBJ_NON_ACTION_ARENA,            MP2::OBJ_NON_ACTION_TRAVELLER_TENT,
                                          MP2::OBJ_NON_ACTION_EXPANSION_DWELLING, MP2::OBJ_NON_ACTION_EXPANSION_OBJECT,
                                          MP2::OBJ_NON_ACTION_JAIL };
        return types.count( type ) > 0;
    }

    struct PlacedPart
    {
        const Maps::ObjectPart * part;
        fheroes2::Point tile;
        uint32_t frame;
        uint32_t frameCount;
        bool isTop;
    };

    // All parts of one object.
    struct Object
    {
        std::vector<PlacedPart> parts;
        int type{ 0 };
        bool isAction{ false };
    };

    // What is drawn first: what lies flat, then from north to south.
    struct Order
    {
        bool isFlat;
        int32_t y;
        int32_t late;
        int32_t x;
        size_t index;

        bool operator<( const Order & other ) const
        {
            return std::tie( other.isFlat, y, late, x, index ) < std::tie( isFlat, other.y, other.late, other.x, other.index );
        }
    };

    class Gatherer
    {
    public:
        Gatherer( const Interface::GameArea & area, hd::World & scene, const Ground & ground, const int flags )
            : _area( area )
            , _scene( scene )
            , _ground( ground )
            , _flags( flags )
        {
            // Do nothing.
        }

        void gather()
        {
            // An object that is in sight can have parts farther away.
            const int32_t margin = 8;
            const int32_t minX = std::max( _scene.wx - margin, 0 );
            const int32_t minY = std::max( _scene.wy - margin, 0 );
            const int32_t maxX = std::min( _scene.wx + _scene.wn + margin, world.w() );
            const int32_t maxY = std::min( _scene.wy + _scene.wm + margin, world.h() );

            for ( int32_t y = minY; y < maxY; ++y ) {
                for ( int32_t x = minX; x < maxX; ++x ) {
                    const Maps::Tile & tile = world.getTile( x, y );
                    forEachGroundPart( tile, [this, &tile, x, y]( const Maps::ObjectPart & part ) { _addPart( tile, part, { x, y }, false ); } );
                    for ( const auto & part : tile.getTopObjectParts() ) {
                        _addPart( tile, part, { x, y }, true );
                    }
                }
            }
            for ( const uint64_t id : _ids ) {
                _addObject( id, _objects[id] );
            }

            for ( int32_t y = minY; y < maxY; ++y ) {
                for ( int32_t x = minX; x < maxX; ++x ) {
                    _addUnits( world.getTile( x, y ), { x, y } );
                }
            }

            std::sort( _order.begin(), _order.end() );
            _scene.spr.reserve( _sprites.size() + 64 );
            for ( const Order & order : _order ) {
                _scene.spr.push_back( _sprites[order.index] );
                ++( order.isFlat ? _scene.flats : _scene.stands );
            }

            _addRoute();
        }

    private:
        const Interface::GameArea & _area;
        hd::World & _scene;
        const Ground & _ground;
        const int _flags;

        std::unordered_map<uint64_t, Object> _objects;
        std::vector<uint64_t> _ids;
        std::vector<hd::Spr> _sprites;
        std::vector<Order> _order;

        bool _isExplored( const hd::Img & image, const float left, const float below ) const
        {
            const auto toTile = []( const float v ) { return static_cast<int32_t>( std::floor( v / tileSize ) ); };
            for ( int32_t y = toTile( below - image.oy - image.h ); y <= toTile( below - image.oy - 1 ); ++y ) {
                for ( int32_t x = toTile( left + image.ox ); x <= toTile( left + image.ox + image.w - 1 ); ++x ) {
                    if ( x >= 0 && y >= 0 && x < world.w() && y < world.h() && _scene.fog[static_cast<size_t>( y ) * world.w() + x] == 0 ) {
                        return true;
                    }
                }
            }
            return false;
        }

        hd::Spr * _put( const hd2d::Picture & picture, const int shape, const float left, const float below, const int fx, const uint16_t type, const uint32_t uid,
                        const uint8_t alpha, Order order )
        {
            if ( picture.img.w == 0 || alpha == 0 || !_isExplored( picture.img, left, below ) ) {
                return nullptr;
            }

            hd::Spr sprite = hd2d::makeSprite( picture, left, below, fx );
            sprite.shape = static_cast<uint16_t>( shape );
            sprite.type = type;
            sprite.uid = uid;
            sprite.ay = below - hd::g_shapes[shape].foot;
            sprite.fade = static_cast<uint8_t>( 255 - alpha );
            order.index = _sprites.size();
            _order.push_back( order );
            _sprites.push_back( sprite );
            return &_sprites.back();
        }

        static void _animate( hd::Spr * sprite, const uint64_t kind, const uint32_t frame, const uint32_t frameCount )
        {
            if ( sprite == nullptr || frameCount < 2 ) {
                return;
            }
            sprite->creature_def = static_cast<uint32_t>( kind ) | 1;
            sprite->group = 0;
            sprite->frame = static_cast<uint16_t>( frame );
            sprite->frame_count = static_cast<uint16_t>( frameCount );
            sprite->adventure = true;
        }

        void _addPart( const Maps::Tile & tile, const Maps::ObjectPart & part, const fheroes2::Point & position, const bool isTop )
        {
            const fheroes2::Sprite * image = getPartImage( part );
            if ( image == nullptr || image->empty() || isGroundPart( part, _ground.lakes ) ) {
                return;
            }

            const Maps::ObjectPartInfo * info = Maps::getObjectPartByIcn( part.icnType, part.icnIndex );
            const uint32_t frameCount = ( info != nullptr ) ? info->animationFrames : 0;
            if ( frameCount == 0 && getPartContent( part ).solid == 0 ) {
                // Only a shadow.
                return;
            }

            uint32_t frame = 0;
            if ( frameCount > 0 ) {
                frame = Game::getAdventureMapAnimationIndex() % frameCount + 1;
                if ( info->objectType == MP2::OBJ_MAGIC_GARDEN && !isTop && &part == &tile.getMainObjectPart() && tile.metadata()[1] == 0 ) {
                    frame = frameCount + 1;
                }
            }

            const uint64_t id = ( part._uid != 0 ) ? part._uid : ( 1ULL << 40 | static_cast<uint32_t>( tile.GetIndex() ) );
            const auto [it, isNew] = _objects.try_emplace( id );
            if ( isNew ) {
                _ids.push_back( id );
            }
            Object & object = it->second;
            object.parts.push_back( { &part, position, frame, frameCount, isTop } );

            const int type = getPartType( part );
            if ( type != MP2::OBJ_NONE && ( object.type == 0 || ( type >= MP2::OBJ_ACTION_OBJECT_TYPE && !object.isAction ) ) ) {
                object.type = type % MP2::OBJ_ACTION_OBJECT_TYPE;
                object.isAction = object.isAction || type >= MP2::OBJ_ACTION_OBJECT_TYPE;
            }
        }

        void _addObject( const uint64_t id, const Object & object )
        {
            // The tiles that it takes, and how far its pictures reach beyond them.
            fheroes2::Point first{ INT32_MAX, INT32_MAX };
            fheroes2::Point last{ INT32_MIN, INT32_MIN };
            int32_t lowest = INT32_MIN;
            uint32_t frame = 0;
            uint32_t frameCount = 0;
            for ( const PlacedPart & part : object.parts ) {
                const fheroes2::Sprite * image = getPartImage( *part.part );
                first.x = std::min( first.x, part.tile.x + ( image->x() < 0 ? -1 : 0 ) );
                first.y = std::min( first.y, part.tile.y + ( image->y() < 0 ? -1 : 0 ) );
                last.x = std::max( last.x, part.tile.x + ( image->x() + image->width() > tileSize ? 1 : 0 ) );
                last.y = std::max( last.y, part.tile.y );
                if ( !part.isTop ) {
                    lowest = std::max( lowest, part.tile.y );
                }
                if ( part.frameCount > frameCount ) {
                    frameCount = part.frameCount;
                    frame = part.frame - 1;
                }
            }
            if ( lowest == INT32_MIN ) {
                lowest = last.y;
            }
            if ( ( last.x + 1 ) < _scene.wx || first.x > _scene.wx + _scene.wn || ( last.y + 1 ) < _scene.wy || first.y > _scene.wy + _scene.wm ) {
                return;
            }
            if ( last.x - first.x > 30 || last.y - first.y > 30 ) {
                // A map with the same number for different things.
                return;
            }

            const Landmark * landmark = nullptr;
            fheroes2::Point middle;
            for ( const PlacedPart & part : object.parts ) {
                for ( const Landmark & known : landmarks ) {
                    if ( !part.isTop && known.icn == part.part->icnType && known.index == part.part->icnIndex ) {
                        landmark = &known;
                        middle = { ( part.tile.x - first.x ) * tileSize + known.middle.x, ( last.y + 1 - part.tile.y ) * tileSize - known.middle.y };
                    }
                }
            }
            // A volcano's painted smoke makes room for the renderer's.
            const bool isVent = ( landmark != nullptr && landmark->vent > 0 && hd::cfg.volcano > 0 );

            // Rocks and wrecks are painted together with the water around them.
            const auto isAtSea = []( const Maps::ObjectPart & part ) {
                return part.icnType == MP2::OBJ_ICN_TYPE_OBJNWATR || part.icnType == MP2::OBJ_ICN_TYPE_OBJNWAT2;
            };

            if ( object.type == MP2::OBJ_WHIRLPOOL % MP2::OBJ_ACTION_OBJECT_TYPE ) {
                // The sea itself turns there. It takes 3 x 2 tiles.
                _scene.whirls.push_back( { static_cast<float>( first.x + last.x + 1 ) * tileSize / 2, static_cast<float>( first.y + last.y + 1 ) * tileSize / 2 } );
                return;
            }

            const fheroes2::Size canvas{ ( last.x - first.x + 1 ) * tileSize, ( last.y - first.y + 1 ) * tileSize };
            std::vector<hd2d::Layer> layers;
            std::vector<std::pair<int, int>> stands( static_cast<size_t>( last.x - first.x ) + 1, { 1, 0 } );
            uint64_t bodyKey = hd2d::mix( canvas.width, canvas.height );
            uint64_t key = bodyKey;
            // As the game draws them: the lower ones first, then the tops.
            for ( const bool isTop : { false, true } ) {
                for ( const PlacedPart & part : object.parts ) {
                    if ( part.isTop != isTop || ( isVent && part.frame > 0 && getPartContent( *part.part ).solid == 0 ) ) {
                        continue;
                    }

                    const fheroes2::Point offset{ ( part.tile.x - first.x ) * tileSize, ( part.tile.y - first.y ) * tileSize };
                    const int icn = MP2::getIcnIdFromObjectIcnType( part.part->icnType );
                    const fheroes2::Sprite & image = Assets::getImage( icn, part.part->icnIndex );
                    layers.push_back( { &image, { offset.x + image.x(), offset.y + image.y() }, false, isAtSea( *part.part ) } );
                    if ( part.frame > 0 && !isVent ) {
                        const fheroes2::Sprite & moving = Assets::getImage( icn, part.part->icnIndex + part.frame );
                        layers.push_back( { &moving, { offset.x + moving.x(), offset.y + moving.y() }, false, isAtSea( *part.part ) } );
                    }

                    const uint64_t place = static_cast<uint64_t>( offset.x / tileSize ) << 32 | static_cast<uint64_t>( offset.y / tileSize ) << 24 | getPartKey( *part.part );
                    key = hd2d::mix( key, place );
                    key = hd2d::mix( key, part.frame );
                    if ( icn == ICN::FLAG32 ) {
                        continue;
                    }
                    bodyKey = hd2d::mix( bodyKey, place );
                    if ( !isTop ) {
                        auto & column = stands[part.tile.x - first.x];
                        const int row = last.y - part.tile.y;
                        column = ( column.first > column.second ) ? std::make_pair( row, row )
                                                                  : std::make_pair( std::min( column.first, row ), std::max( column.second, row ) );
                    }
                }
            }

            const hd2d::Picture & picture = hd2d::getPicture( key, layers, canvas );
            const int shape = hd2d::getShape( bodyKey, picture, false, stands );
            const int fx = ( isGlowing( object.type ) ? hd::FX_GLOW : 0 ) | ( isInhabited( object.type ) ? hd::FX_LAMP : 0 );
            const uint16_t type = ( object.type == MP2::OBJ_REEFS ) ? typeReef : static_cast<uint16_t>( typeOther + object.type );
            const uint8_t alpha = ( id >> 40 == 0 ) ? _area.getObjectAlphaValue( static_cast<uint32_t>( id ) ) : static_cast<uint8_t>( 255 );

            hd::Spr * sprite
                = _put( picture, shape, static_cast<float>( first.x * tileSize ), static_cast<float>( ( last.y + 1 ) * tileSize ), fx, type,
                        0x40000000U | ( static_cast<uint32_t>( hd2d::mix( 5, id ) ) & 0x3ffffffeU ), alpha, { false, lowest, object.isAction ? 1 : 0, first.x, 0 } );
            if ( sprite != nullptr && landmark != nullptr ) {
                sprite->mx = static_cast<float>( middle.x ) + 0.5F;
                sprite->my = static_cast<float>( middle.y ) - 0.5F;
                sprite->vent = isVent ? landmark->vent : 0;
                sprite->windmill = ( landmark->vent == 0 && frameCount == 3 );
            }
            _animate( sprite, bodyKey, frame, isVent ? 0 : frameCount );
        }

        // Things that the game cuts into tiles: put together again. The canvas reaches two tiles beyond theirs to the left and up, one down and to the right.
        static void _collect( const std::vector<fheroes2::ObjectRenderingInfo> & pieces, const fheroes2::Point & shift, std::vector<hd2d::Layer> & layers, uint64_t & key,
                              const int onlyIcn, const int withoutIcn )
        {
            std::set<std::pair<int, uint32_t>> known;
            for ( const auto & piece : pieces ) {
                if ( ( onlyIcn >= 0 && piece.icnId != onlyIcn ) || piece.icnId == withoutIcn || !known.emplace( piece.icnId, piece.icnIndex ).second ) {
                    continue;
                }
                const fheroes2::Sprite & image = Assets::getImage( piece.icnId, piece.icnIndex );
                if ( image.empty() ) {
                    continue;
                }
                const fheroes2::Point position{ piece.tileOffset.x * tileSize + piece.imageOffset.x - piece.area.x - shift.x + 2 * tileSize,
                                                piece.tileOffset.y * tileSize + piece.imageOffset.y - piece.area.y - shift.y + 2 * tileSize };
                layers.push_back( { &image, position, piece.isFlipped } );
                key = hd2d::mix( key, static_cast<uint64_t>( piece.icnId ) << 32 | piece.icnIndex << 1 | ( piece.isFlipped ? 1U : 0U ) );
                key = hd2d::mix( key, static_cast<uint64_t>( position.x + 1024 ) << 16 | static_cast<uint64_t>( position.y + 1024 ) );
            }
        }

        hd::Spr * _putUnit( const std::vector<hd2d::Layer> & layers, const uint64_t key, const uint64_t bodyKey, const fheroes2::Point & tile, const fheroes2::Point & shift,
                            const int fx, const uint16_t type, const uint32_t uid, const uint8_t alpha, const int late )
        {
            if ( layers.empty() ) {
                return nullptr;
            }
            const fheroes2::Size canvas{ 4 * tileSize, 4 * tileSize };
            const hd2d::Picture & picture = hd2d::getPicture( key, layers, canvas );
            if ( picture.img.w == 0 ) {
                return nullptr;
            }
            const bool isFlat = ( fx & hd::FX_FLAT ) != 0;
            const int shape = hd2d::getShape( bodyKey, picture, isFlat, {} );
            return _put( picture, shape, static_cast<float>( ( tile.x - 2 ) * tileSize + shift.x ), static_cast<float>( ( tile.y + 2 ) * tileSize + shift.y ), fx, type, uid,
                         alpha, { isFlat, tile.y + ( shift.y + tileSize / 2 ) / tileSize, late, tile.x, 0 } );
        }

        void _addUnits( const Maps::Tile & tile, const fheroes2::Point & position )
        {
            const int32_t tileIndex = tile.GetIndex();
            const uint32_t tileUid = static_cast<uint32_t>( tileIndex ) * 4;
            std::vector<hd2d::Layer> layers;
            uint64_t key = 77;

            MP2::MapObjectType type = tile.getMainObjectType();
            switch ( type ) {
            case MP2::OBJ_HERO: {
                const Heroes * hero = tile.getHero();
                if ( hero != nullptr && ( _flags & Interface::LEVEL_HEROES ) != 0 ) {
                    _addHero( *hero, position );
                }
                type = tile.getMainObjectType( false );
                break;
            }
            case MP2::OBJ_MONSTER: {
                const Monster monster = Maps::getMonsterFromTile( tile );
                _collect( Maps::getMonsterSpritesPerTile( tile, false ), {}, layers, key, -1, -1 );
                const bool isBurning = ( monster.GetID() == Monster::FIRE_ELEMENT || monster.GetID() == Monster::PHOENIX );
                const uint64_t kind = hd2d::mix( 78, monster.GetID() );
                hd::Spr * sprite = _putUnit( layers, key, kind, position, {}, isBurning ? hd::FX_GLOW : 0, typeMonster, 0x10000000U + tileUid,
                                             _area.getObjectAlphaValue( tileIndex, MP2::OBJ_MONSTER ), 1 );
                if ( layers.size() > 1 ) {
                    const uint32_t frameCount = static_cast<uint32_t>( fheroes2::getMonsterAnimationSequence().size() );
                    _animate( sprite, kind, ( Game::getAdventureMapAnimationIndex() + position.x * position.y ) % frameCount, frameCount );
                }
                return;
            }
            case MP2::OBJ_BOAT:
                if ( ( _flags & Interface::LEVEL_HEROES ) != 0 ) {
                    _collect( Maps::getBoatSpritesPerTile( tile ), {}, layers, key, -1, -1 );
                    _putUnit( layers, key, hd2d::mix( 79, key ), position, {}, hd::FX_HERO, typeBoat, 0x18000000U + tileUid,
                              _area.getObjectAlphaValue( tileIndex, MP2::OBJ_BOAT ), 1 );
                }
                return;
            default:
                break;
            }

            if ( type == MP2::OBJ_ABANDONED_MINE || ( type == MP2::OBJ_MINE && Maps::getMineSpellIdFromTile( tile ) == Spell::HAUNT ) ) {
                const uint32_t frame = Game::getAdventureMapAnimationIndex() % 15;
                const fheroes2::Sprite & image = Assets::getImage( ICN::OBJNHAUN, frame );
                layers.push_back( { &image, { image.x() + 2 * tileSize, image.y() + 2 * tileSize }, false } );
                hd::Spr * sprite = _putUnit( layers, hd2d::mix( 80, frame ), 80, position, {}, 0, typeOther, 0x20000000U + tileUid, 255, 3 );
                _animate( sprite, 80, frame, 15 );
            }
            else if ( type == MP2::OBJ_MINE ) {
                _collect( Maps::getMineGuardianSpritesPerTile( tile ), {}, layers, key, -1, -1 );
                _putUnit( layers, key, key, position, {}, 0, typeOther, 0x20000000U + tileUid, _area.getObjectAlphaValue( tile.getMainObjectPart()._uid ), 3 );
            }
        }

        void _addHero( const Heroes & hero, const fheroes2::Point & position )
        {
            const fheroes2::Point shift = hero.getCurrentPixelOffset();
            const uint8_t alpha = _area.getObjectAlphaValue( hero.GetIndex(), MP2::OBJ_HERO );
            const uint32_t uid = 0x30000000U + static_cast<uint32_t>( hero.GetID() ) * 4;
            const bool isActive = ( &hero == Interface::GetFocusHeroes() );
            const int fx = hd::FX_HERO | ( isActive ? hd::FX_ACTIVE : 0 );
            const auto pieces = Maps::getHeroSpritesPerTile( hero );

            std::vector<hd2d::Layer> layers;
            uint64_t key = 81;
            _collect( pieces, shift, layers, key, ICN::FROTH, -1 );
            _putUnit( layers, key, 81, position, shift, fx | hd::FX_FLAT, typeBoat, uid + 2, alpha, 2 );

            layers.clear();
            key = 82;
            _collect( pieces, shift, layers, key, -1, ICN::FROTH );
            const uint64_t kind = hd2d::mix( 82, static_cast<uint64_t>( pieces.empty() ? 0 : pieces.front().icnId ) << 8 | static_cast<uint64_t>( hero.GetDirection() ) );
            _putUnit( layers, key, kind, position, shift, fx, typeHero, uid, alpha, 2 );
        }

        void _addRoute()
        {
            const Heroes * hero = ( ( _flags & Interface::LEVEL_HEROES ) != 0 ) ? Interface::GetFocusHeroes() : nullptr;
            if ( hero == nullptr ) {
                return;
            }

            const fheroes2::Point position = Maps::GetPoint( hero->GetIndex() );
            const fheroes2::Point shift = hero->getCurrentPixelOffset();
            _scene.hero = true;
            _scene.hx = static_cast<float>( position.x * tileSize + tileSize / 2 + shift.x );
            _scene.hy = static_cast<float>( position.y * tileSize + tileSize / 2 + shift.y );

            if ( ( _flags & Interface::LEVEL_ROUTES ) == 0 || !hero->GetPath().isShow() ) {
                return;
            }

            // The same steps as in GameArea::Redraw().
            const Route::Path & path = hero->GetPath();
            int32_t greenSteps = path.GetAllowedSteps();
            auto current = path.begin();
            if ( hero->isMoveEnabled() && hero->GetDirection() == path.GetFrontDirection() && current != path.end() ) {
                ++current;
                --greenSteps;
            }

            const int32_t pathfinding = hero->GetLevelSkill( Skill::Secondary::PATHFINDING );
            for ( ; current != path.end(); ++current ) {
                --greenSteps;
                const int32_t tileIndex = current->GetIndex();

                uint32_t index = 0;
                if ( const auto next = std::next( current ); next != path.end() ) {
                    const Maps::Tile & tile = world.getTile( tileIndex );
                    const uint32_t cost = tile.isRoad() ? Maps::Ground::roadPenalty : Maps::Ground::GetPenalty( tile, pathfinding );
                    index = Route::Path::GetIndexSprite( current->GetDirection(), next->GetDirection(), cost );
                }

                const int icn = ( greenSteps < 0 ) ? ICN::ROUTERED : ICN::ROUTE;
                const fheroes2::Sprite & image = Assets::getImage( icn, index );
                const fheroes2::Size canvas{ 3 * tileSize, 3 * tileSize };
                const hd2d::Picture picture
                    = hd2d::getPicture( hd2d::mix( 83, static_cast<uint64_t>( icn ) << 16 | index ),
                                        { { &image, { image.x() - 12 + tileSize, image.y() + 2 + tileSize }, false } }, canvas );
                if ( picture.img.w > 0 ) {
                    const fheroes2::Point tile = Maps::GetPoint( tileIndex );
                    _scene.spr.push_back( hd2d::makeSprite( picture, static_cast<float>( ( tile.x - 1 ) * tileSize ), static_cast<float>( ( tile.y + 2 ) * tileSize ),
                                                            hd::FX_FLAT | hd::FX_PATH ) );
                }
            }
        }
    };

    // Keeps the view near the map, but with the hero in its middle at the place where the game last had them there.
    void placeCamera( hd::Camera & camera, const uint32_t mapId )
    {
        static struct
        {
            uint32_t mapId{ 0 };
            float x{ 0 };
            float y{ 0 };
            float heroX{ 0 };
            float heroY{ 0 };
        } home;

        const float x = camera.tx;
        const float y = camera.ty;
        if ( const Heroes * hero = Interface::GetFocusHeroes(); hero != nullptr ) {
            const fheroes2::Point tile = Maps::GetPoint( hero->GetIndex() );
            const fheroes2::Point shift = hero->getCurrentPixelOffset();
            const float heroX = static_cast<float>( tile.x * tileSize + tileSize / 2 + shift.x );
            const float heroY = static_cast<float>( tile.y * tileSize + tileSize / 2 + shift.y );
            // The game puts a chosen hero exactly in the middle. While walking they may be a few steps apart. Farther away it isn't following this hero.
            const float reach = hero->isMoveEnabled() ? 48.0F : 1.0F;
            if ( std::fabs( x - heroX ) < reach && std::fabs( y - heroY ) < reach ) {
                home = { mapId, x, y, heroX, heroY };
            }
        }

        const float room = std::clamp( hd::cfg.edge_room, 0.0F, 1.0F );
        hd::Camera atHome = camera;
        hd::camera_edges( camera, world.w(), world.h(), room );
        if ( hd::cfg.hero_center != 0 && home.mapId == mapId ) {
            atHome.tx = home.x;
            atHome.ty = home.y;
            hd::camera_edges( atHome, world.w(), world.h(), room );
            camera.tx = hd::camera_held( x, camera.tx, home.x, atHome.tx, home.heroX );
            camera.ty = hd::camera_held( y, camera.ty, home.y, atHome.ty, home.heroY );
        }
    }

    std::shared_ptr<hd::World> gatherScene( const Interface::GameArea & area, const int flags )
    {
        const Ground & ground = getGround();
        const fheroes2::Rect & roi = area.GetROI();
        const fheroes2::Point center = area.getCurrentCenterInPixels();

        auto scene = std::make_shared<hd::World>();
        scene->no = hd::scene_no();
        scene->t = hd::now();
        scene->map = ground.data;
        scene->rx = roi.x;
        scene->ry = roi.y;
        scene->rw = roi.width;
        scene->rh = roi.height;
        scene->day = static_cast<int>( world.GetDay() );
        if ( spellArea.width > 0 ) {
            scene->reach[0] = static_cast<float>( spellArea.x * tileSize );
            scene->reach[1] = static_cast<float>( spellArea.y * tileSize );
            scene->reach[2] = static_cast<float>( ( spellArea.x + spellArea.width ) * tileSize );
            scene->reach[3] = static_cast<float>( ( spellArea.y + spellArea.height ) * tileSize );
        }

        const float height = hd::land_height( ground.data->land[0], static_cast<float>( center.x ), static_cast<float>( center.y ) );
        hd::Camera camera = hd::camera_for( static_cast<float>( center.x ), static_cast<float>( center.y ), height, scene->rw, scene->rh );
        placeCamera( camera, ground.data->id );
        scene->cx = camera.tx;
        scene->cy = camera.ty;

        int minX = 0;
        int minY = 0;
        int maxX = 0;
        int maxY = 0;
        hd::camera_window( camera, minX, minY, maxX, maxY );
        scene->wx = std::clamp( minX, 0, world.w() );
        scene->wy = std::clamp( minY, 0, world.h() );
        scene->wn = std::clamp( maxX, scene->wx, world.w() ) - scene->wx;
        scene->wm = std::clamp( maxY, scene->wy, world.h() ) - scene->wy;

        scene->fog.resize( static_cast<size_t>( world.w() ) * world.h(), 0 );
        if ( ( flags & Interface::LEVEL_FOG ) != 0 ) {
            for ( int32_t i = 0; i < world.w() * world.h(); ++i ) {
                scene->fog[i] = ( ( world.getTile( i ).getFogDirection() & Direction::CENTER ) != 0 ) ? 255 : 0;
            }
        }

        Gatherer( area, *scene, ground, flags ).gather();
        return scene;
    }
}

namespace hd2d
{
    void revealMap()
    {
        const Player * player = Settings::Get().GetPlayers().GetCurrent();
        if ( player == nullptr || !player->isControlHuman() ) {
            return;
        }

        const PlayerColorsSet colors = Players::GetPlayerFriends( player->GetColor() );
        for ( int32_t i = 0; i < world.w() * world.h(); ++i ) {
            world.getTile( i ).ClearFog( colors );
        }
        Interface::GameArea::updateMapFogDirections();
        Interface::AdventureMap::Get().setRedraw( Interface::REDRAW_GAMEAREA | Interface::REDRAW_RADAR );
    }

    bool drawMap( const Interface::GameArea & area, fheroes2::Image & output, const int flags, const bool isEditor )
    {
        hd::g_host.reveal = revealMap;

        if ( isEditor || !isActive() || !hd::cfg.on || &output != &fheroes2::Display::instance() || ( flags & Interface::LEVEL_TOWNS ) != 0 ) {
            shownWorld.reset();
            return false;
        }

        const double begin = hd::now();
        const int atlas = hd::g_atlas_gen;
        std::shared_ptr<hd::World> scene = gatherScene( area, flags );
        if ( atlas != hd::g_atlas_gen ) {
            // It was full and has started over: the pictures from before that are gone.
            scene = gatherScene( area, flags );
        }

        const fheroes2::Rect & roi = area.GetROI();
        fheroes2::Fill( output, roi.x, roi.y, roi.width, roi.height, keyColor );
        shownWorld = scene;
#if defined( HD2D_TEST )
        static double worst = 0;
        static double all = 0;
        static int count = 0;
        const double time = hd::now() - begin;
        worst = std::max( worst, time );
        all += time;
        if ( ++count == 100 ) {
            hd::logf( "map: gathered in %.2f ms, at worst %.2f", all * 10, worst * 1000 );
            worst = 0;
            all = 0;
            count = 0;
        }
#else
        (void)begin;
#endif
        hd::scene_publish( std::move( scene ) );
        return true;
    }

    SpellArea::SpellArea( const int32_t tileIndex, const int32_t distance )
    {
        const fheroes2::Point center = Maps::GetPoint( tileIndex );
        spellArea = { center.x - distance / 2, center.y - distance / 2, distance + 1, distance + 1 };
    }

    SpellArea::~SpellArea()
    {
        spellArea = {};
    }

    bool SpellArea::isOn()
    {
        return shownWorld && isActive() && hd::cfg.on;
    }

    bool SpellArea::contains( const int32_t tileIndex )
    {
        return spellArea & Maps::GetPoint( tileIndex );
    }

    void showMapAgain()
    {
        if ( shownWorld ) {
            auto scene = std::make_shared<hd::World>( *shownWorld );
            scene->no = hd::scene_no();
            shownWorld = scene;
            hd::scene_publish( std::move( scene ) );
        }
    }

    std::optional<int32_t> getTileAt( const fheroes2::Rect & roi, const fheroes2::Point & point )
    {
        if ( !shownWorld || !isActive() || !hd::cfg.on ) {
            return std::nullopt;
        }

        const float u = ( static_cast<float>( point.x - roi.x ) + 0.5F ) / static_cast<float>( roi.width );
        const float v = ( static_cast<float>( point.y - roi.y ) + 0.5F ) / static_cast<float>( roi.height );
        const hd::Camera camera = hd::hd_camera();
        float x = 0;
        float y = 0;
        if ( hd::scene_hit( *shownWorld, camera, u, v, x, y ) == nullptr && !hd::camera_pick( camera, shownWorld->map->land[0], u, v, x, y ) ) {
            return -1;
        }

        const int32_t tileX = static_cast<int32_t>( std::floor( x / tileSize ) );
        const int32_t tileY = static_cast<int32_t>( std::floor( y / tileSize ) );
        return ( tileX < 0 || tileY < 0 || tileX >= world.w() || tileY >= world.h() ) ? -1 : tileY * world.w() + tileX;
    }

    namespace
    {
        fheroes2::ButtonSprite menuButton;
    }

    void drawMenuButton( const fheroes2::Point & topRight )
    {
        if ( !isActive() || !hd::g_mobile ) {
            return;
        }

        static bool isEvil = false;
        if ( menuButton.area().width == 0 || isEvil != Settings::Get().isEvilInterfaceEnabled() ) {
            isEvil = Settings::Get().isEvilInterfaceEnabled();

            fheroes2::Sprite released;
            fheroes2::Sprite pressed;
            fheroes2::makeButtonSprites( released, pressed, "3D", { 54, 36 }, isEvil, ICN::UNKNOWN );
            menuButton.setSprite( released, pressed );
        }

        const int32_t margin = 6;
        menuButton.setPosition( topRight.x - margin - menuButton.area().width, topRight.y + margin );
        menuButton.draw();
    }

    bool processMenuButton()
    {
        if ( !isActive() || !hd::g_mobile ) {
            return false;
        }

        // A finger may miss it a little.
        const fheroes2::Rect & button = menuButton.area();
        const fheroes2::Rect area( button.x - 6, button.y - 6, button.width + 12, button.height + 12 );

        LocalEvent & le = LocalEvent::Get();
        menuButton.drawOnState( le.isMouseLeftButtonPressedAndHeldInArea( area ) );
        if ( le.MouseClickLeft( area ) ) {
            openSettings();
        }

        return le.isMouseCursorPosInArea( area );
    }
}

#endif
