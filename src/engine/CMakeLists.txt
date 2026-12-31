###########################################################################
#   fheroes2: https://github.com/ihhub/fheroes2                           #
#   Copyright (C) 2022 - 2025                                             #
#                                                                         #
#   This program is free software; you can redistribute it and/or modify  #
#   it under the terms of the GNU General Public License as published by  #
#   the Free Software Foundation; either version 2 of the License, or     #
#   (at your option) any later version.                                   #
#                                                                         #
#   This program is distributed in the hope that it will be useful,       #
#   but WITHOUT ANY WARRANTY; without even the implied warranty of        #
#   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         #
#   GNU General Public License for more details.                          #
#                                                                         #
#   You should have received a copy of the GNU General Public License     #
#   along with this program; if not, write to the                         #
#   Free Software Foundation, Inc.,                                       #
#   59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.             #
###########################################################################

file(GLOB_RECURSE LIBENGINE_SOURCES CONFIGURE_DEPENDS *.cpp)

add_compile_options("$<$<COMPILE_LANG_AND_ID:C,AppleClang,Clang,GNU>:${GNU_CC_WARN_OPTS}>")
add_compile_options("$<$<COMPILE_LANG_AND_ID:CXX,AppleClang,Clang,GNU>:${GNU_CXX_WARN_OPTS}>")
add_compile_options("$<$<OR:$<COMPILE_LANG_AND_ID:C,MSVC>,$<COMPILE_LANG_AND_ID:CXX,MSVC>>:${MSVC_CC_WARN_OPTS}>")

# The 3D renderer
option(ENABLE_3D "Build the 3D renderer (needs OpenGL 4.1, OpenGL ES 3.2 or Metal)" ON)
if(ENABLE_3D)
	file(GLOB HD2D_SOURCES CONFIGURE_DEPENDS ../hd2d/*.cpp ../thirdparty/imgui/*.cpp)
	set_source_files_properties(${HD2D_SOURCES} PROPERTIES
		COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/W0,-w>"
		INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty;${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty/khronos;${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty/imgui"
		)
	if(APPLE)
		set_source_files_properties(../hd2d/apple/MetalGl.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-xobjective-c++;-fobjc-arc")
		set_source_files_properties(../hd2d/apple/MetalShader.cpp PROPERTIES COMPILE_OPTIONS "-w")
		list(APPEND HD2D_SOURCES ../hd2d/apple/MetalGl.mm ../hd2d/apple/MetalShader.cpp)
	endif(APPLE)
endif(ENABLE_3D)

add_library(engine STATIC ${LIBENGINE_SOURCES} ${HD2D_SOURCES})

if(ENABLE_3D)
	target_compile_definitions(engine PUBLIC HD2D)
	target_include_directories(engine SYSTEM PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../hd2d>)
	if(WIN32)
		target_link_libraries(engine opengl32 gdi32 user32 winmm ole32)
	endif(WIN32)
	if(APPLE)
		target_link_libraries(engine "-framework Metal" "-framework QuartzCore" "-framework Foundation")
	endif(APPLE)
endif(ENABLE_3D)

target_compile_definitions(
	engine
	PRIVATE
	# MSVC: suppress deprecation warnings
	$<$<OR:$<COMPILE_LANG_AND_ID:C,MSVC>,$<COMPILE_LANG_AND_ID:CXX,MSVC>>:_CRT_SECURE_NO_WARNINGS>
	$<$<CONFIG:Debug>:WITH_DEBUG>
	$<$<BOOL:${ENABLE_IMAGE}>:WITH_IMAGE>
	$<$<BOOL:${MACOS_APP_BUNDLE}>:MACOS_APP_BUNDLE>
	)

target_include_directories(
	engine
	PUBLIC
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
	)

target_link_libraries(
	engine
	smacker
	${USE_SDL_VERSION}::${USE_SDL_VERSION}
	${USE_SDL_VERSION}_mixer::${USE_SDL_VERSION}_mixer
	$<$<BOOL:${ENABLE_IMAGE}>:${USE_SDL_VERSION}_image::${USE_SDL_VERSION}_image>
	$<$<BOOL:${ENABLE_IMAGE}>:PNG::PNG>
	Threads::Threads
	ZLIB::ZLIB
	)
