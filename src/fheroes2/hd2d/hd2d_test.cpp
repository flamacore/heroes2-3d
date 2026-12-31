#if defined( HD2D ) && defined( HD2D_TEST )

// The game's side of the test driver (src/hd2d/test.cpp): what a command does or tells about the running game.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "army.h"
#include "army_troop.h"
#include "battle.h"
#include "battle_arena.h"
#include "battle_board.h"
#include "battle_cell.h"
#include "battle_troop.h"
#include "castle.h"
#include "color.h"
#include "direction.h"
#include "game.h"
#include "game_interface.h"
#include "ground.h"
#include "hd2d_battle.h"
#include "hd2d_map.h"
#include "heroes.h"
#include "interface_gamearea.h"
#include "kingdom.h"
#include "maps.h"
#include "maps_fileinfo.h"
#include "maps_tiles.h"
#include "monster.h"
#include "mp2.h"
#include "players.h"
#include "race.h"
#include "scene.h"
#include "screen.h"
#include "settings.h"
#include "spell.h"
#include "ui_language.h"
#include "world.h"

namespace hd
{
    std::string test_game( const std::string & line )
    {
        std::istringstream input( line );
        std::string command;
        input >> command;

        if ( command == "redraw" ) {
            Interface::AdventureMap::Get().setRedraw( Interface::REDRAW_ALL );
            return "ok";
        }
        if ( command == "center" ) {
            fheroes2::Point tile;
            input >> tile.x >> tile.y;
            Interface::AdventureMap::Get().getGameArea().SetCenter( tile );
            Interface::AdventureMap::Get().setRedraw( Interface::REDRAW_ALL );
            return "ok";
        }
        if ( command == "reveal" ) {
            hd2d::revealMap();
            return "ok";
        }
        if ( command == "map" ) {
            std::ostringstream output;
            output << world.w() << "x" << world.h() << " day " << world.CountDay();
            for ( const Heroes * hero : world.GetKingdom( Settings::Get().CurrentColor() ).GetHeroes() ) {
                output << ", " << hero->GetName() << " " << hero->GetCenter().x << "," << hero->GetCenter().y;
            }
            return output.str();
        }
        if ( command == "hero" ) {
            // hero [X Y]: puts the hero with the focus there. Where is it on the screen (0.5: middle), and the middle of the game's view.
            Heroes * hero = Interface::GetFocusHeroes();
            if ( hero == nullptr ) {
                return "no hero";
            }
            if ( fheroes2::Point tile; input >> tile.x >> tile.y ) {
                hero->Move2Dest( Maps::GetIndexFromAbsPoint( tile ) );
                Interface::AdventureMap::Get().SetFocus( hero, false );
                Interface::AdventureMap::Get().setRedraw( Interface::REDRAW_ALL );
            }
            const Camera camera = hd_camera();
            const fheroes2::Point tile = hero->GetCenter();
            const fheroes2::Point shift = hero->getCurrentPixelOffset();
            const fheroes2::Point center = Interface::AdventureMap::Get().getGameArea().getCurrentCenterInPixels();
            float u = 0;
            float v = 0;
            float distance = 0;
            camera_project( camera, static_cast<float>( tile.x * 32 + 16 + shift.x ), static_cast<float>( tile.y * 32 + 16 + shift.y ), camera.tz, u, v, distance );
            std::ostringstream output;
            output << tile.x << " " << tile.y << " " << u << " " << v << " " << center.x << " " << center.y << " " << camera.tx << " " << camera.ty << " "
                   << hero->isMoveEnabled();
            return output.str();
        }
        if ( command == "learn" ) {
            // The hero with the focus gets this spell, and power for it.
            int32_t id = 0;
            input >> id;
            Heroes * hero = Interface::GetFocusHeroes();
            if ( hero == nullptr ) {
                return "no hero";
            }
            hero->SpellBookActivate();
            hero->AppendSpellToBook( Spell( id ), true );
            hero->SetSpellPoints( 900 );
            return "ok";
        }
        if ( command == "tile" ) {
            // What the parts of a tile are.
            fheroes2::Point position;
            input >> position.x >> position.y;
            const Maps::Tile & tile = world.getTile( position.x, position.y );
            std::ostringstream output;
            output << MP2::StringObject( tile.getMainObjectType() );
            const auto print = [&output]( const char * where, const Maps::ObjectPart & part ) {
                output << "; " << where << " uid " << part._uid << " layer " << static_cast<int>( part.layerType ) << " icn " << static_cast<int>( part.icnType ) << " "
                       << static_cast<int>( part.icnIndex );
            };
            for ( const auto & part : tile.getGroundObjectParts() ) {
                print( "ground", part );
            }
            print( "main", tile.getMainObjectPart() );
            for ( const auto & part : tile.getTopObjectParts() ) {
                print( "top", part );
            }
            return output.str();
        }
        if ( command == "cell" && hd2d::isBattleOn() ) {
            // Where a cell of the battlefield is on the screen.
            int32_t index = 0;
            input >> index;
            const fheroes2::Rect & cell = ::Battle::Board::GetCell( index )->GetPos();
            const fheroes2::Display & display = fheroes2::Display::instance();
            int32_t best = 1000000;
            fheroes2::Point result;
            for ( int32_t y = 0; y < display.height(); y += 4 ) {
                for ( int32_t x = 0; x < display.width(); x += 4 ) {
                    const fheroes2::Point point = hd2d::getBattleFieldPoint( { x, y } );
                    const int32_t distance = std::abs( point.x - cell.x - cell.width / 2 ) + std::abs( point.y - cell.y - cell.height / 2 );
                    if ( distance < best ) {
                        best = distance;
                        result = { x, y };
                    }
                }
            }
            return std::to_string( result.x ) + " " + std::to_string( result.y );
        }
        if ( command == "units" && ::Battle::Arena::GetBoard() != nullptr ) {
            std::ostringstream output;
            for ( const ::Battle::Cell & cell : *::Battle::Arena::GetBoard() ) {
                if ( const ::Battle::Unit * unit = cell.GetUnit(); unit != nullptr && unit->GetHeadIndex() == cell.GetIndex() ) {
                    output << unit->GetHeadIndex() << " " << unit->GetName() << " " << unit->GetCount() << "; ";
                }
            }
            return output.str();
        }
        return "unknown command";
    }
}

