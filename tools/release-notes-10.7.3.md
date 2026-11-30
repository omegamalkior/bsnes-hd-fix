Unofficial bsnes-hd build, core file `bsnes_hd_fix_libretro`.

Changes since 10.7.2:

- **A Link to the Past overworld, built in.** The overworld background maps in video memory are only 512 pixels wide and the game keeps only the part around the original picture up to date, so the widescreen sides used to show leftover scenery from earlier camera positions (and at 32:9 the map repeated). The side areas are now drawn from the layout of the whole area that the game keeps in its own memory, so they show the real scenery at every aspect ratio, up to 32:9; beyond the edges of the area the picture is black. Every frame the core first rebuilds the original picture from that data and compares it with video memory, and only uses it when they match, so hacks with a different layout, dungeons and transitions fall back to the usual drawing. Works with ALTTP hacks that keep the original layout (tested with Redux). Nothing in the game program is changed.
- **New option "Widescreen - Don't Repeat Map Edges"** (off by default, experimental): at 32:9, leaves the far edges black instead of repeating the other side of a level the game streams in. Off by default because some skies are rewritten while they scroll and would be cut too (F-Zero).

With default settings, every game other than A Link to the Past is pixel-identical to 10.7.2 (41 games, all aspect ratios).
