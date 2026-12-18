//built-in widescreen support for The Legend of Zelda: A Link to the Past (and hacks of it) on the
//overworld. nothing here changes the game program.
//
//the overworld background maps in video memory are only 512 pixels wide, and the game keeps only the
//part around the original 256 pixel picture up to date: further out they hold scenery left over from
//earlier camera positions. the game itself holds the layout of the whole area it is in, as a grid of
//16x16 blocks in work RAM ($7E2000 for BG2, $7E4000 for BG1, 64 blocks per row), and the ROM holds
//what 8x8 tiles each block is made of ($0F8000, four tilemap words per block). the side areas are
//drawn from those instead of from video memory; parts beyond the edges of the area are left empty.
//
//this is only done while it provably matches: every frame, the original picture is rebuilt from the
//same data and compared with what is in video memory. if they differ (another game, a hack that
//moved the tables, dungeons, transitions between areas), the side areas are drawn as usual.

auto PPU::zeldaPower() -> void {
  zelda = {};
  auto& rom = cartridge.rom;
  if(rom.size() < 0x80000) return;
  //LoROM header title
  const char* title = "THE LEGEND OF ZELDA";
  zelda.shadow = !memcmp(rom.data() + 0x7fc0, "The Shadow's Fall 2.1", 21);
  zelda.cart = zelda.shadow || !memcmp(rom.data() + 0x7fc0, title, strlen(title));
  zelda.redux = zelda.cart && !zelda.shadow && rom.data()[0x7fde] == 0x9e && rom.data()[0x7fdf] == 0x9b;
  if(zelda.shadow) zelda.tileBase = 0x1e8000;
}

