# OpenRoad

A 3D snow off-road game with no score. Drive a pickup truck down a snowy road and collect gold coins.

![OpenRoad screenshot](screenshot.jpg)

![OpenSource screenshot](images.png)

## Download

[Openroad-Setup.exe](https://github.com/alperen1116/openroad/releases/latest/download/Openroad-Setup.exe)

Windows 10/11 and a GPU with OpenGL 3.3. Run the installer and start OpenRoad.

## Controls

| Key | Action |
|---|---|
| W / S or ↑ / ↓ | Throttle, brake |
| A / D or ← / → | Steer |
| Space | Handbrake |
| C | Camera |
| R | Reset truck |
| H | Headlights |
| F1 | Graphics quality |
| F / F11 | Fullscreen |
| Esc | Quit |

Gamepad: left stick steer, RT throttle, LT brake, A handbrake.

## Known issues

- The engine sound is synthesized and not realistic.
- The coin count is only shown in the window title.
- The rear dual wheels appear as a single tire.
- Limited testing on Windows. If something breaks, attach `openroad.log` to an issue.

## Source

The source code is on the [releases page](https://github.com/alperen1116/openroad/releases) as "Source code" for each version. C++17, SDL2, OpenGL 3.3, Bullet Physics, GLM.
