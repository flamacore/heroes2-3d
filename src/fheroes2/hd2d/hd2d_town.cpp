#ifdef HD2D

#include "hd2d_town.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "config.h"
#include "game_assets.h"
#include "hd2d_api.h"
#include "hd2d_map.h"
#include "hd2d_pictures.h"
#include "icn.h"
#include "image.h"
#include "localevent.h"
#include "math_tools.h"
#include "race.h"
#include "scene.h"
#include "screen.h"
#include "world.h"

namespace
{
    constexpr int32_t dialogWidth = 640;
    constexpr int32_t dialogHeight = 480;

    enum class Kind : uint8_t
    {
        // It has a place in the town and a height.
        STANDS,
        // Roads and water: a part of the ground.
        LIES,
        // A part of the painting that stays as far away as it was.
        PAINTED,
        // The painting has it already.
        NOTHING
    };

    // One drawing of the game.
    struct Drawing
    {
        int icn{ 0 };
        uint32_t index{ 0 };
        uint32_t building{ 0 };
        fheroes2::Point position;
        fheroes2::Sprite image;
    };

    // A building, as long as it is there.
    struct Building
    {
        fheroes2::Rect area;
        double since{ 0 };
        bool isSeen{ false };
        std::shared_ptr<const std::vector<uint16_t>> deep;
        std::unordered_map<uint64_t, std::shared_ptr<const hd::TownPic>> pictures;
    };

    struct TownState
    {
        // It is drawn in 3D right now.
        bool isShown{ false };
        int race{ 0 };
        fheroes2::Point offset;
        uint32_t building{ 0 };
        uint32_t pointed{ 0 };
        std::vector<Drawing> drawings;

        std::map<int, Building> buildings;
        std::vector<uint64_t> set;
        uint32_t setId{ 0 };
        double opened{ 0 };

        uint64_t landKey{ 0 };
        std::shared_ptr<const hd::TownLand> land;
        std::shared_ptr<const hd::MapData> around;
        fheroes2::Size aroundSize;
    };

    std::unique_ptr<TownState> town;
    bool isDialogOn = false;
    uint32_t townId = 0;

    bool isWanted()
    {
        return hd2d::isActive() && hd::cfg.on != 0 && hd::cfg.town != 0 && hd::g_atlas_layers > 0;
    }

    // The number of a town in TOWNS_BIN, its painting and the first of its pictures.
    struct Race3D
    {
        int type;
        int painting;
        int first;
    };

    Race3D getRace( const int race )
    {
        switch ( race ) {
        case Race::BARB:
            return { 1, ICN::TOWNBKG1, ICN::TWNBBOAT };
        case Race::SORC:
            return { 2, ICN::TOWNBKG2, ICN::TWNSBOAT };
        case Race::WRLK:
            return { 3, ICN::TOWNBKG3, ICN::TWNWBOAT };
        case Race::WZRD:
            return { 4, ICN::TOWNBKG4, ICN::TWNZBOAT };
        case Race::NECR:
            return { 5, ICN::TOWNBKG5, ICN::TWNNBOAT };
        default:
            return { 0, ICN::TOWNBKG0, ICN::TWNKBOAT };
        }
    }

    // The pier without a boat, 0: that's no picture of a boat.
    int getPier( const int icn )
    {
        switch ( icn ) {
        case ICN::TWNKBOAT:
            return ICN::TWNKDOCK;
        case ICN::TWNBBOAT:
            return ICN::TWNBDOCK;
        case ICN::TWNSBOAT:
            return ICN::TWNSDOCK;
        case ICN::TWNWBOAT:
            return ICN::TWNWDOCK;
        case ICN::TWNZBOAT:
            return ICN::TWNZDOCK;
        case ICN::TWNNBOAT:
            return ICN::TWNNDOCK;
        default:
            return 0;
        }
    }