namespace
{
    // HD2D_BATTLE="desert|snow|swamp|wasteland|beach|lava|dirt|grass|water|abyss [trees] [number]" or "siege [race 0..5]" starts a battle first, HD2D_ARMY=ids of monsters
    // of both sides, HD2D_SPELL=id the only spell in the book.
    void startTestBattle( const std::string & what )
    {
        static const std::array<const char *, 10> names{ "desert", "snow", "swamp", "wasteland", "beach", "lava", "dirt", "grass", "water", "abyss" };
        static constexpr std::array<int, 10> grounds{ Maps::Ground::DESERT, Maps::Ground::SNOW, Maps::Ground::SWAMP, Maps::Ground::WASTELAND, Maps::Ground::BEACH,
                                                      Maps::Ground::LAVA,   Maps::Ground::DIRT, Maps::Ground::GRASS, Maps::Ground::WATER,     Maps::Ground::WATER };
        static constexpr std::array<int, 6> races{ Race::KNGT, Race::BARB, Race::SORC, Race::WRLK, Race::WZRD, Race::NECR };

        std::istringstream input( what );
        std::string name;
        input >> name;

        std::vector<int> monsters{ Monster::ARCHER, Monster::CAVALRY,  Monster::MAGE,  Monster::PHOENIX, Monster::OGRE,
                                   Monster::ORC,    Monster::SKELETON, Monster::LICH, Monster::GRIFFIN, Monster::BLACK_DRAGON };
        if ( const char * army = std::getenv( "HD2D_ARMY" ); army != nullptr ) {
            std::istringstream ids( army );
            for ( int & id : monsters ) {
                ids >> id;
            }
        }
        const auto fill = [&monsters]( Army & army, const size_t first ) {
            for ( size_t i = 0; i < 5; ++i ) {
                army.GetTroop( i )->Set( Monster( monsters[first + i] ), 7 + static_cast<uint32_t>( i ) * 13 );
            }
        };

        Settings::Get().setBattleAutoResolve( false );
        const PlayerColor color = Settings::Get().CurrentColor();
        // Some of them have a player already.
        const auto getFreeHero = []( int id ) {
            while ( world.GetHeroes( id )->GetColor() != PlayerColor::NONE ) {
                ++id;
            }
            return world.GetHeroes( id );
        };
        Heroes * attacker = getFreeHero( Heroes::LORDKILBURN );
        attacker->Recruit( color, { 0, 0 } );
        attacker->SpellBookActivate();
        const char * spell = std::getenv( "HD2D_SPELL" );
        for ( int32_t id = 1; id < Spell::SETEGUARDIAN; ++id ) {
            if ( spell == nullptr || id == std::atoi( spell ) ) {
                attacker->AppendSpellToBook( Spell( id ), true );
            }
        }
        attacker->SetSpellPoints( 900 );
        fill( attacker->GetArmy(), 0 );

        int32_t tileIndex = -1;
        if ( name == "siege" ) {
            int race = 0;
            input >> race;
            // The castles of a map may be random ones.
            bool isAnyRace = true;
            for ( int32_t i = 0; i < world.w() * world.h(); ++i ) {
                const Castle * castle = world.getCastleEntrance( Maps::GetPoint( i ) );
                if ( castle != nullptr && castle->GetRace() == races[race] && castle->GetColor() != color && castle->GetColor() != PlayerColor::NONE ) {
                    isAnyRace = false;
                }
            }
            for ( int32_t i = 0; i < world.w() * world.h() && tileIndex < 0; ++i ) {
                Castle * castle = world.getCastleEntrance( Maps::GetPoint( i ) );
                if ( castle == nullptr || ( castle->GetRace() != races[race] && !isAnyRace ) || castle->GetColor() == color || castle->GetColor() == PlayerColor::NONE ) {
                    continue;
                }
                world.GetKingdom( castle->GetColor() ).AddFundsResource( { 200, 200, 200, 200, 200, 200, 200000 } );
                for ( const uint32_t building : { BUILD_CASTLE, BUILD_MOAT, BUILD_LEFTTURRET, BUILD_RIGHTTURRET } ) {
                    castle->SetModes( Castle::ALLOW_TO_BUILD_TODAY );
                    castle->BuyBuilding( building );
                }
                fill( castle->GetArmy(), 5 );
                tileIndex = i;
                Battle::Loader( attacker->GetArmy(), castle->GetActualArmy(), tileIndex );
            }
            if ( tileIndex < 0 ) {
                hd::logf( "test: no enemy castle of race %d", race );
            }
            return;
        }

        std::string word;
        input >> word;
        const bool hasTrees = word == "trees";
        int number = 0;
        if ( hasTrees || word.empty() ) {
            input >> number;
        }
        else {
            number = std::stoi( word );
        }

        const size_t kind = static_cast<size_t>( std::find( names.begin(), names.end(), name ) - names.begin() );
        if ( kind == names.size() ) {
            return;
        }
        for ( int32_t i = 0; i < world.w() * world.h() && tileIndex < 0; ++i ) {
            if ( world.getTile( i ).GetGround() == grounds[kind] && Maps::hasNearbyObject( i, MP2::OBJ_TREES ) == hasTrees && number-- <= 0 ) {
                tileIndex = i;
            }
        }
        if ( tileIndex < 0 ) {
            // This map has none: make one.
            tileIndex = 5 * world.w() + 5 + std::max( number, 0 );
            world.getTile( tileIndex ).setTerrain( Maps::Ground::getTerrainStartImageIndex( grounds[kind] ), 0 );
        }
        if ( name == "abyss" ) {
            world.getTile( tileIndex ).setMainObjectType( MP2::OBJ_ABYSS );
        }

        Heroes * defender = getFreeHero( Heroes::CORLAGON );
        for ( const PlayerColor other : { PlayerColor::BLUE, PlayerColor::GREEN, PlayerColor::RED, PlayerColor::YELLOW, PlayerColor::ORANGE, PlayerColor::PURPLE } ) {
            if ( other != color && world.GetKingdom( other ).isPlay() ) {
                defender->Recruit( other, { 1, 1 } );
                break;
            }
        }
        fill( defender->GetArmy(), 5 );
        Battle::Loader( attacker->GetArmy(), defender->GetArmy(), tileIndex );
    }
}

