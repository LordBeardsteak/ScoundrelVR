# ScoundrelVR: Star Wars Outlaws in VR

A free, unofficial VR mod for Star Wars Outlaws on PC. It uses OpenXR and changes no game files. You need your own copy of the game.

**Early release.** It has been played on one setup: Quest 3 through Virtual Desktop, Windows 10, RTX 5070 Ti, Steam version. Other OpenXR headsets and other graphics cards have not been tried.

## Features

- Full stereo 3D with head tracking, on foot, on speeders and in space
- First person through Kay's eyes, or third person
- Your weapon follows your right hand, and shots go where the barrel points
- Cockpit view in space, with the inside of the Trailblazer around you
- First person on speeders
- Motion controllers work as an Xbox controller, with rumble
- Alternate Eye Rendering (experimental) for a much higher framerate, see [Performance](#performance)
- HUD size and position, and a settings menu inside the headset
- Menus, films and loading screens on a big flat screen

## You need

- Star Wars Outlaws, game version **1.0.7.0**. The mod checks the game's code before it changes anything and leaves alone what it does not recognise, so 3D may not start on another version
- An NVIDIA RTX card with **DLSS or DLAA switched on in the game**. The mod gets its depth picture that way
- A PC VR headset with an OpenXR runtime
- A saved game. Start the game once without the mod if you have never played

## Install

1. Download `ScoundrelVR-v0.1.0.zip` from [Releases](../../releases).
2. Open the folder that holds `Outlaws.exe`. In Steam: right-click the game, Manage, Browse local files.
3. Unpack the zip there. `version.dll` and the `ScoundrelVR` folder must sit next to `Outlaws.exe`.
4. Start your headset link, then start the game the way you always do.

To uninstall, delete `version.dll` and the `ScoundrelVR` folder. To play without VR for a while, rename `version.dll`.

To update, unpack the new zip over the old one. Your settings are in `ScoundrelVR\ScoundrelVR.ini` and stay.

## Controls (Quest names)

| Quest | Xbox button |
|---|---|
| A, B, X, Y, both sticks, both triggers | The same |
| Right grip | LB (Nix) |
| Menu button | Menu |
| Left grip + right trigger | RB |
| Left grip + right stick | D-pad |
| Left grip + menu button | View (map) |
| **Menu button + right stick click** | **ScoundrelVR settings** |

In space, yaw is on the left stick and roll on the right. You can switch that back on the Ship page.

In the settings menu: a stick chooses and changes, A selects, the triggers change page, B saves and closes. Start with **Recentre view** on the View page.

## Performance

This game is very poorly optimised for VR, and this mod uses overlapping optimisation fixes to produce a smooth framerate.

**Alternate Eye Rendering (AER)** is an experimental extra, and the biggest of them. The game draws one eye at a time and the mod rebuilds the other from it. Together with [OFXR](#ofxr-optional) frame generation it allows for 90 fps in the headset on high-end systems. It is on by default. To compare or switch it off: settings menu, page FPS, "Draw one eye per picture".

If you need more speed, use a faster DLSS mode or lower the game's settings.

## OFXR (optional)

[OFXR Bridge](https://github.com/djules75/OFXR-Bridge) is a separate, free program by other people. It makes extra frames between the ones the game draws. ScoundrelVR works without it and does not include it. It is a beta, and it can add visual faults of its own around moving things.

**Set it up once**

1. Download the zip from the OFXR page and unpack all of it into a folder of its own, for example `Documents\OFXR`. Do not put it in the game folder.
2. Switch off the frame smoothing of your headset software: SSW in Virtual Desktop, ASW in Meta Link, Motion Smoothing in SteamVR.
3. Run `OFXRBridgeTray.exe` and choose **Enable** in its tray menu.
4. In its settings, set the multiplier to **2X**. ScoundrelVR was tested with 2X and the Hybrid method.

**Every time you play**

OFXR must be running and enabled **before** the game starts. Switching it on later does nothing until you restart the game.

ScoundrelVR can start it for you: open the settings in the headset, page Screen, and switch on "Start OFXR with the game". It works from the next start of the game. It looks in Downloads, Desktop and Documents for a folder with "ofxr" in its name. If yours is somewhere else, start OFXR yourself once before the game while this option is on, and ScoundrelVR remembers the place.

**Does it work?** The newest log in `ScoundrelVR\logs` says "OFXR is loaded". If it says "OFXR is not loaded", OFXR was not enabled before the game started.

Problems with OFXR itself belong on the OFXR page. If you see a visual fault, try without OFXR first, so you know which of the two it comes from.

## Known limits

**Alternate Eye Rendering, to be fixed**

- Flickering ghosting effect on some objects (spider webs, some lamps, occasional hard surfaces)
- The skybox can flicker, very rarely. Pausing and unpausing the game fixes it

**General**

- The camera lags behind the body on a speeder at high speed, so the holstered guns come into view
- HUD markers can trail a little when you turn your head quickly
- A large grey cube can float in space near Tatooine and Kijimi. It comes with the ship interior. Switching off "Whole ship interior" (page Interior) removes it
- Clouds can look cut off or flicker near planets
- A few pieces of the ship interior are missing
- One graphics card crash was seen in testing. Its cause was not found
- No hands or arms, no physical holsters or gadgets
- AMD and Intel cards are not supported

## If something goes wrong

- **Flat picture in the headset:** check that DLSS or DLAA is on in the game's graphics settings, and that "Whole game on flat screen" is off on the Screen page.
- **No VR at all:** check that `version.dll` is next to `Outlaws.exe`, and read `ScoundrelVR\ScoundrelVR_loader.log`.
- **An option switched itself off:** the mod does that when the game stopped soon after the option began. Switch it on again in the settings.
- **Your antivirus complains:** the mod loads into the game through `version.dll`, which some scanners dislike. The full source is here, so you can build it yourself.
- **Anything else:** open an [issue](../../issues), say what was on screen, and attach the newest `.log` file from `ScoundrelVR\logs`. It lists your PC, the game's graphics settings and the loaded DLLs. Your Windows user name is taken out, but have a look before you post it.

## Building

On Linux or WSL with git, cmake and `g++-mingw-w64-x86-64-posix`:

```
bash build.sh release
```

This makes `dist/ScoundrelVR.dll` and `dist/version.dll`. How the mod works inside is in [docs/ENGINE_NOTES.md](docs/ENGINE_NOTES.md).

## Credits and legal

- Alternate Eye Rendering is based on CyberpunkVRPort by dariulone (MIT)
- Hooks: MinHook by Tsuda Kageyu, with HDE by Vyacheslav Patkov (BSD)
- OpenXR loader by Khronos (Apache 2.0), JsonCpp, NVIDIA Streamline headers (MIT)
- AvatarVR by andyalpa showed what is possible in this engine. None of its code is used

Licence texts are in [licenses](licenses). ScoundrelVR itself is under the [MIT licence](LICENSE).

This is a free fan project. It is not made, supported or approved by Ubisoft, Massive Entertainment, Lucasfilm or Disney. It contains no game files and does not touch the game's copy protection.