    Kind getKind( const int icn, const uint32_t index )
    {
        if ( getPier( icn ) != 0 ) {
            return index == 0 ? Kind::LIES : Kind::STANDS;
        }

        switch ( icn ) {
        case ICN::TWNKDOCK:
        case ICN::TWNBDOCK:
        case ICN::TWNSDOCK:
        case ICN::TWNWDOCK:
        case ICN::TWNZDOCK:
        case ICN::TWNNDOCK:
        case ICN::TWNKEXT0:
        case ICN::TWNBEXT0:
        case ICN::TWNSEXT0:
        case ICN::TWNWEXT0:
        case ICN::TWNNEXT0:
        case ICN::WIZARD_CASTLE_BAY:
        case ICN::TWNKMOAT:
        case ICN::TWNBMOAT:
        case ICN::TWNSMOAT:
        case ICN::TWNWMOAT:
        case ICN::TWNZMOAT:
        case ICN::TWNNMOAT:
        case ICN::TWNKWEL2:
        case ICN::KNIGHT_CASTLE_LEFT_FARM:
        case ICN::KNIGHT_CASTLE_RIGHT_FARM:
        case ICN::TWNBEXT2:
        case ICN::TWNBEXT3:
        case ICN::TWNWDW_4:
            return Kind::LIES;
        case ICN::TWNNSPEC:
            return Kind::PAINTED;
        case ICN::TWNBEXT1:
        case ICN::TWNZEXT0:
            return Kind::NOTHING;
        default:
            return Kind::STANDS;
        }
    }

    // Its number in TOWNS_BIN: every level of a mage guild has its own.
    int getId( const Drawing & drawing, const Race3D & race )
    {
        switch ( drawing.icn ) {
        case ICN::TWNKMAGE:
        case ICN::TWNBMAGE:
        case ICN::TWNSMAGE:
        case ICN::TWNWMAGE:
        case ICN::TWNZMAGE:
        case ICN::TWNNMAGE:
            return 40 + static_cast<int>( drawing.index % 5 );
        default:
            break;
        }
        const int id = drawing.icn - race.first + 1;
        return id > 0 && id < 40 ? id : 50 + drawing.icn % 200;
    }

    bool isWater( const uint32_t color )
    {
        const int red = static_cast<int>( color & 255 );
        const int green = static_cast<int>( color >> 8 & 255 );
        const int blue = static_cast<int>( color >> 16 & 255 );
        return blue > red + 12 && blue >= green - 6;
    }

    // Every pixel of an image that is there: its place in the area.
    template <typename F>
    void forEachPixel( const fheroes2::Image & image, const fheroes2::Point & position, const fheroes2::Rect & area, const F & f )
    {
        for ( int32_t y = std::max( 0, area.y - position.y ); y < std::min( image.height(), area.y + area.height - position.y ); ++y ) {
            for ( int32_t x = std::max( 0, area.x - position.x ); x < std::min( image.width(), area.x + area.width - position.x ); ++x ) {
                const size_t from = static_cast<size_t>( y ) * image.width() + x;
                if ( image.singleLayer() || image.transform()[from] == 0 ) {
                    f( static_cast<size_t>( position.y + y - area.y ) * area.width + ( position.x + x - area.x ), image.image()[from] );
                }
            }
        }
    }

