#!/bin/sh
# Downloads SDL2, Bullet Physics and GLM into app/jni (they are not stored in this repository).
set -e
cd "$(dirname "$0")/app/jni"
[ -d SDL ] || git clone --depth 1 --branch release-2.30.9 https://github.com/libsdl-org/SDL SDL
[ -d bullet3 ] || git clone --depth 1 --branch 3.25 https://github.com/bulletphysics/bullet3 bullet3
[ -d glm ] || git clone --depth 1 --branch 1.0.0 https://github.com/g-truc/glm glm
rm -rf SDL/.git bullet3/.git glm/.git