namespace hd2d
{
    bool startTestMap();
    void openTestTown( const std::string & what );

    // HD2D_TOWN="race 0..5 [none|castle|all] [sea|boat]" opens a town of the map's first castle of this race.
    void openTestTown( const std::string & what )
    {
        static constexpr std::array<int, 6> races{ Race::KNGT, Race::BARB, Race::SORC, Race::WRLK, Race::WZRD, Race::NECR };
        std::istringstream input( what );
        size_t race = 0;
        std::string size;
        std::string sea;
        input >> race >> size >> sea;

        const PlayerColor color = Settings::Get().CurrentColor();
        for ( int32_t i = 0; i < world.w() * world.h(); ++i ) {
            Castle * castle = world.getCastleEntrance( Maps::GetPoint( i ) );
            if ( castle == nullptr || castle->GetRace() != races[race] ) {
                continue;
            }
            if ( castle->GetColor() != color ) {
                castle->ChangeColor( color );
                world.GetKingdom( color ).AddCastle( castle );
            }
            if ( !sea.empty() ) {
                Maps::Tile & tile = world.getTile( i + 2 * world.w() );
                tile.setTerrain( 0, 0 );
                if ( sea == "boat" ) {
                    tile.setBoat( Direction::RIGHT, color );
                }
            }
            world.GetKingdom( color ).AddFundsResource( { 900, 900, 900, 900, 900, 900, 900000 } );
            for ( int pass = 0; pass < 8 && size != "none"; ++pass ) {
                for ( int bit = 0; bit < 32; ++bit ) {
                    const uint32_t building = 1U << bit;
                    if ( building != BUILD_TENT && ( size != "castle" || building == BUILD_CASTLE ) ) {
                        castle->SetModes( Castle::ALLOW_TO_BUILD_TODAY );
                        castle->BuyBuilding( building );
                    }
                }
            }
            hd::logf( "test: town of race %d", static_cast<int>( race ) );
            Game::OpenCastleDialog( *castle );
            return;
        }
        hd::logf( "test: no castle of race %d", static_cast<int>( race ) );
    }

