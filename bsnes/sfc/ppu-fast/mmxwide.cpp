//built-in widescreen support for Mega Man X, X2 and X3 (and hacks of them). nothing here changes the
//game program.
//
//these games draw their stage layers only for the original 256 pixel picture: the rest of the maps in
//video memory stays empty, so the side areas had no foreground and no background. the game holds the
//whole stage in work RAM: per layer a layout of 256x256 pixel screens (32 screens per row, one byte
//each: $7E:E800 for BG1, $7E:EC00 for BG2), the screens as 16x16 grids of 16x16 pixel blocks (one word
//each, $200 bytes per screen) and, in the ROM, the four tilemap words of every block (file offset
//$C0000 in X2 and X3, $C8000 in X). where the screens start in work RAM differs between layers and
//stages, so it is found by trying the possible places against the picture on screen.
//
//beyond the edges of a stage nothing exists: before its left or top edge, and in the layout's empty
//screens (screen 0) next to it. there the edge (for the foreground usually a wall) is continued
//outwards, so it keeps closing the stage off as it does in the original picture.
//
//as for A Link to the Past (zelda.cpp), this is only done while it provably matches: every frame the
//original picture is rebuilt from the same data and compared with video memory first.

auto PPU::mmxPower() -> void {
  mmx = {};
  //(X2 and X3 have the Cx4 chip, whose board holds the program ROM)
  auto& rom = cartridge.rom.size() ? cartridge.rom : hitachidsp.rom;
  if(rom.size() < 0xc8000) return;
  const char* title = "MEGAMAN X";
  mmx.cart = !memcmp(rom.data() + 0x7fc0, title, strlen(title));
  mmx.rom = rom.data(), mmx.romSize = rom.size();
}

static const uint mmxLayout[2] = {0xe800, 0xec00};

//the tilemap word at stage position (wx, wy) of layer n, with its screens at work RAM address
//`screens`; -1 = outside the stage
//dir: the side area being drawn (-1 left, +1 right; 0 for the original picture)
auto PPU::mmxWord(uint n, uint screens, int wx, int wy, int dir) const -> int {
  //(continue the edge block column or row outwards)
  if(wx < 0) wx = (wx & 15);
  if(wy < 0) wy = (wy & 15);
  if(wx < 0 || wy < 0 || wx >= 32 * 256 || wy >= 32 * 256) return -1;
  uint screen = cpu.wram[mmxLayout[n] + (wy >> 8) * 32 + (wx >> 8)];
  if(!screen && dir) {
    //an empty screen beside the stage: continue the edge of the nearest screen towards the picture
    for(int k = 1; k <= 2 && !screen; k++) {
      int sx = (wx >> 8) - dir * k;
      if(sx < 0 || sx >= 32) break;
      screen = cpu.wram[mmxLayout[n] + (wy >> 8) * 32 + sx];
      if(screen) wx = dir > 0 ? sx * 256 + 240 + (wx & 15) : sx * 256 + (wx & 15);
    }
  }
  uint a = screens + screen * 0x200 + ((wy >> 4) & 15) * 32 + ((wx >> 4) & 15) * 2;
  if(a + 1 >= 0x20000) return -1;
  uint block = cpu.wram[a] | cpu.wram[a + 1] << 8;
  uint r = mmx.table + (block & 0x1fff) * 8 + ((wx >> 3) & 1) * 2 + ((wy >> 3) & 1) * 4;
  if(r + 1 >= mmx.romSize) return -1;
  return mmx.rom[r] | mmx.rom[r + 1] << 8;
}

//how well the stage data matches layer n's picture in video memory: tiles compared, tiles that differ.
//step > 1 compares only every step-th tile (to try many places quickly)
//(varied: tiles unlike the first one; a picture without detail would match anywhere)
auto PPU::mmxCheck(uint n, uint screens, uint step, uint& checked, uint& wrong, uint& varied) const -> void {
  auto& bg = n == 0 ? io.bg1 : io.bg2;
  int sx = bg.hoffset, sy = bg.voffset;
  uint maskX = bg.screenSize & 1 ? 63 : 31, maskY = bg.screenSize & 2 ? 63 : 31;
  checked = 0, wrong = 0, varied = 0;
  uint i = 0;
  int first = -1;
  for(int ty = 0; ty < 224; ty += 8) {
    for(int tx = 0; tx < 256; tx += 8) {
      if(i++ % step) continue;
      int wx = sx + tx, wy = sy + ty;
      int expect = mmxWord(n, screens, wx, wy, 0);
      if(expect < 0) continue;
      uint mx = (wx >> 3) & maskX, my = (wy >> 3) & maskY;
      uint address = bg.screenAddress + (mx & 31) + (my & 31) * 32;
      if(mx & 32) address += 1024;
      if(my & 32) address += bg.screenSize == 3 ? 2048 : 1024;
      checked++;
      if(vram[address & 0x7fff] != (uint16)expect) wrong++;
      if(first < 0) first = expect;
      else if(expect != first) varied++;
    }
  }
}

auto PPU::mmxFrame() -> void {
  mmx.on[0] = mmx.on[1] = false;
  if(!mmx.cart || wsExt <= 0) return;
  if(io.bgMode != 1) return;
  for(uint n : range(2)) {
    auto& bg = n == 0 ? io.bg1 : io.bg2;
    if(bg.tileMode == TileMode::Inactive || bg.tileSize) continue;
    uint checked, wrong, varied;
    bool found = false;
    if(mmx.screens[n]) {
      mmxCheck(n, mmx.screens[n], 1, checked, wrong, varied);
      found = checked >= 512 && wrong * 64 <= checked && varied >= 64;
    }
    if(!found && mmx.retry[n]) { mmx.retry[n]--; continue; }  //(searching is not repeated every frame)
    if(!found) {
      mmx.screens[n] = 0;
      uint table = mmx.table;
      static const uint tables[2] = {0xc0000, 0xc8000};
      for(uint t = 0; t < 2 && !found; t++) {
        mmx.table = tables[t];
        for(uint screens = 0x2000; screens < 0x10000 && !found; screens += 0x200) {
          mmxCheck(n, screens, 37, checked, wrong, varied);
          if(checked < 12 || wrong) continue;
          mmxCheck(n, screens, 1, checked, wrong, varied);
          if(checked >= 512 && wrong * 64 <= checked && varied >= 64) found = true, mmx.screens[n] = screens;
        }
      }
      if(!found) mmx.table = table;
      if(!found) { mmx.retry[n] = 30; continue; }
    }
    mmx.on[n] = true;
    mmx.scrollX[n] = bg.hoffset, mmx.scrollY[n] = bg.voffset;
  }
}

//the tilemap word at stage position (wx, wy) of layer n, for drawing (dir: side area, see mmxWord)
auto PPU::mmxLineWord(uint n, int wx, int wy, int dir) const -> int {
  return mmxWord(n, mmx.screens[n], wx, wy, dir);
}

//the tilemap word for a tile of layer n in the side areas: -1 = nothing there
auto PPU::mmxTile(uint n, int x, int y) const -> int {
  return mmxWord(n, mmx.screens[n], mmx.scrollX[n] + x, mmx.scrollY[n] + y, x < 0 ? -1 : 1);
}