    void makeLand( const Race3D & race )
    {
        uint64_t key = hd2d::mix( 17, race.type );
        for ( const Drawing & drawing : town->drawings ) {
            if ( const Kind kind = getKind( drawing.icn, drawing.index ); drawing.index == 0 && ( kind == Kind::LIES || kind == Kind::PAINTED ) ) {
                key = hd2d::mix( hd2d::mix( key, drawing.icn ), static_cast<uint64_t>( drawing.position.x ) << 16 | static_cast<uint32_t>( drawing.position.y ) );
            }
        }
        if ( key == town->landKey ) {
            return;
        }

        const double start = hd::now();
        const fheroes2::Rect area{ 0, 0, hd::TOWN_W, hd::TOWN_H };
        std::vector<uint32_t> base( static_cast<size_t>( hd::TOWN_W ) * hd::TOWN_H );
        forEachPixel( Assets::getImage( race.painting, 0 ), {}, area, [&base]( const size_t to, const uint8_t index ) { base[to] = hd2d::colorOf( index, 0 ); } );

        std::vector<uint32_t> art = base;
        std::vector<uint8_t> over( art.size() );
        const auto lay = [&art, &over, &area]( const fheroes2::Image & image, const fheroes2::Point & position, const Kind kind, const bool isDry ) {
            forEachPixel( image, position, area, [&art, &over, kind, isDry]( const size_t to, const uint8_t index ) {
                art[to] = hd2d::colorOf( index, 0 );
                if ( kind == Kind::LIES ) {
                    over[to] = static_cast<uint8_t>( hd::TOWN_LIES | ( isDry ? hd::TOWN_FLAT : isWater( art[to] ) ? hd::TOWN_WET : 0 ) );
                }
            } );
        };
        for ( const Drawing & drawing : town->drawings ) {
            const Kind kind = getKind( drawing.icn, drawing.index );
            if ( drawing.index != 0 || ( kind != Kind::LIES && kind != Kind::PAINTED ) ) {
                continue;
            }
            if ( const int pier = getPier( drawing.icn ); pier != 0 ) {
                // The water around a boat is in the boat's own pictures.
                for ( const uint32_t index : { 0U, 1U } ) {
                    const fheroes2::Sprite & image = Assets::getImage( pier, index );
                    lay( image, { image.x(), image.y() }, kind, false );
                }
                continue;
            }
            // The swamp is mist.
            const bool isDry = drawing.icn == ICN::TWNWDW_4;
            lay( drawing.image, drawing.position, kind, isDry );
            if ( kind == Kind::LIES && Assets::getImageCount( drawing.icn ) > 1 ) {
                // Every picture of the animation has the other half of the water. Ours moves by itself.
                const fheroes2::Sprite & image = Assets::getImage( drawing.icn, 1 );
                lay( image, { image.x(), image.y() }, kind, isDry );
            }
        }

        town->landKey = key;
        town->land = hd::make_town( race.type, base.data(), art.data(), over.data() );
        town->around.reset();
        town->set.clear();
        hd::logf( "town %d: its land took %.0f ms", race.type, ( hd::now() - start ) * 1000 );
    }

    fheroes2::Rect getArea( const Drawing & drawing )
    {
        fheroes2::Rect area{ drawing.position.x, drawing.position.y, drawing.image.width(), drawing.image.height() };
        const fheroes2::Point moved{ drawing.position.x - drawing.image.x(), drawing.position.y - drawing.image.y() };
        const uint32_t count = Assets::getImageCount( drawing.icn );
        for ( uint32_t i = 0; i < count; ++i ) {
            if ( getKind( drawing.icn, i ) == Kind::STANDS ) {
                const fheroes2::Sprite & image = Assets::getImage( drawing.icn, i );
                if ( image.width() > 1 && image.height() > 1 ) {
                    area = fheroes2::getBoundaryRect( area, { image.x() + moved.x, image.y() + moved.y, image.width(), image.height() } );
                }
            }
        }
        return area ^ fheroes2::Rect{ 0, 0, hd::TOWN_W, hd::TOWN_H };
    }

    // See-through things were painted with every other pixel only.
    void soften( std::vector<uint32_t> & pixels, const fheroes2::Rect & area )
    {
        const std::vector<uint32_t> was = pixels;
        for ( int32_t y = 0; y < area.height; ++y ) {
            for ( int32_t x = 0; x < area.width; ++x ) {
                std::array<uint32_t, 4> sum{};
                for ( int32_t k = 0; k < 9; ++k ) {
                    const uint32_t weight = ( k == 4 ) ? 4 : ( k % 2 == 1 ) ? 2 : 1;
                    const uint32_t color
                        = was[static_cast<size_t>( std::clamp( y + k / 3 - 1, 0, area.height - 1 ) ) * area.width + std::clamp( x + k % 3 - 1, 0, area.width - 1 )];
                    for ( int i = 0; i < 4; ++i ) {
                        sum[i] += ( color >> ( 8 * i ) & 255 ) * weight;
                    }
                }
                pixels[static_cast<size_t>( y ) * area.width + x] = sum[0] / 16 | ( sum[1] / 16 ) << 8 | ( sum[2] / 16 ) << 16 | ( sum[3] / 16 ) << 24;
            }
        }
    }

