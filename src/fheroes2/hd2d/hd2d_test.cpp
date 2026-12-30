#if defined( HD2D ) && defined( HD2D_TEST )

// The game's side of the test driver (src/hd2d/test.cpp): what a command does or tells about the running game.

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>

#include "game.h"
#include "game_interface.h"
#include "heroes.h"
#include "interface_gamearea.h"
#include "kingdom.h"
#include "maps.h"
#include "maps_fileinfo.h"
#include "maps_tiles.h"
#include "players.h"
#include "scene.h"
#include "screen.h"
#include "settings.h"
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
            for ( int32_t i = 0; i < world.w() * world.h(); ++i ) {
                world.getTile( i ).ClearFog( Players::HumanColors() );
            }
            Interface::GameArea::updateMapFogDirections();
            Interface::AdventureMap::Get().setRedraw( Interface::REDRAW_ALL );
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
        return "unknown command";
    }
}

namespace hd2d
{
    // HD2D_MAP=file starts this map at once, against the computer.
    bool startTestMap()
    {
        const char * name = std::getenv( "HD2D_MAP" );
        if ( name == nullptr ) {
            return false;
        }

        Maps::FileInfo info;
        if ( !info.readMP2Map( name, false ) ) {
            hd::logf( "test: can't read the map %s", name );
            return false;
        }

        Settings & conf = Settings::Get();
        conf.SetGameType( Game::TYPE_STANDARD );
        conf.GetPlayers().Init( info );
        conf.setCurrentMapInfo( info );
        conf.GetPlayers().SetStartGame();
        return world.LoadMapMP2( info.filename, info.version == GameVersion::SUCCESSION_WARS );
    }
}

#endif
