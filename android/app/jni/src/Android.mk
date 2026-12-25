LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := main

LOCAL_C_INCLUDES := $(LOCAL_PATH)/../SDL/include $(LOCAL_PATH)/../bullet3/src $(LOCAL_PATH)/../glm

# Bullet Physics (all sources of the three libraries the game uses)
BULLET_SRC := $(shell find $(LOCAL_PATH)/../bullet3/src/LinearMath $(LOCAL_PATH)/../bullet3/src/BulletCollision $(LOCAL_PATH)/../bullet3/src/BulletDynamics -name '*.cpp')

LOCAL_SRC_FILES := main.cpp $(patsubst $(LOCAL_PATH)/%,%,$(BULLET_SRC))

LOCAL_CPPFLAGS := -std=c++17 -O2 -w -fexceptions -frtti -DOR_GLES
LOCAL_CFLAGS := -O2 -w

LOCAL_SHARED_LIBRARIES := SDL2

LOCAL_LDLIBS := -lGLESv3 -lOpenSLES -llog -landroid

include $(BUILD_SHARED_LIBRARY)