auto PPU::zeldaFrame() -> void {
  zelda.on[0] = zelda.on[1] = zelda.crossing = false;
  if(!zelda.cart) return;
  bool extended = zelda.shadow || zelda.redux;
  if(!smw.cart) for(uint y : range(240)) smw.maskL[y] = -4096, smw.maskR[y] = 4096;
  if(wsExt <= 0) { zelda.oldLeft = -1; return; }
  auto r16 = [&](uint a) -> uint { return cpu.wram[a] | cpu.wram[a + 1] << 8; };
  //(while a message or the menu is open the game is in its messaging mode, $0E, and keeps the mode it
  //came from in $010C/$010D: the room or area is still on screen and is treated as before)
  zelda.module = cpu.wram[0x10], zelda.submodule = cpu.wram[0x11];
  if(zelda.module == 0x0e) zelda.module = cpu.wram[0x010c], zelda.submodule = cpu.wram[0x010d];
  //(naming the player: the row of letters is a long strip the game scrolls behind a panel as wide as
  //the picture, so nothing is drawn beyond the picture)
  if(zelda.module == 0x04 && !smw.cart) {
    for(uint y : range(240)) smw.maskL[y] = 0, smw.maskR[y] = 256;
    return;
  }
  // The Redux castle pit uses the falling sequence on both sides of
  // the fade. Keep the validated moat until the indoor map takes over.
  bool falling = zelda.redux && zelda.module == 0x11;
  bool outdoors = zelda.module == 0x09 || (extended && (zelda.module == 0x10
               || (falling && !cpu.wram[0x1b] && cpu.wram[0x8a] == 0x1b)
               || (zelda.module == 0x0f && !cpu.wram[0x1b])));
  if(!outdoors || (zelda.module == 9 && !zelda.submodule)) zelda.oldLeft = -1;
  bool leaving = extended && zelda.module == 0x0f && cpu.wram[0x1b];
  if(zelda.shadow && !outdoors) {
    // The starting house extends 16 pixels left of the native picture.
    // Its next copy begins at x=496. Keep the entire first house and HUD.
    if(!smw.cart && (leaving || (zelda.module == 0x07 && (!zelda.submodule || zelda.submodule == 0x0f))) && r16(0xa0) == 0x0104
    && io.bg2.hoffset == 0x900 && io.bgMode == 1 && io.bg2.screenSize == 3 && !io.bg2.tileSize) {
      for(uint y : range(240)) smw.maskL[y] = -16, smw.maskR[y] = 256;
    }
    return;
  }
  if((leaving || (zelda.redux && zelda.module == 0x07 && zelda.submodule == 0x0f))
  && !smw.cart && r16(0xa0) == 0x0104) {
    for(uint y : range(240)) smw.maskL[y] = 0, smw.maskR[y] = 256;
    return;
  }
  // Landing in Ganon's room from the pyramid pit: the room is drawn while
  // still falling, before the indoor camera exists. Likewise the Agahnim 2
  // room (0x0d) while Ganon leaves him (module 0x18). Show the native picture.
  if(!smw.cart && ((falling && cpu.wram[0x1b] && r16(0xa0) == 0x00)
  || (zelda.redux && zelda.module == 0x18 && r16(0xa0) == 0x0d
      && (cpu.wram[0x1b] || r16(0xe2) > r16(0x0606))))) {  //(still the room: the camera is outside the area)
    for(uint y : range(240)) smw.maskL[y] = 0, smw.maskR[y] = 256;
    return;
  }
  if(zelda.module == 0x07 || (zelda.redux && leaving)
  || (falling && cpu.wram[0x1b] && r16(0xa0) == 0x55)) return zeldaIndoors();
  zelda.room = -1;
  if(!outdoors || (!extended && zelda.submodule)) return;
  if(io.bgMode != 1) return;

  //the area: the camera limits are its edges (the picture is 256x224)
  int top = r16(0x0600), bottom = r16(0x0602), left = r16(0x0604), right = r16(0x0606);
  if(right < left || bottom < top) return;
  int areaW = right - left + 256 > 512 ? 1024 : 512;
  int areaH = bottom - top + 224 > 512 ? 1024 : 512;
  if(left & 511 || top & 511) return;

  // A new area replaces the old map in WRAM before the scroll starts.
  // Use the departing map only for coordinates that still belong to it.
  auto& layer = io.bg2;
  bool scrolling = extended && zelda.module == 9 && zelda.submodule >= 1 && zelda.submodule <= 8;
  if(scrolling && !smw.cart && layer.screenSize == 3 && !layer.tileSize) {
    int sx = layer.hoffset, sy = layer.voffset;
    int direction = cpu.wram[0x410];
    // The village stairs in Shadow and the castle path in Redux both
    // join a small southern map to a larger northern one. Keep each scanline
    // within its own map, including the west stairs sharing a left edge.
    const int seam = zelda.shadow ? 3072 : 2560;
    const int area = cpu.wram[0x8a];
    const bool west = zelda.shadow && sx >= 1536 && sx <= 1792;
    const int smallLeft = west ? 1536 : 2048;
    const int smallArea = zelda.shadow ? (west ? 51 : 52) : 44;
    bool north = direction == 8 && area == (zelda.shadow ? 35 : 27) && left == smallLeft && top == seam;
    bool south = direction == 4 && area == smallArea && left == 1536 && top == seam - 1024;
    if((north || south) && sx >= smallLeft && sx <= smallLeft + 256 && sy >= seam - 226 && sy <= seam
    && (zelda.oldLeft < 0 || (zelda.oldLeft == left && zelda.oldTop == top))) {
      zelda.left = north ? 1536 : smallLeft;
      zelda.top = north ? seam - 1024 : seam;
      zelda.width = zelda.height = north ? 1024 : 512;
      zelda.scrollX[1] = sx;
      zelda.scrollY[1] = sy;
      zelda.on[1] = zelda.crossing = zelda.oldLeft >= 0;
      for(uint y : range(240)) {
        bool large = sy + (int)y < seam;
        smw.maskL[y] = (large ? 1536 : smallLeft) - sx;
        smw.maskR[y] = (large ? 2560 : smallLeft + 512) - sx;
      }
      if(zelda.crossing || zelda.submodule != 1) return;
    }
    if(zelda.oldLeft >= 0 && zelda.oldSize == 512 && top == zelda.oldTop
    && areaW == 512 && areaH == 512 && (direction == 1 || direction == 2)
    && (left == zelda.oldLeft || left == zelda.oldLeft + 512 || left == zelda.oldLeft - 512)) {
      int dx = sx - zelda.oldLeft;
      if(sy >= top && sy + 216 <= top + 512
      && (direction == 2 ? dx >= -256 && dx <= 0 : dx >= 256 && dx <= 512)) {
        int edge = direction == 2 ? dx : dx - 512;
        zelda.left = zelda.oldLeft + (direction == 2 ? -512 : 512);
        zelda.top = top;
        zelda.width = zelda.height = 512;
        zelda.scrollX[1] = sx;
        zelda.scrollY[1] = sy;
        zelda.crossing = zelda.on[1] = true;
        for(uint y : range(240)) smw.maskL[y] = edge, smw.maskR[y] = edge + 512;
        return;
      }
    }
    // Older saves have no departing map. Keep a single bounded copy of
    // the hardware picture until the new map can be validated again.
    if(zelda.oldLeft < 0 && zelda.submodule >= 2 && zelda.submodule <= 6
    && areaW == 512 && areaH == 512 && (direction == 1 || direction == 2)) {
      int edge = sx - left - (direction == 1 ? 512 : 0);
      if(edge >= -256 && edge <= 0) {
        for(uint y : range(240)) smw.maskL[y] = edge, smw.maskR[y] = edge + 512;
        return;
      }
    }
  }

  const uint8_t* rom = cartridge.rom.data();
  auto blockTile = [&](uint wramBase, int wx, int wy) -> int {
    int rx = wx - left, ry = wy - top;
    if(rx < 0 || ry < 0 || rx >= areaW || ry >= areaH) return -1;
    uint block = r16(wramBase + ((ry >> 4) * 64 + (rx >> 4)) * 2);
    uint a = zelda.tileBase + (block & 0x1fff) * 8 + ((rx >> 3) & 1) * 2 + ((ry >> 3) & 1) * 4;
    if(a + 1 >= cartridge.rom.size()) return -1;
    return rom[a] | rom[a + 1] << 8;
  };

  IO::Background* layers[2] = {&io.bg1, &io.bg2};
  const uint wramBase[2] = {0x4000, 0x2000};
  for(uint n : range(2)) {
    auto& bg = *layers[n];
    if(bg.tileMode == TileMode::Inactive || bg.tileSize || bg.screenSize != 3) continue;
    //the game writes the whole world position to the scroll registers (its own copy in work RAM may
    //already be the next frame's)
    int sx = bg.hoffset, sy = bg.voffset;
    if(sx + 256 <= left || sx >= left + areaW || sy + 224 <= top || sy >= top + areaH) continue;
    //rebuild the original picture from the area data and compare it with video memory
    uint checked = 0, wrong = 0;
    for(int ty = 0; ty < 224; ty += 8) {
      auto& row = zelda.rows[ty / 8];
      const int rx = sx - left, ry = sy + ty - top;
      bool cache = extended && n == 1 && rx >= 0 && rx + 256 <= areaW && ry >= 0 && ry < areaH;
      bool reuse = false;
      if(cache) {
        int phase = (rx & 8) | ((ry & 8) >> 1);
        int bytes = (rx & 8) ? 34 : 32;
        auto blocks = &cpu.wram[0x2000 + (ry >> 4) * 128 + (rx >> 4) * 2];
        reuse = row.phase == phase && !memcmp(row.blocks, blocks, bytes);
        if(!reuse) {
          row.phase = phase;
          memcpy(row.blocks, blocks, bytes);
        }
      }
      for(int tx = 0; tx < 256; tx += 8) {
        int wx = sx + tx, wy = sy + ty;
        int expect = reuse ? row.words[tx / 8] : blockTile(wramBase[n], wx, wy);
        if(expect < 0) { if(cache) row.phase = -1; continue; }
        if(cache && !reuse) row.words[tx / 8] = expect;
        uint mx = (wx >> 3) & 63, my = (wy >> 3) & 63;
        uint address = bg.screenAddress + (mx & 32 ? 1024 : 0) + (my & 32 ? 2048 : 0) + (my & 31) * 32 + (mx & 31);
        checked++;
        if(vram[address & 0x7fff] != (uint16)expect) wrong++;
      }
    }
    //(a few may differ for a frame while the game changes the area, e.g. a bush being cut)
    if(checked < 512 || wrong * 64 > checked) continue;
    zelda.on[n] = true;
    zelda.scrollX[n] = sx, zelda.scrollY[n] = sy;
  }
  zelda.left = left, zelda.top = top, zelda.width = areaW, zelda.height = areaH;
  //beyond the left and right edges of the area there is nothing: black, like outside the picture
  //(the main layer, BG2, sets where the area is on screen)
  if(zelda.on[1] && !smw.cart) {
    // Snapshot once, after validation and before the game changes maps.
    if(scrolling && zelda.submodule == 1 && zelda.oldLeft < 0 && areaW == areaH) {
      memcpy(zelda.outgoing, &cpu.wram[0x2000], (areaH / 16) * 128);
      zelda.oldLeft = left;
      zelda.oldTop = top;
      zelda.oldSize = areaW;
    }
    int l = left - zelda.scrollX[1], r = left + areaW - zelda.scrollX[1];
    for(uint y : range(240)) smw.maskL[y] = l, smw.maskR[y] = r;
  }
}

