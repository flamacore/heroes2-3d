// What the game's own side (src/fheroes2/hd2d) hangs into the renderer's.
#pragma once
#include "scene.h"
union SDL_Event;
namespace hd {
struct Host {
	std::function<void()> redraw; // the 3D picture was switched on or off: the game has to draw its screen again
	std::function<void()> reveal; // all of the map is to be seen: for testing
	std::function<void(std::vector<uint32_t>&, int, int)> arrange; // a battle or a town is on: the game's picture gets another layout, the interface at the edges, the key colour elsewhere
	std::function<bool(SDL_Event&, int, int)> mouse; // the mouse at a point of our picture: may change it to where the game has what's there; true: it was the camera's
};
extern Host g_host;
bool test_event(const SDL_Event& e);        // test.cpp
bool menu_event(const SDL_Event& e, int x, int y);
bool battle_drag(const SDL_Event& e, int x, int y); // battle.cpp: the camera's
void battle_turn(float dx, float dy, float zoom); // by pixels of the game's picture, and closer by that factor
}