    std::shared_ptr<const hd::TownPic> makePicture( const std::vector<const Drawing *> & drawings, const int id, const fheroes2::Rect & area, const bool isSoft,
                                                    bool & isCycling )
    {
        auto result = std::make_shared<hd::TownPic>();
        std::vector<uint32_t> & pixels = result->px;
        pixels.assign( static_cast<size_t>( area.width ) * area.height, 0 );

        const uint32_t cycle = hd2d::colorCycle();
        const bool isBoat = getPier( drawings.front()->icn ) != 0;
        // What moves and is yellow is a fire: how much of it in every square of 32 pixels.
        struct Fire
        {
            std::array<float, 5> sum{};
        };
        std::map<size_t, Fire> fires;

        for ( const Drawing * drawing : drawings ) {
            const bool isMoving = !isBoat && drawing != drawings.front();
            forEachPixel( drawing->image, drawing->position, area, [&]( const size_t to, const uint8_t index ) {
                isCycling = isCycling || ( index >= 214 && index <= 221 ) || ( index >= 231 && index <= 241 );
                const uint32_t color = hd2d::colorOf( index, cycle );
                if ( isBoat && isWater( color ) ) {
                    return;
                }
                pixels[to] = color;

                const float red = static_cast<float>( color & 255 );
                const float green = static_cast<float>( color >> 8 & 255 );
                const float blue = static_cast<float>( color >> 16 & 255 );
                if ( isMoving && red > 190 && green > 90 && red - blue > 90 && green < red ) {
                    const size_t x = to % area.width;
                    const size_t y = to / area.width;
                    std::array<float, 5> & sum = fires[y / 32 * 64 + x / 32].sum;
                    sum[0] += static_cast<float>( x );
                    sum[1] += static_cast<float>( y );
                    sum[2] += green;
                    sum[3] += blue;
                    sum[4] += 1;
                }
            } );
        }

        if ( isBoat ) {
            // Its water is gone but for some drops, and the sail has holes where it was as blue.
            const std::vector<uint32_t> was = pixels;
            for ( int32_t y = 0; y < area.height; ++y ) {
                for ( int32_t x = 0; x < area.width; ++x ) {
                    int count = 0;
                    uint32_t next = 0;
                    for ( int32_t k = 0; k < 9; ++k ) {
                        const int32_t nextX = x + k % 3 - 1;
                        const int32_t nextY = y + k / 3 - 1;
                        if ( nextX < 0 || nextY < 0 || nextX >= area.width || nextY >= area.height ) {
                            continue;
                        }
                        if ( const uint32_t color = was[static_cast<size_t>( nextY ) * area.width + nextX]; color != 0 ) {
                            ++count;
                            next = color;
                        }
                    }
                    uint32_t & pixel = pixels[static_cast<size_t>( y ) * area.width + x];
                    if ( count < 4 ) {
                        pixel = 0;
                    }
                    else if ( pixel == 0 && count > 5 ) {
                        pixel = next;
                    }
                }
            }
        }
        if ( isSoft ) {
            soften( pixels, area );
        }

        for ( const auto & [place, fire] : fires ) {
            const std::array<float, 5> & sum = fire.sum;
            if ( sum[4] > 5 ) {
                result->glow.push_back( { sum[0] / sum[4], sum[1] / sum[4], sum[4],
                                          255U | static_cast<uint32_t>( sum[2] / sum[4] ) << 8 | static_cast<uint32_t>( sum[3] / sum[4] / 2 ) << 16, false } );
            }
        }
        hd::town_lamps( *town->land, id, area.width, area.height, result->glow );
        return result;
    }

