# Heroes2 3D

This is [fheroes2](https://github.com/ihhub/fheroes2), the free engine for _Heroes of Might and Magic II_, with a 3D renderer. The rules, the AI, the maps
and your saves are fheroes2's. So is the art: every creature, hero and town is still the picture its artists painted, but now it stands in a scene with
sunlight, shadows and moving water.

## Thank you

This wouldn't exist without the **[fheroes2 team](https://github.com/ihhub/fheroes2/graphs/contributors)**. They rebuilt the whole engine of a game from 1996, fixed
its bugs, taught its AI to play and made an editor for it, all of it for free. If you like this fork, [support them](https://www.patreon.com/fheroes2) and not me.

This is my own fan project. They didn't make it and don't endorse it, so please bring the bugs of the 3D picture to me and not to them.

## Installation

**Windows:**

1. Download **[heroes2-3d.zip](https://github.com/flamacore/heroes2-3d/releases/latest/download/heroes2-3d.zip)** and unpack it into a folder of its own, or over an fheroes2 you already have.
2. It needs the original game. Run `extract_homm2_resources.bat`: it finds your copy (from GOG, for example) and takes what it needs. Or copy the folders `ANIM`,
   `DATA`, `MAPS` and `MUSIC` over yourself. Without the game, `download_demo_version.bat` gets the free demo.
3. Start `fheroes2.exe`.

Windows may say that it protected your PC, because I don't pay for a certificate to sign the file. Click *More info*, then *Run anyway*. If a DLL is missing, install
[Microsoft's Visual C++ package](https://aka.ms/vs/17/release/vc_redist.x64.exe).

**DLSS and FSR** are optional. Press **Ctrl+O** in the game and click the button at the top; it gets the files from NVIDIA or AMD.

**Everything else** has the same 3D picture, but no ray tracing, DLSS or FSR:

| | |
|---|---|
| Linux | [x86-64](https://github.com/flamacore/heroes2-3d/releases/latest/download/heroes2-3d-linux-x86-64.zip) or [ARM64](https://github.com/flamacore/heroes2-3d/releases/latest/download/heroes2-3d-linux-arm64.zip). Unpack it, then run `bash script/linux/install_sdl2.sh` and `./extract_homm2_resources.sh` in it. |
| Mac | [The app](https://github.com/flamacore/heroes2-3d/releases/latest/download/heroes2-3d-mac-intel.zip) for macOS 15 or later. It is for Intel, but Macs with Apple chips run it too, with Apple's Rosetta. One made for Apple chips is on the page of the [newest build](https://github.com/flamacore/heroes2-3d/releases/tag/newest) as soon as GitHub has such a Mac free to build it. First run `./extract_homm2_resources_for_app_bundle.sh` in the unpacked folder. I can't sign the app for Apple, so you have to allow the first start under *System Settings > Privacy & Security*. |
| Android | [The zip with the app](https://github.com/flamacore/heroes2-3d/releases/latest/download/heroes2-3d-android.zip). [This](../docs/README_android.md) explains how the game's files get onto the phone. Uninstall version 0.2.0 or the original fheroes2 first, because they are signed with another key. This deletes its saves, so copy them away if you want to keep them. From 0.2.1 on, a new version installs over the old one. |
| iPhone, iPad | No download, because Apple wants every app signed. With a Mac you can [build it yourself](../docs/DEVELOPMENT.md#ios). |
| Windows, 32-bit | [This zip](https://github.com/flamacore/heroes2-3d/releases/latest/download/heroes2-3d-windows-32bit.zip), over the game's folders as above. |

I have tested Windows and Linux. The Mac version has only run on GitHub's own Macs, where its pictures look right, and the Android one on a single phone with an Adreno 750. If you try another,
[tell me](https://github.com/flamacore/heroes2-3d/issues) how it went. GitHub also builds all of them after every change, [here](https://github.com/flamacore/heroes2-3d/releases/); nobody has tested those. The builds for the
PS Vita, the Switch and the browser are fheroes2 as it is, without 3D.

> [!IMPORTANT]
> **AI Disclosure:** No generative AI model was used in any process. I actually have rejected a few pull requests that have added AI upscaling. Shaders & tech art work is my own (which is the whole thing here). I have 15+ years of experience in the industry and counting. It's a little bit disheartening to see my own work labelled AI. I of course use Claude to help me code & especially handle boilerplate code like deep engine hooks or just copying my shaders that have existed long before AI has to the project. I also use it for Matrix math for the camera for example but what it needs definitely comes from me. Nothing is designed by AI. Everything is solely my design, my intention and my art direction. Like it or not, that's another discussion but know that every bit there is intention. Not AI dark magic.

## What it looks like

<p align="center">
  <img src="media/before-after.webp" width="820" alt="A coast with volcanoes, first as fheroes2 draws it, then in 3D">
</p>

The map has real perspective, hills with shadows, ground with bumps and hollows, a sea with waves, whirlpools and reflections, and volcanoes that smoke. Slow, rolling smoke covers
what you haven't explored, or a starry sky if you prefer that. Battles take place in a field with trees and rocks around it, and sieges in front of a real castle that breaks as you
shoot at it. Towns fill the whole screen, and late in the week it gets dark and the windows light up. Ray tracing adds softer shadows, bounced light and better reflections if your card can do it.

| <img src="media/town.webp" width="400" alt="A Knight's town in the evening, with lit windows"> | <img src="media/siege.webp" width="400" alt="A siege: an army before the walls and towers of a castle"> |
|:---:|:---:|
| <img src="media/battle.webp" width="400" alt="A battle on volcanic ground, a phoenix lights what stands around it"> | <img src="media/coast.webp" width="400" alt="A castle on an island, with the sea around it"> |

You can change nearly all of it while you play. **Ctrl+O** opens the settings: pick one of five presets, or set the sun, the water, the smoke and the camera yourself.

The creatures, heroes, buildings, spells and the interface are the game's own pictures. What had no picture, or only a flat one, is made in code: the trees and rocks around
a battlefield, the land around a town, the relief of the ground, the siege castles, the water, the smoke and the weather. No art was made or upscaled by AI.

## Recent changes

- On phones and tablets a **3D** button beside the minimap and in the towns opens the settings.
- The Android app draws the sea on phones with Qualcomm's Adreno graphics, and it is compiled with optimisation now, so the game loads faster.
- The 3D picture is no longer for 64-bit Windows only. It is on Linux, Macs, Android, iPhones and 32-bit Windows, too.
- On a touch screen, pinch to zoom, and turn a battle with two fingers.
- OpenGL 4.1 is enough now instead of 4.6, so older graphics cards can do it as well.
- Battlefields fade into haze at their ends instead of stopping at a hard edge.
- With *Movement Area* on in the battle settings, an enemy's reach is red and your own creature's is blue.
- The land around a battlefield no longer repeats bits of the pits and ridges on it.
- The mouse pointer is an arrow while the 3D settings are open.
- If the graphics card can't do it, a message says so, once. On laptops with two cards the game asks for the faster one.

The first version brought:

- The adventure map in 3D: perspective, relief, a sun that follows the week, shadows, water with waves and foam, lava, volcanoes, windmills that turn, whirlpools.
- Battles in 3D on every kind of ground, at sea and under water, with the spells, and sieges of all six castles with walls, towers, moat and bridge.
- All six towns, painted buildings with depth, lit windows in the evening, birds, snow and embers in the air.
- Ray tracing, DLSS and AMD FSR, five graphics presets and more than 100 settings.
- Once a week this fork takes over what is new in fheroes2.

## Credits

- _Heroes of Might and Magic II_ was made by New World Computing and published by The 3DO Company in 1996. [fheroes2](https://github.com/ihhub/fheroes2) is by its [contributors](https://github.com/ihhub/fheroes2/graphs/contributors).
- The renderer comes from [Heroes3D](https://github.com/flamacore/heroes3-hd2d), my renderer for _Heroes III_. [nomenon](https://github.com/nomenon) added AMD FSR and the art filters there, and
  [Hellmanor](https://github.com/Hellmanor) the presets, the smoother animations, the map borders and the frame rate settings.
- It uses [Dear ImGui](https://github.com/ocornut/imgui) (Omar Cornut), [stb](https://github.com/nothings/stb) (Sean Barrett), the OpenGL headers of the [Khronos Group](https://github.com/KhronosGroup/OpenGL-Registry) and the NVIDIA DLSS / NGX SDK.

## Requirements

- Windows 10 or 11 or Linux with OpenGL 4.1, a Mac with macOS 15, an Android device with OpenGL ES 3.2, or an iPhone or iPad with iOS 16.2. If yours can't do it, the game looks as it does in fheroes2.
- Ray tracing is only in the 64-bit Windows version. It needs an NVIDIA RTX 20 series, an AMD RX 6000 or anything later from those two. On Intel it stays off. DLSS needs an RTX card. FSR works on the others.
- Integrated graphics are slow. If it stutters, turn off *Ray tracing* first, then lower *3D resolution* or let it follow your frame rate, or pick the preset *Classic HD*.

## Keys

| Key | |
|---|---|
| **Ctrl+O** | all settings of the 3D picture; also under *System Options > Graphics* |
| **Ctrl+Shift+O** | switches between the original picture and the 3D one |
| **Ctrl+Shift+F** | what covers the unexplored: smoke, stars or plain black |
| **Ctrl+Shift+R** | reveals the whole map, for testing |
| **F4** | full screen and back |
| **Mouse wheel** | zoom, on the map and in battles |
| **Middle mouse button** | turns the view in battles; twice puts it back |
| **F11** | screenshot |

On a touch screen: pinch to zoom, move two fingers to turn the view in battles, and hold one finger while you tap with another for a right click. The **3D** button beside the minimap opens the settings; it is in the towns as well.

## Good to know

- Close up you see the pixels of the original pictures, and towns only move a little, because they are paintings with depth.
- The editor, *View World* and the campaign's own screens look as they do in fheroes2.

If something breaks, open an [issue](https://github.com/flamacore/heroes2-3d/issues) with your graphics card, a screenshot, and `heroes2-3d.log`, `h3rt.log` and `heroes2-3d.ini` from
`%APPDATA%\fheroes2`. The logs contain the path of the game's folder, which may include your Windows user name.

To build it, follow [fheroes2's guide](../docs/DEVELOPMENT.md). On Windows choose *Release-SDL2*. The renderer is in `src/hd2d`, what it gets from the game in `src/fheroes2/hd2d`.

## Legal

You need your own copy of the game or its demo. No files of the game are in this repository or its downloads, and neither are NVIDIA's or AMD's DLLs. This project is not affiliated with or endorsed by Ubisoft, the fheroes2
team or anyone named above. _Heroes of Might and Magic_ is a trademark of Ubisoft Entertainment; NVIDIA, DLSS and RTX are trademarks of NVIDIA Corporation. The source code is under the
[GNU General Public License v2](../LICENSE), as fheroes2 is; `h3rt.exe` in the download is a program of its own, under the [MIT licence](https://github.com/flamacore/heroes3-hd2d/blob/main/helper/LICENSE).

My other old games: [Heroes III](https://github.com/flamacore/heroes3-hd2d), [Median XL](https://github.com/flamacore/d2gl-mxl-hd),
[Red Alert 2](https://github.com/flamacore/redalert2-recomp-hd), [Cossacks](https://github.com/flamacore/cossacks-hd), [Populous: The Beginning](https://github.com/flamacore/poptb-hd),
[Unreal Tournament](https://github.com/flamacore/ut-rtx), [Space Cadet](https://github.com/flamacore/space-cadet-hd) and [Theme Park World](https://github.com/flamacore/tpw-rtx).