//indoors (houses, caves, dungeons) the background maps are 512x512 pixels and hold the whole room
//(a 512x512 area of the dungeon, in quadrants of 256x256), so beyond the room the side areas only
//repeat it. a room that is one quadrant wide ($A6 = 0) is shown with the camera locked sideways, and
//the map's other quadrant holds a copy of its layout that is never on screen. the side areas are left
//black beyond the room: for a one quadrant wide room, beyond the picture itself
auto PPU::zeldaIndoors() -> void {
  auto r16 = [&](uint a) -> uint { return cpu.wram[a] | cpu.wram[a + 1] << 8; };
  if(io.bgMode != 1 || io.bg2.screenSize != 3 || io.bg2.tileSize) { zelda.room = -1; return; }
  int sx = io.bg2.hoffset;
  int room = r16(0xa0);
  if(room != zelda.room) zelda.room = room, zelda.roomScrollX = sx, zelda.roomMoved = false;
  if(sx != zelda.roomScrollX) zelda.roomMoved = true;
  // The scroll between the upper and lower castle passages and the
  // exit stairs both stay inside the same 512-pixel tilemap.
  bool passage = zelda.redux && room == 0x55 && (zelda.module == 0x0f
              || zelda.submodule == 1 || zelda.submodule == 5 || zelda.submodule == 0x10);
  // The iris that opens after entering (submodule 0x0f) shows the room
  // already in place: bound it the same way, not with wrapped copies.
  // So does the iris closing when leaving (module 0x0f).
  if(zelda.submodule != 0x00 && zelda.submodule != 0x0f && !passage && zelda.module != 0x11 && zelda.module != 0x0f) return;
  bool half = cpu.wram[0xa6] == 0 && !zelda.roomMoved && !(sx & 255);
  int left = half ? sx : sx & ~511, right = left + (half ? 256 : 512);
  if(!half && sx + 256 > right) return;  //(the camera is not inside one room)
  if(smw.cart) return;
  for(uint y : range(240)) smw.maskL[y] = left - sx, smw.maskR[y] = right - sx;
}

