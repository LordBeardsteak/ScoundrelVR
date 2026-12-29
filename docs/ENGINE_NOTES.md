# Engine notes

For Star Wars Outlaws 1.0.7.0 (build stamp 0x684de875). Addresses are offsets from the start of `Outlaws.exe`. The mod compares the first bytes at every address with what it expects, and leaves a function alone when they differ.

## How a picture is made

- `version.dll` is the loader. It passes every call on to Windows and loads `OutlawsVR\OutlawsVR.dll`. If there are files called `OutlawsVR_Test<N>.dll`, the highest number wins.
- The camera of the main view is swapped for the camera of one eye, and put back afterwards. The game's own camera stays in third person, so aiming and missions work as always.
- **Both eyes drawn:** two engine ticks make a pair, a long one for the first eye and 1 ms for the second.
- **Alternate Eye Rendering ("one eye per picture" in the menu and the source):** the eyes take turns. The other one is rebuilt from the picture, its depth and that eye's own last picture (`osr.h`).
- Depth and motion come from the tags that the game gives to NVIDIA Streamline. That is why DLSS or DLAA must be on.

## The HUD on its own (`apart.h`)

The game draws its interface into a layer of its own and lays it over the picture in the last step, `ToneMap` below. That function takes two optional extra targets as arguments 8 and 9: the interface alone with its cover, and the picture without the interface. The game fills them only for its own frame generation. The mod fills them with textures made by the game's own function (`HoldTexture`), rebuilds the other eye from the picture without the interface, and lays the interface on top.

## Source files

| File | Job |
|---|---|
| `mod.cpp` | Start, Streamline and Present hooks |
| `cam.h` | Table of engine functions, eye pairs, camera |
| `osr.h`, `apart.h` | Alternate Eye Rendering, HUD on its own |
| `xr.h`, `menu.h`, `hud.h`, `pad.h` | Headset, settings menu, HUD, controllers |
| `gun.h`, `ship.h`, `room.h`, `ride.h`, `phys.h` | Weapon, cockpit, ship interior, speeder, vehicle depth |
| `see.h`, `start.h`, `ofx.h` | What is drawn and in how much detail, start screens, OFXR |
| `watch.h`, `hang.h`, `shot.h`, `probe.h`, `log.h` | Picture check, stuck graphics card, pictures, log |

World: Y is up, 1 unit is 1 metre. Matrices are row vectors: right, up, forward, position.

`dev=1` under `[vr]` in `OutlawsVR.ini` shows test options in the menu and saves pictures and more diagnostics.

`data/ship_interior.txt` lists names and places of the pieces of the parked ship. It holds no models. The game makes the pieces itself from its own files.

## Engine functions

| Name | Offset |
|---|---|
| StartFrame | `0x1CDE560` |
| CameraBuild | `0x1CFCF20` |
| CameraCopy | `0xA34DD0` |
| SetMatrix | `0xA53F20` |
| SetFov | `0xA53E70` |
| SetAspect | `0xA53D40` |
| SetOffset | `0xA54000` |
| SetCameras | `0xA53D60` |
| HideUpdate | `0x2F21310` |
| BoneMatrix | `0x3303DA0` |
| SetNearFar | `0xA54330` |
| BarsOption | `0x366F820` |
| BarsSetter | `0x3822F70` |
| FrameTimer | `0xD192E0` |
| WeaponVisual | `0x4A89AF0` |
| WeaponMuzzle | `0x494DFF0` |
| ObjectRebuild | `0x4E3740` |
| ObjectMoved | `0x460870` |
| IsPlayer | `0x2602B20` |
| WeaponUpdate | `0x4A97DC0` |
| CameraDerived | `0xA43A00` |
| DepthOfField | `0x19272A0` |
| WeaponHeld | `0x332CA10` |
| ShipCamera | `0x440E010` |
| AgentRegistry | `0x2547FF0` |
| VisualType | `0x21F9190` |
| AgentPart | `0x21DC400` |
| PlayerHidden | `0x366FC60` |
| UiWalk | `0x1C60ED0` |
| UiFlush | `0x1C60F70` |
| UiPlace | `0x1C86BE0` |
| HudRect | `0x4ABA400` |
| SafeRect | `0x4ABF430` |
| UiMargins | `0x2EE7340` |
| PhysicsUpdate | `0x5E0660` |
| PhysicsBefore | `0x1074590` |
| PhysicsAfter | `0x1074670` |
| StageWaiting | `0x30D4E70` |
| StageCanLoad | `0x30D4A20` |
| StageNow | `0x30D4AB0` |
| StageNext | `0x311D0C0` |
| SpawnProp | `0x3AFBA0` |
| SetObjMatrix | `0x4D3810` |
| Release | `0xC6D840` |
| StreamIn | `0x439A60` |
| SceneAdd | `0x1C57300` |
| SceneRemove | `0x1CB8D30` |
| GridInsert | `0x5419B0` |
| ObjectShow | `0x3C62E0` |
| HoldTexture | `0x1A34660` |
| ToneMap | `0x1912F40` |
