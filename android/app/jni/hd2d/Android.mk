###########################################################################
#   fheroes2: https://github.com/ihhub/fheroes2                           #
#   Copyright (C) 2026                                                    #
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

LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

# Mitigate the issue with Windows command line size limit
LOCAL_SHORT_COMMANDS := true

# The 3D renderer
HD2D_SRC_DIR := $(LOCAL_PATH)/../../../../src/hd2d
HD2D_THIRDPARTY_DIR := $(LOCAL_PATH)/../../../../src/thirdparty

LOCAL_MODULE := hd2d
LOCAL_C_INCLUDES := \
    $(HD2D_SRC_DIR)/../engine \
    $(HD2D_THIRDPARTY_DIR) \
    $(HD2D_THIRDPARTY_DIR)/khronos \
    $(HD2D_THIRDPARTY_DIR)/imgui
LOCAL_SRC_FILES := \
    $(wildcard $(HD2D_SRC_DIR)/*.cpp) \
    $(wildcard $(HD2D_THIRDPARTY_DIR)/imgui/*.cpp)
LOCAL_SHARED_LIBRARIES := SDL2
LOCAL_CFLAGS := -DHD2D -O2 -w
LOCAL_CPP_FEATURES := exceptions rtti
LOCAL_CPPFLAGS := -std=c++17
# Its headers count as a system's: no warnings
LOCAL_EXPORT_CFLAGS := -DHD2D -isystem $(HD2D_SRC_DIR)

include $(BUILD_STATIC_LIBRARY)
