Unofficial modding done to the bsnes-hd beta 10.6 RetroArch core on Windows to allow different aspect ratios (4:3, 16:10, 5:3, 16:9, 19.5:9, 2:1, 21:9, 32:9) without needing specific ROM patches.

The core file is now named `bsnes_hd_fix_libretro` (Windows: `bsnes_hd_fix_libretro.dll`). It still reports itself as "bsnes-hd beta", so existing bsnes-hd beta core options carry over.

Untested with many games, early build, expect bugs. Report any bug, gripe or changes you want done [here](https://github.com/omegamalkior/bsnes-hd-fix/issues).

### New in 10.7.2

- **5:3 aspect ratio**, which fills the Nintendo 3DS top screen (400x240) exactly.
- **New core option "Widescreen - Hide Stale Scenery"** (experimental, off by default). Many 2D games stream their level into a background map a column at a time and only keep the part around the camera up to date, so with Widescreen mode "all" the side areas can show leftover scenery from earlier screens. With this option on, the core remembers where each layer was scrolled to whenever the game streams a column into its map, and leaves columns that belong to a different part of the level out of the side areas. It cleans up Donkey Kong Country 2, Super Double Dragon and Teenage Mutant Ninja Turtles: Tournament Fighters, but can cut holes into real scenery in other games (Teenage Mutant Ninja Turtles IV, the Yoshi's Island intro), so it stays off unless you turn it on. Off, the picture is exactly as in 10.7.1.
- **Fix: "Widescreen - Stretch Window" could not be turned off again** without restarting RetroArch (the core passed the "off" setting under a misspelled name).

### Fixes in 10.7.1

Found by running 41 SNES games at every aspect ratio, with Widescreen mode set to both "Mode 7" and "all".

- **Whole screen black at 32:9** (Super Mario RPG's intro), and parts of the picture drawn wrong at 32:9 (Super Punch-Out!!). With "Ignore window" on, the core read the game's color window at a spot that did not count the widescreen side areas; at 32:9 that spot fell outside the picture and the whole screen was clipped to black. At the other aspect ratios it read near the left edge instead of the middle.
- **Menu text and title screens repeated in the side areas** (The Legend of the Mystical Ninja). A background layer whose map is only one screen wide can only show itself again in the side areas, so with the "auto" layer settings it is no longer widened; the side areas show the background color instead.

### Aspect ratios

Unmodified Super Metroid, Samus at her ship right after loading a save. The core's own output at HD scale 2x.

**Original (no widescreen)**

![Original](https://raw.githubusercontent.com/omegamalkior/bsnes-hd-fix/v10.7.2/docs/aspect-ratios/samus-ship-original.png)

**4:3**

![4:3](https://raw.githubusercontent.com/omegamalkior/bsnes-hd-fix/v10.7.2/docs/aspect-ratios/samus-ship-4-3.png)

**16:10**

![16:10](https://raw.githubusercontent.com/omegamalkior/bsnes-hd-fix/v10.7.2/docs/aspect-ratios/samus-ship-16-10.png)

**16:9**

![16:9](https://raw.githubusercontent.com/omegamalkior/bsnes-hd-fix/v10.7.2/docs/aspect-ratios/samus-ship-16-9.png)

**2:1**

![2:1](https://raw.githubusercontent.com/omegamalkior/bsnes-hd-fix/v10.7.2/docs/aspect-ratios/samus-ship-2-1.png)

**19.5:9**

![19.5:9](https://raw.githubusercontent.com/omegamalkior/bsnes-hd-fix/v10.7.2/docs/aspect-ratios/samus-ship-19_5-9.png)

**21:9** (RetroArch shows it slightly wider, at 43:18, to fill 3440x1440 screens)

![21:9](https://raw.githubusercontent.com/omegamalkior/bsnes-hd-fix/v10.7.2/docs/aspect-ratios/samus-ship-21-9.png)

**32:9**

![32:9](https://raw.githubusercontent.com/omegamalkior/bsnes-hd-fix/v10.7.2/docs/aspect-ratios/samus-ship-32-9.png)

### Downloads

| File | For |
| --- | --- |
| `bsnes_hd_fix_windows_libretro.zip` | RetroArch on Windows (`bsnes_hd_fix_libretro.dll`) |
| `bsnes_hd_fix_linux_libretro.zip` | RetroArch on Linux x86-64 |
| `bsnes_hd_fix_linux_arm_libretro.zip` | RetroArch on Linux ARM64 |
| `bsnes_hd_fix_mac_libretro.zip` | RetroArch on macOS (Apple Silicon) |
| `bsnes_hd_fix_android_libretro.zip` | RetroArch on Android (one folder per CPU type) |
| `bsnes_hd_fix_3ds_libretro.zip` | Nintendo 3DS: RetroArch with this core built in (`.cia` to install, `.3dsx` for the Homebrew Launcher) |

Put the core file in RetroArch's `cores` folder and the `.info` file in its `info` folder, then pick **Widescreen - Aspect Ratio** in the core options.

### Notes

- **Widescreen mode**: "Mode 7" (the default) only widens Mode 7 scenes such as F-Zero, Super Mario Kart and world maps; other scenes keep black bars. "all" widens every scene. Side areas show what the game has in its background maps around the camera, which in many 2D games includes leftover or unrelated scenery (see "Hide Stale Scenery" above). A picture wider than the game's map (32:9 with a 512 pixel map) cannot be filled with real scenery on both sides.
- Super Metroid (unmodified, USA) gets full widescreen with the room drawn into the extra width, up to 32:9.
- At HD scales 9x and 10x a 32:9 picture is narrowed slightly so it fits in memory.
- 3DS: works, but bsnes is far too heavy for the 3DS. Expect roughly 5 fps on an original 3DS (measured in an emulator; a New 3DS should do better but not full speed). HD Mode 7 there goes up to 2x.
