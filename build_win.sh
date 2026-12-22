x86_64-w64-mingw32-windres icon.rc -O coff -o icon.o
#!/bin/sh
S=/home/claude/deps/SDL2-2.30.9/x86_64-w64-mingw32; D=/home/claude/deps
x86_64-w64-mingw32-g++ -std=c++17 -O2 -w src/main.cpp icon.o -o build/OpenRoad.exe -I$D -I$D/bullet3/src -I$S/include/SDL2 -Dmain=SDL_main -L$S/lib -L$D/bl-win/lib -lmingw32 -lSDL2main -lSDL2 -lBulletDynamics -lBulletCollision -lLinearMath -lopengl32 -mwindows -static-libgcc -static-libstdc++ -Wl,-Bstatic -lpthread -Wl,-Bdynamic