    void publish()
    {
        const Race3D race = getRace( town->race );
        makeLand( race );
        if ( town->land == nullptr ) {
            return;
        }

        const double now = hd::now();
        const uint32_t cycle = hd2d::colorCycle();

        auto scene = std::make_shared<hd::Town>();
        scene->id = townId;
        scene->type = race.type;
        scene->land = town->land;

        // The pictures of a building are one after another in the drawing order.
        std::vector<int> order;
        std::map<int, std::vector<const Drawing *>> all;
        for ( const Drawing & drawing : town->drawings ) {
            if ( getKind( drawing.icn, drawing.index ) != Kind::STANDS ) {
                continue;
            }
            std::vector<const Drawing *> & same = all[drawing.icn];
            if ( same.empty() ) {
                order.push_back( drawing.icn );
            }
            same.push_back( &drawing );
        }

        std::vector<uint64_t> set;
        for ( auto & item : town->buildings ) {
            item.second.isSeen = false;
        }
        for ( const int icn : order ) {
            const std::vector<const Drawing *> & drawings = all[icn];
            const Drawing & first = *drawings.front();
            const bool isBoat = getPier( icn ) != 0;
            const bool isSoft = icn == ICN::TWNSSPEC;

            Building & building = town->buildings[icn];
            if ( building.area.width == 0 ) {
                building.area = getArea( first );
                building.since = now - town->opened > 0.4 && !town->set.empty() ? now : 0;
            }
            building.isSeen = true;
            set.push_back( hd2d::mix( icn, isBoat ? 0 : first.index ) );

            uint64_t key = 0;
            for ( const Drawing * drawing : drawings ) {
                key = hd2d::mix( key, static_cast<uint64_t>( drawing->icn ) << 32 | drawing->index );
            }
            const int id = getId( first, race );
            const auto found = [&building, key, cycle]() {
                const auto still = building.pictures.find( key );
                return still != building.pictures.end() ? still : building.pictures.find( hd2d::mix( key, cycle + 1 ) );
            }();
            std::shared_ptr<const hd::TownPic> picture;
            if ( found != building.pictures.end() ) {
                picture = found->second;
            }
            else {
                bool isCycling = false;
                picture = makePicture( drawings, id, building.area, isSoft, isCycling );
                building.pictures[isCycling ? hd2d::mix( key, cycle + 1 ) : key] = picture;
            }

            hd::TownPart part;
            part.id = id;
            part.x = building.area.x;
            part.y = building.area.y;
            part.w = building.area.width;
            part.h = building.area.height;
            part.soft = isSoft ? 2 : 0;
            part.over = town->pointed != 0 && first.building == town->pointed;
            part.burns = hd::dark_town( race.type );
            part.far_ = isSoft ? 5.F : 0.F;
            part.since = building.since;
            part.pic = std::move( picture );
            part.deep = building.deep;
            scene->parts.push_back( std::move( part ) );
        }
        for ( auto it = town->buildings.begin(); it != town->buildings.end(); ) {
            it = it->second.isSeen ? std::next( it ) : town->buildings.erase( it );
        }

        if ( set != town->set ) {
            town->set = std::move( set );
            ++town->setId;
            hd::town_shapes( *scene );
            for ( size_t i = 0; i < order.size(); ++i ) {
                town->buildings[order[i]].deep = scene->parts[i].deep;
            }
        }
        scene->set = town->setId;

        const fheroes2::Display & display = fheroes2::Display::instance();
        if ( town->around == nullptr || town->aroundSize != fheroes2::Size( display.width(), display.height() ) ) {
            town->aroundSize = { display.width(), display.height() };
            town->around = hd::town_around( race.type, *town->land, display.width(), display.height() );
        }

        auto picture = std::make_shared<hd::World>();
        picture->no = hd::scene_no();
        picture->t = now;
        picture->map = town->around;
        picture->town = std::move( scene );
        picture->rw = display.width();
        picture->rh = display.height();
        picture->cx = hd::TOWN_W / 2.F;
        picture->wn = town->around->w;
        picture->wm = town->around->h;
        picture->fog.assign( static_cast<size_t>( picture->wn ) * picture->wm, 0 );
        picture->day = world.GetDay();
        hd::scene_publish( std::move( picture ) );
    }