//where the camera stops at the edge of an area or a room, one side area would be black beyond it. the
//view is moved sideways instead, so it ends at the edge and shows that much more on the other side
//(from the area data, or the room in video memory); an area or room narrower than the view is centred.
//as the camera moves away from the edge the view stands still until it is centred on the picture again.
//the status display (the third layer) stays where it is. when the edges change at once (entering or
//leaving, a scrolling transition) the view slides over, or changes while the screen is dark
auto PPU::zeldaPan() -> void {
  if(!zelda.cart || smw.cart) return;
  int ext = wsExt, target = 0;
  int l = smw.maskL[100], r = smw.maskR[100];
  auto offset = [&](int left, int right) -> int {
    int a = left + ext, b = 256 + ext - right;
    int delta = a + b > 0 ? (a - b) / 2 : a > 0 ? a : b > 0 ? -b : 0;
    return max(-ext, min(ext, delta));
  };
  bool vertical = zelda.crossing && zelda.top != zelda.oldTop;
  if(ext > 0 && wsPanOn() && l > -2048 && r < 2048 && r > l) {
    target = offset(l, r);
    // Interpolate over the visible part of each map. Derive the camera
    // from scroll position so a load at another width needs no catch-up.
    if(vertical && ext <= 128) {
      // When both areas can fill the view, align to their common span.
      int span = (zelda.width == 512 ? zelda.left : zelda.oldLeft) - zelda.scrollX[1];
      target = offset(span, span + 512);
    } else if(vertical) {
      int split = max(0, min(224, max(zelda.top, zelda.oldTop) - zelda.scrollY[1]));
      int upper = offset(smw.maskL[0], smw.maskR[0]);
      int lower = offset(smw.maskL[223], smw.maskR[223]);
      target = (upper * split + lower * (224 - split)) / 224;
    }
  }
  bool initial = zelda.firstPan && (zelda.shadow || zelda.redux) && zelda.on[1];
  zelda.firstPan = false;
  // (with the wide option turned off there is no side area: no slide back)
  if(ext <= 0 || initial || (zelda.crossing && (!vertical || zelda.submodule >= 4)) || io.displayDisable || io.displayBrightness == 0) zelda.pan = target;
  else zelda.pan += max(-8, min(8, target - zelda.pan));
  if(zelda.pan && l > -2048) for(uint y : range(240)) smw.maskL[y] -= zelda.pan, smw.maskR[y] -= zelda.pan;
}

