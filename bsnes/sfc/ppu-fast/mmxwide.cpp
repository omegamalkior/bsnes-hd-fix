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
  if(rom.size() >= 0x10000 && !memcmp(rom.data() + 0xffc0, "DIDDY'S KONG QUEST", 18)) mmx.dkc = true;
  if(rom.size() >= 0x10000 && !memcmp(rom.data() + 0xffc0, "DONKEY KONG COUNTRY  ", 21)) mmx.dkc = mmx.dkc1 = true;
  //(Donkey Kong Country 3 keeps its levels as Country 2 does, but draws them on BG2)
  if(rom.size() >= 0x10000 && !memcmp(rom.data() + 0xffc0, "DONKEY KONG COUNTRY 3", 21)) mmx.dkc = true, mmx.dkcLayer = 1;
  if(rom.size() < 0xc8000) return;
  const char* title = "MEGAMAN X";
  mmx.cart = !memcmp(rom.data() + 0x7fc0, title, strlen(title));
  mmx.rom = rom.data(), mmx.romSize = rom.size();
}

static const uint mmxLayout[2] = {0xe800, 0xec00};

//the tilemap word at stage position (wx, wy) of layer n, with its screens at work RAM address
//`screens`; -1 = outside the stage
//dir: the side area being drawn (-1 left, +1 right; 0 for the original picture)
//Donkey Kong Country 2: the whole level is in work RAM. its layout is a list of columns 32 pixels wide
//and 16 blocks tall (one word per 32x32 pixel block: block number, bit 14 mirrored sideways, bit 15
//upside down) from $7E:FF00 (the level's first column, at 256 pixels, from $7F:0000), and right after
//it the blocks, 4x4 tilemap words each (where they start differs with the length of the level, so it is
//searched for, see mmxFrame). the game only writes the part of the level around the picture into its
//background map, so a ship's deck stopped at the edges of the original picture
//Donkey Kong Country: the same, but the layout and the blocks stay in the ROM. the level's layout is at
//the long pointer at $7E:00D3, its blocks in the same bank at the pointer at $7E:1B11 (right after it)
static const uint dkcLayout = 0xff00;
auto PPU::dkcWord(int wx, int wy) const -> int {
  if(wx < 0 || wy < 0 || wy >= 16 * 32) return -1;
  if(mmx.dkc1) {
    if(!mmx.rom) return -1;
    uint bank = (cpu.wram[0xd5] & 0x3f) << 16;
    uint layout = bank | cpu.wram[0xd3] | cpu.wram[0xd4] << 8;
    uint blocks = bank | cpu.wram[0x1b11] | cpu.wram[0x1b12] << 8;
    if(blocks <= layout) return -1;
    uint a = layout + (wx >> 5) * 0x20 + (wy >> 5) * 2;
    if(a + 1 >= blocks || blocks + 0x20 * 0x400 > mmx.romSize) return -1;  //(past the level's end)
    uint block = mmx.rom[a] | mmx.rom[a + 1] << 8;
    if(!block) {  //(columns all of block 0 lie beyond the level: nothing there)
      uint column = layout + (wx >> 5) * 0x20, any = 0;
      for(uint k : range(32)) any |= mmx.rom[column + k];
      if(!any) return -1;
    }
    uint tx = (wx >> 3) & 3, ty = (wy >> 3) & 3;
    if(block & 0x4000) tx = 3 - tx;
    if(block & 0x8000) ty = 3 - ty;
    uint t = blocks + (block & 0x3ff) * 32 + ty * 8 + tx * 2;
    return (mmx.rom[t] | mmx.rom[t + 1] << 8) ^ (block & 0xc000);
  }
  uint a = dkcLayout + (wx >> 5) * 0x20 + (wy >> 5) * 2;
  if(a < 0x10000 || a + 1 >= mmx.dkcTable) return -1;  //(before the level, or past its end)
  uint block = cpu.wram[a] | cpu.wram[a + 1] << 8;
  //(columns all of block 0 lie beyond the ends of the level: nothing there)
  if(!block) {
    uint column = dkcLayout + (wx >> 5) * 0x20, any = 0;  //(within the layout, see above)
    for(uint k : range(32)) any |= cpu.wram[column + k];
    if(!any) return -1;
  }
  uint tx = (wx >> 3) & 3, ty = (wy >> 3) & 3;
  if(block & 0x4000) tx = 3 - tx;
  if(block & 0x8000) ty = 3 - ty;
  uint t = mmx.dkcTable + (block & 0x3ff) * 32 + ty * 8 + tx * 2;
  if(t + 1 >= 0x20000) return -1;
  uint word = cpu.wram[t] | cpu.wram[t + 1] << 8;
  return word ^ (block & 0xc000);
}