    // All around the panel, the picture's part of the dialog too.
    void fillAround( const uint8_t color )
    {
        fheroes2::Display & display = fheroes2::Display::instance();
        const int32_t top = town->offset.y + hd::TOWN_H;
        fheroes2::Fill( display, 0, 0, display.width(), top, color );
        if ( town->offset.x > 0 ) {
            const int32_t right = town->offset.x + dialogWidth;
            fheroes2::Fill( display, 0, top, town->offset.x, display.height() - top, color );
            fheroes2::Fill( display, right, top, display.width() - right, display.height() - top, color );
        }
    }
}

namespace hd2d
{
    TownDialog::TownDialog()
    {
        isDialogOn = isWanted();
        if ( isDialogOn ) {
            town = std::make_unique<TownState>();
            town->opened = hd::now();
            ++townId;
        }
    }

    TownDialog::~TownDialog()
    {
        if ( isDialogOn ) {
            isDialogOn = false;
            town.reset();
            showMapAgain();
        }
    }

    bool TownDialog::isOn() const
    {
        return isDialogOn;
    }

    void TownDialog::mapMouse() const
    {
        if ( !isDialogOn || !town->isShown ) {
            return;
        }

        const bool isOnButton = processMenuButton();

        LocalEvent::Get().mapMousePositions( [isOnButton]( const fheroes2::Point & point ) {
            if ( isOnButton ) {
                return fheroes2::Point{ -1, -1 };
            }
            const fheroes2::Point & offset = town->offset;
            if ( fheroes2::Rect( offset.x, offset.y + hd::TOWN_H, dialogWidth, dialogHeight - hd::TOWN_H ) & point ) {
                return point;
            }
            const fheroes2::Display & display = fheroes2::Display::instance();
            int x = 0;
            int y = 0;
            if ( hd::town_pick( ( static_cast<float>( point.x ) + 0.5F ) / static_cast<float>( display.width() ),
                                ( static_cast<float>( point.y ) + 0.5F ) / static_cast<float>( display.height() ), x, y )
                 < -1 ) {
                return fheroes2::Point{ -1, -1 };
            }
            return fheroes2::Point{ offset.x + x, offset.y + y };
        } );
    }

    void TownDialog::setPointedBuilding( const uint32_t building ) const
    {
        if ( isDialogOn && town->pointed != building ) {
            town->pointed = building;
            if ( town->isShown ) {
                publish();
            }
        }
    }

    int32_t getTownWindowTop()
    {
        const int32_t space = fheroes2::Display::instance().height() - dialogHeight;
        return isDialogOn ? space : space / 2;
    }

    void startTownPicture( const int race, const fheroes2::Point & offset )
    {
        if ( town == nullptr ) {
            return;
        }
        town->race = race;
        town->offset = offset;
        town->building = 0;
        town->drawings.clear();
        town->isShown = isWanted();
        if ( !town->isShown ) {
            // 3D was switched off meanwhile.
            fillAround( 0 );
        }
    }

    void setTownBuilding( const uint32_t building )
    {
        if ( town != nullptr ) {
            town->building = building;
        }
    }

    bool addTownPicture( const fheroes2::Sprite & image, const int icnId, const uint32_t icnIndex, const fheroes2::Point & offset, const uint8_t alpha )
    {
        if ( town == nullptr || !town->isShown ) {
            return false;
        }
        // A building that has just been built comes out of the ground, whatever its alpha is.
        (void)alpha;
        town->drawings.push_back(
            { icnId, icnIndex, town->building, { offset.x - town->offset.x + image.x(), offset.y - town->offset.y + image.y() }, image } );
        return true;
    }

    void showTown()
    {
        if ( town != nullptr && town->isShown ) {
            fillAround( keyColor );
            drawMenuButton( { fheroes2::Display::instance().width(), 0 } );
            publish();
        }
    }
}

#endif
