#!/bin/sh
D=/home/claude/deps
g++ -std=c++17 -O2 -w src/main.cpp -o build/openroad_lin -I$D -I$D/bullet3/src $(sdl2-config --cflags) -L$D/bl-lin/src/BulletDynamics -L$D/bl-lin/src/BulletCollision -L$D/bl-lin/src/LinearMath -lBulletDynamics -lBulletCollision -lLinearMath $(sdl2-config --libs) -lGL
