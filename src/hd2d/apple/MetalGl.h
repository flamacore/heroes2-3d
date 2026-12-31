/*
 * MetalGl.h, from the Heroes3D Renderer
 *
 * Copyright (c) 2026 flamacore
 * License: MIT, see the file LICENSE
 */
// The OpenGL functions the renderer uses, implemented with Metal. For iOS, which has no sufficient OpenGL.
// Only what the renderer needs works, see HD_GL in gl.h
#pragma once
#include <cstdint>

namespace hd
{
/// Prepares rendering with the device of a CAMetalLayer. False if it is not sufficient
bool metal_start(void * layer);
/// Function loader for gl_init()
void * metal_function(const char * name);
/// Shows what glBlitFramebuffer() brought to framebuffer 0
void metal_present();
/// Whether that waits for the screen. An iPhone always does
void metal_vsync(bool on);
}