//the tilemap word for a tile in the side areas: -1 = nothing there (beyond the edges of the area)
auto PPU::zeldaTile(uint n, int x, int y) const -> int {
  int wx = zelda.scrollX[n] + x, wy = zelda.scrollY[n] + y;
  int rx = wx - zelda.left, ry = wy - zelda.top;
  bool prior = zelda.crossing && n == 1 && wx >= zelda.oldLeft && wx < zelda.oldLeft + zelda.oldSize
            && wy >= zelda.oldTop && wy < zelda.oldTop + zelda.oldSize;
  if(prior) {
    rx = wx - zelda.oldLeft;
    ry = wy - zelda.oldTop;
  } else if(rx < 0 || ry < 0 || rx >= zelda.width || ry >= zelda.height) return -1;
  const uint wramBase = n == 0 ? 0x4000 : 0x2000;
  uint a = wramBase + ((ry >> 4) * 64 + (rx >> 4)) * 2;
  uint block = prior ? zelda.outgoing[a - 0x2000] | zelda.outgoing[a - 0x2000 + 1] << 8
                     : cpu.wram[a] | cpu.wram[a + 1] << 8;
  uint r = zelda.tileBase + (block & 0x1fff) * 8 + ((rx >> 3) & 1) * 2 + ((ry >> 3) & 1) * 4;
  if(r + 1 >= cartridge.rom.size()) return -1;
  return cartridge.rom.data()[r] | cartridge.rom.data()[r + 1] << 8;
}
