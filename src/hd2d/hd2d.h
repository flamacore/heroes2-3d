// The 3D renderer of Heroes3D (https://github.com/flamacore/heroes3-hd2d) as a part of fheroes2: what all of its files share.
// The game keeps running its own code and its own picture; what is in sight is handed over (scene.h) and drawn with OpenGL (gl.h)
// by a thread of its own. hd2d_api.h is all that the rest of fheroes2 sees of it.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
struct SDL_Window;
namespace hd {

using ::logf; // (the logarithm)
void logf(const char* fmt, ...);
#define LOGONCE(...) do { static int n_ = 0; if (n_++ < 3) logf(__VA_ARGS__); } while (0)

extern std::string g_dir;  // the program's folder, with the trailing backslash (Windows): h3rt.exe and what it needs
extern std::string g_own;  // where our settings and logs go: fheroes2's own folder for that
extern bool g_test;        // HD2D_TEST: on a desktop nobody sees, no sound, the mouse left alone; a pipe takes commands (test.cpp)
extern const bool g_mobile; // a phone or a tablet: what is too much for it is off
extern SDL_Window* g_window;
constexpr const char* NAME = "Heroes2 3D";

void test_init();                               // test.cpp, only in test builds
std::string test_game(const std::string& line); // the game's side of it: fheroes2/hd2d/hd2d_test.cpp
}
