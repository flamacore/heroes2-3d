###########################################################################
#   fheroes2: https://github.com/ihhub/fheroes2                           #
#   Copyright (C) 2021 - 2025                                             #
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

ifndef FHEROES2_WITH_SYSTEM_SMACKER
CCFLAGS := $(CCFLAGS) -I../../thirdparty/libsmacker
endif

SOURCEDIR := ../../engine

# The 3D renderer
ifdef HD2D
HD2D_OBJECTS := $(patsubst %.cpp, hd2d_%.o, $(notdir $(wildcard ../../hd2d/*.cpp ../../thirdparty/imgui/*.cpp)))
ifdef HD2D_METAL
HD2D_OBJECTS := $(HD2D_OBJECTS) hd2d_MetalGl.o hd2d_MetalShader.o
endif
HD2D_FLAGS := -w -I$(SOURCEDIR) -I../../thirdparty -I../../thirdparty/khronos -I../../thirdparty/imgui
endif

.PHONY: all clean

all: libengine.a

libengine.a: $(notdir $(patsubst %.cpp, %.o, $(wildcard $(SOURCEDIR)/*.cpp))) $(HD2D_OBJECTS)
	$(AR) crvs $@ $^

%.o: $(SOURCEDIR)/%.cpp
	$(CXX) -c -MD $< $(CCFLAGS) $(CXXFLAGS) $(CPPFLAGS)

hd2d_%.o: ../../hd2d/%.cpp
	$(CXX) -c -MD -o $@ $< $(CCFLAGS) $(CXXFLAGS) $(CPPFLAGS) $(HD2D_FLAGS)

hd2d_%.o: ../../hd2d/apple/%.cpp
	$(CXX) -c -MD -o $@ $< $(CCFLAGS) $(CXXFLAGS) $(CPPFLAGS) $(HD2D_FLAGS)

hd2d_%.o: ../../hd2d/apple/%.mm
	$(CXX) -c -MD -o $@ $< -fobjc-arc $(CCFLAGS) $(CXXFLAGS) $(CPPFLAGS) $(HD2D_FLAGS)

hd2d_%.o: ../../thirdparty/imgui/%.cpp
	$(CXX) -c -MD -o $@ $< $(CCFLAGS) $(CXXFLAGS) $(CPPFLAGS) $(HD2D_FLAGS)

include $(wildcard *.d)

clean:
	-rm -f *.d *.o libengine.a