    // HD2D_MAP=file starts this map at once, against the computer.
    bool startTestMap()
    {
        const char * name = std::getenv( "HD2D_MAP" );
        if ( name == nullptr ) {
            return false;
        }

        Maps::FileInfo info;
        const bool isOwnFormat = std::strstr( name, ".fh2m" ) != nullptr;
        if ( !( isOwnFormat ? info.readResurrectionMap( name, false, fheroes2::getCurrentLanguage() ) : info.readMP2Map( name, false ) ) ) {
            hd::logf( "test: can't read the map %s", name );
            return false;
        }

        Settings & conf = Settings::Get();
        conf.SetGameType( Game::TYPE_STANDARD );
        conf.GetPlayers().Init( info );
        conf.setCurrentMapInfo( info );
        conf.GetPlayers().SetStartGame();
        const bool isLoaded = isOwnFormat ? world.loadResurrectionMap( info.filename ) : world.LoadMapMP2( info.filename, info.version == GameVersion::SUCCESSION_WARS );
        if ( const char * what = std::getenv( "HD2D_BATTLE" ); isLoaded && what != nullptr ) {
            conf.SetCurrentColor( Color::GetFirst( Players::HumanColors() ) );
            startTestBattle( what );
        }
        if ( const char * what = std::getenv( "HD2D_TOWN" ); isLoaded && what != nullptr ) {
            conf.SetCurrentColor( Color::GetFirst( Players::HumanColors() ) );
            openTestTown( what );
        }
        return isLoaded;
    }
}

#endif