auto PPU::mmxWord(uint n, uint screens, int wx, int wy, int dir) const -> int {
  if(mmx.dkc) return n == mmx.dkcLayer ? dkcWord(wx, wy) : -1;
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
  if(mmx.dkc) {
    //(only the main layer, BG1 (Country 3: BG2), holds the level; checked against the picture every frame)
    uint L = mmx.dkcLayer;
    auto& bg = L == 0 ? io.bg1 : io.bg2;
    if(wsExt <= 0 || io.bgMode != 1 || bg.tileMode == TileMode::Inactive || bg.tileSize) { dkcPan(); return; }
    uint checked, wrong, varied;
    //(the game draws a strip over the top row of the level at times: up to two rows may differ, and each
    //line is checked again on its own when drawn, see background.cpp)
    auto good = [&] { return checked >= 512 && wrong * 14 <= checked && varied >= 64; };
    mmxCheck(L, 0, 1, checked, wrong, varied);
    if(!good() && !mmx.dkc1) {
      //another level: the blocks start right after its layout. search (not every frame)
      if(mmx.retry[L]) { mmx.retry[L]--; dkcPan(); return; }
      uint table = mmx.dkcTable;
      bool found = false;
      for(mmx.dkcTable = 0x10040; mmx.dkcTable < 0x1f000 && !found; mmx.dkcTable += 0x20) {
        mmxCheck(L, 0, 37, checked, wrong, varied);
        if(checked < 12 || wrong) continue;
        mmxCheck(L, 0, 1, checked, wrong, varied);
        if(good()) found = true;
      }
      if(found) mmx.dkcTable -= 0x20;
      //(while the screen is dark or fading a level is being set up: look again at once, so it is found
      //before it can be seen)
      else { mmx.dkcTable = table; mmx.retry[L] = io.displayDisable || io.displayBrightness < 15 ? 0 : 30; dkcPan(); return; }
    }
    if(!good()) { dkcPan(); return; }
    mmx.on[L] = true;
    mmx.scrollX[L] = bg.hoffset, mmx.scrollY[L] = bg.voffset;
    dkcPan();
    return;
  }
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

//Donkey Kong Country 1, 2 and 3: where a level begins, the widescreen view would show the nothing before
//it (only the background) beside the picture. there the view is moved right instead, so it starts at
//the level's edge: by the width of a side area while the camera rests at the start, and less as the
//camera moves on, until the view is centred on the picture again. the view moved this way stands still
//until then, as a wider camera stopping at the level's edge would. nothing in the game changes: its
//picture is only shown further left, with more of the level (from the level layout) to its right.
//the status display (counters) stays where it is.
//the same is done at a level's end, the other way round; a level narrower than the view is centred in it
auto PPU::dkcPan() -> void {
  uint L = mmx.dkcLayer;
  auto& bg = L == 0 ? io.bg1 : io.bg2;
  int ext = wsExt;
  bool dark = io.displayDisable || io.displayBrightness == 0;
  if(ext <= 0 || !wsPanOn() || (!mmx.on[L] && (dark || !mmx.panHeld))) {
    mmx.pan = 0, mmx.panHeld = false, mmx.panRated = false;
    return;
  }
  int sx = bg.hoffset;
  const int far = 1 << 20;
  if(mmx.on[L]) {
    //where the level begins and ends, when within reach of the view: its first column with anything in
    //it (a gap further into a level is not its beginning), and the first column after the picture from
    //which nothing more follows for the width of a view (a gap is not its end). both are places in the
    //level, so the view derived from them moves only as the camera does
    auto column = [&](int wx) { return dkcWord(wx, 0) >= 0; };
    int left = 0;
    while(left < sx + 256 && !column(left)) left += 32;
    if(left <= sx - 2 * ext || left > sx + 32) left = -far;
    int right = (sx + 128) & ~31;
    while(right < sx + 256 + 2 * ext && column(right)) right += 32;
    if(column(right) || !column((sx + 128) & ~31)) right = far;
    for(int wx = right + 32; right != far && wx < right + 256 + 2 * ext; wx += 32) if(column(wx)) right = far;
    mmx.panLeft = left, mmx.panRight = right, mmx.panHeld = true;
  }
  mmx.panSx = sx;
  //how far the view would show past each end (past the left end: move it right; past the right end:
  //move it left). a level narrower than the view is centred in it
  bool known[2] = {mmx.panLeft != -far, mmx.panRight != far};
  int over[2] = {mmx.panLeft + ext - sx, sx + 256 + ext - mmx.panRight};
  int pan = 0;
  if(known[0] && known[1] && over[0] + over[1] > 0) pan = (over[0] - over[1]) / 2;
  else if(known[0] && over[0] > 0) pan = over[0];
  else if(known[1] && over[1] > 0) pan = -over[1];
  mmx.pan = max(-ext, min(ext, pan));
  if(!mmx.pan) { mmx.panRated = false; return; }
  //the other layers: one the game scrolls at a fixed rate of the level layer's position (rigging in front
  //of a ship at 5/4, far mountains at 1/4) is moved at that rate, so it stays in step with the level;
  //layers scrolled otherwise (skies and seas in bands, drifting clouds) are left as they are.
  //(decided once per stay at the level's edge, and dropped if the layer stops following the rate)
  for(uint n : range(4)) {
    if(n == L) { mmx.panRate[n] = 16; continue; }
    auto& other = n == 0 ? io.bg1 : n == 1 ? io.bg2 : n == 2 ? io.bg3 : io.bg4;
    int h = other.hoffset;
    auto follows = [&](int rate) { return rate > 0 && rate <= 32 && wsSteady[n] && abs(h * 16 - rate * sx) <= 24; };
    if(!mmx.panRated) {
      int rate = sx >= 64 ? (h * 16 + sx / 2) / sx : 0;
      mmx.panRate[n] = !(rate & 3) && follows(rate) ? rate : 0;  //(quarters only: other rates are chance)
    } else if(mmx.panRate[n] && !follows(mmx.panRate[n])) {
      mmx.panRate[n] = 0;
    }
  }
  mmx.panRated = true;
}

//how far layer n is moved with the view on a line where its scroll position is hoffset
auto PPU::dkcLayerPan(uint n, int hoffset) const -> int {
  if(!mmx.pan || n > 3 || !mmx.panRate[n]) return 0;
  if(mmx.panRate[n] == 16) return mmx.pan;
  //(the position the game would give the layer with the camera where the view is, less the one it has)
  int sx = mmx.panSx;
  return ((sx + mmx.pan) * mmx.panRate[n] >> 4) - (sx * mmx.panRate[n] >> 4);
}

//sprites of the status display (the banana and lives counters) are the first the game draws, in front
//of everything, from fixed places in the sprite graphics: digits and the banana in the last rows of the
//second sheet, the lives sign before them
auto PPU::dkcHud(uint index) const -> bool {
  for(uint n = 0; n <= index; n++) {
    const auto& o = objects[n];
    bool hud;
    if(mmx.dkc1) {
      //(Donkey Kong Country: digits in two rows of its own, and the banana, which is also the one lying
      //about in the level: only at the counter's place)
      bool digit = o.palette == 0 && !o.size && ((o.character >= 102 && o.character <= 111) || (o.character >= 118 && o.character <= 127));
      bool banana = o.palette == 0 && o.size && o.character >= 224 && o.character <= 239 && o.x <= 40 && o.y <= 24;
      bool lives = o.palette == 1 && o.character >= 192 && o.character <= 203 && o.x >= 184 && o.x < 256 && o.y <= 40;
      hud = o.priority == 3 && (digit || banana || lives);
    } else {
      hud = o.priority == 3 && ((o.palette == 0 && o.character >= 204 && o.character <= 239)
                             || (o.palette == 1 && o.character >= 192 && o.character <= 203));
    }
    if(!hud) return false;
  }
  return true;
}

//the tilemap word at stage position (wx, wy) of layer n, for drawing (dir: side area, see mmxWord)
auto PPU::mmxLineWord(uint n, int wx, int wy, int dir) const -> int {
  return mmxWord(n, mmx.screens[n], wx, wy, dir);
}

//the tilemap word for a tile of layer n in the side areas: -1 = nothing there
auto PPU::mmxTile(uint n, int x, int y) const -> int {
  return mmxWord(n, mmx.screens[n], mmx.scrollX[n] + x, mmx.scrollY[n] + y, x < 0 ? -1 : 1);
}
