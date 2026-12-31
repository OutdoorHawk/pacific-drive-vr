# Pacific Drive VR

Motion controls for Pacific Drive in VR, built on top of [UEVR](https://github.com/praydog/UEVR) 1.05 and the [keton/pacific-drive-uevr](https://github.com/keton/pacific-drive-uevr) v0.4.2 profile.

> **Made for Valve Steam Frame.** This is the only headset the mod has been tried on. Other headsets and controllers are untested and may not work.

## Features

- Hands that grab the steering wheel, ignition key, stalks and gear lever.
- Car doors and trunk that open with a pull of the hand.
- Tools and items held in the right hand and aimed with it.
- Laser pointers for screens and panels in the car.
- Game menus and HUD that stay in place instead of sticking to your face.
- VR that turns on by itself when you press Play in Steam.

## In action

### In the car

| Steering with your hands | Turning the ignition key |
|:---:|:---:|
| ![Steering with your hands](docs/media/driving.gif) | ![Turning the ignition key](docs/media/ignition.gif) |

| Moving the gear lever | Switching the wipers with the stalk |
|:---:|:---:|
| ![Moving the gear lever](docs/media/gear-lever.gif) | ![Switching the wipers with the stalk](docs/media/wipers.gif) |

| Pulling the door open and getting in | Pointing at the map |
|:---:|:---:|
| ![Pulling the door open and getting in](docs/media/door.gif) | ![Pointing at the map](docs/media/map.gif) |

### Tools and items

| Switching tools in the right hand | Breaking a door with the impact hammer |
|:---:|:---:|
| ![Switching tools in the right hand](docs/media/tools.gif) | ![Breaking a door with the impact hammer](docs/media/hammer.gif) |

| Repairing the car with putty | Cutting up a wreck with the scrapper |
|:---:|:---:|
| ![Repairing the car with putty](docs/media/repair.gif) | ![Cutting up a wreck with the scrapper](docs/media/salvage.gif) |

## Requirements

- Pacific Drive on Steam, Windows, SteamVR.
- Valve Steam Frame.
- [.NET 6 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/6.0) for UEVR.

## Installation

1. Unpack `PacificDriveVR-<version>.zip` into a folder where it will stay.
2. Close the game and SteamVR, then run `Install.cmd`. It downloads UEVR 1.05 from GitHub, sets it to OpenXR, and installs the mod and the Steam Frame bindings.
3. In Steam, open Pacific Drive → Properties → General → Launch options and paste the line shown by the installer:

```
"<mod folder>\Start-VR.cmd" %command%
```

4. Turn off driving camera assist in the game settings.

Press Play in Steam as usual. VR turns on 10 seconds after the game window appears. If SteamVR is not running, the game stays on the monitor and VR turns on once the headset connects.

- Longer delay: `"<mod folder>\Start-VR.cmd" -delay 30 %command%`
- Play without VR: remove the line from the launch options.
- Update: unpack the new version over the old one and run `Install.cmd` again. Your settings are kept.
- Uninstall: run `Uninstall.cmd` and clear the launch options.

## Controls

### In the car

| Action | How |
|---|---|
| Steer | Bring one or both hands to the rim and hold grip |
| Throttle, brake | Right trigger, left trigger |
| Start the engine | Grab the key with grip, turn it clockwise and hold while the starter cranks |
| Stop the engine | Turn the key back |
| Headlights, wipers | Grab the stalk with grip and move it up or down |
| Gear lever | Grab with grip, pull for Drive, push for Park |
| Doors, trunk | Put your hand on the door or point at it, hold grip and move it the way the door goes: outwards to open, inwards to close. From outside that is pull to open and push to close, from the seat push to open and pull to close. At the open doorway pull towards you to get in |
| Screens, panels, getting in and out | Point and press the bumper of the same hand |
| Hood | Bumper |

Grip takes whatever is closest to the hand. A short vibration means a key, stalk or lever is selected rather than the wheel.

### On foot

The right hand does everything: highlighting, interaction (right bumper), tools, scanner, kicking, throwing and placing items.

### Buttons

| Button | Action |
|---|---|
| Left `view`, short press | Inventory |
| Left `view`, hold for 1 second | Recenter the view and reset the height |
| Left `view`, hold for over 2 seconds | Long Select in the game: radio, journal links, quest list |
| Right `menu` | Pause |

The other buttons match an Xbox gamepad, with the bumpers as LB and RB.

## Settings

Open the UEVR menu with Insert or by clicking both sticks, then find the `Pacific Drive VR` window. In the headset, point a controller at it, press with the trigger and scroll with the stick.

You can adjust hand tilt and offset, ray length, wheel lock, grab distances, door pull distance, vibration, HUD behaviour and the position of every held item. Doors and controls can be switched back to the bumper, and aiming on foot back to the head.

The settings window is currently in Russian only.

## Building

You need Visual Studio 2022 Build Tools with C++.

```powershell
.\tools\Build-Plugin.ps1
.\tools\Build-Package.ps1 -Version v0.3.0
```

The first command builds the plugin and copies it to `mod/profile/plugins`, the second one puts the package into `dist/`.

| Folder | Contents |
|---|---|
| `plugin/` | UEVR plugin source, based on keton/pacific-drive-uevr |
| `mod/profile/` | UEVR profile and the built plugin |
| `mod/scripts/` | Head aiming in the car |
| `mod/steamvr/` | Steam Frame controller bindings |
| `tools/` | Installation, build and measurement scripts |

Tests: build the `motion_tests` target and run `build/Release/motion_tests.exe`. For the Lua script, run `lua mod/tests/simulate.lua 1 -1 120 0` with Lua 5.4.

## Credits

- [praydog](https://github.com/praydog) – UEVR
- [keton](https://github.com/keton) – the original Pacific Drive profile and plugin

## License

[MIT](LICENSE). The original work is copyright keton, the changes are copyright OutdoorHawk. UEVR is downloaded separately and has its own terms.

This is an unofficial fan project, not affiliated with the developers of Pacific Drive or with Valve.
