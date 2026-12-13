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
  bool outdoors = zelda.module == 0x09 || (extended && (zelda.module == 0x10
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
  if(zelda.module == 0x07) return zeldaIndoors();
  zelda.room = -1;
  if(!outdoors || (!extended && zelda.submodule)) return;
  if(io.bgMode != 1) return;

  //the area: the camera limits are its edges (the picture is 256x224)
  int top = r16(0x0600), bottom = r16(0x0602), left = r16(0x0604), right = r16(0x0606);
  if(right < left || bottom < top) return;
  int areaW = right - left + 256 > 512 ? 1024 : 512;
  int areaH = bottom - top + 224 > 512 ? 1024 : 512;
  if(left & 511 || top & 511) return;

  // During a horizontal scroll the map in WRAM already belongs to the
  // destination. Keep the departing half until its final column has passed.
  auto& layer = io.bg2;
  if(extended && zelda.module == 9 && zelda.submodule > 0 && zelda.submodule <= 8
  && zelda.oldLeft >= 0 && top == zelda.oldTop && areaW == 512 && areaH == 512
  && (left == zelda.oldLeft || left == zelda.oldLeft + 512 || left == zelda.oldLeft - 512) && !smw.cart
  && layer.screenSize == 3 && !layer.tileSize) {
    int sx = layer.hoffset, sy = layer.voffset;
    int dx = sx - zelda.oldLeft;
    if(dx >= -256 && dx <= 512 && sy >= top && sy + 216 <= top + 512
    && (dx <= 0 || dx >= 256)) {
      int direction = dx <= 0 ? -1 : 1;
      int edge = direction < 0 ? dx : dx - 512;
      zelda.left = zelda.oldLeft + direction * 512;
      zelda.top = top;
      zelda.width = zelda.height = 512;
      zelda.scrollX[1] = sx;
      zelda.scrollY[1] = sy;
      zelda.crossing = zelda.on[1] = true;
      for(uint y : range(240)) smw.maskL[y] = edge, smw.maskR[y] = edge + 512;
      return;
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
      for(int tx = 0; tx < 256; tx += 8) {
        int wx = sx + tx, wy = sy + ty;
        int expect = blockTile(wramBase[n], wx, wy);
        if(expect < 0) continue;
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
    if(extended && zelda.module == 9 && !zelda.submodule) {
      if(areaW == 512 && areaH == 512 && (zelda.scrollX[1] == left || zelda.scrollX[1] == right)) {
        memcpy(zelda.outgoing, &cpu.wram[0x2000], sizeof zelda.outgoing);
        zelda.oldLeft = left;
        zelda.oldTop = top;
      }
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
  if(zelda.submodule != 0x00) return;  //(moving between rooms, opening a door: as usual)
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
  if(ext > 0 && wsPanOn() && l > -2048 && r < 2048 && r > l) {
    int over[2] = {l + ext, 256 + ext - r};  //(how far the view shows past each edge)
    if(over[0] + over[1] > 0) target = (over[0] - over[1]) / 2;
    else if(over[0] > 0) target = over[0];
    else if(over[1] > 0) target = -over[1];
    target = max(-ext, min(ext, target));
  }
  if(io.displayDisable || io.displayBrightness == 0) zelda.pan = target;
  else zelda.pan += max(-8, min(8, target - zelda.pan));
  if(zelda.pan && l > -2048) for(uint y : range(240)) smw.maskL[y] -= zelda.pan, smw.maskR[y] -= zelda.pan;
}

//the tilemap word for a tile in the side areas: -1 = nothing there (beyond the edges of the area)
auto PPU::zeldaTile(uint n, int x, int y) const -> int {
  int wx = zelda.scrollX[n] + x, wy = zelda.scrollY[n] + y;
  int rx = wx - zelda.left, ry = wy - zelda.top;
  bool prior = zelda.crossing && n == 1 && wx >= zelda.oldLeft && wx < zelda.oldLeft + 512;
  if(prior) rx = wx - zelda.oldLeft;
  if(rx < 0 || ry < 0 || rx >= zelda.width || ry >= zelda.height) return -1;
  const uint wramBase = n == 0 ? 0x4000 : 0x2000;
  uint a = wramBase + ((ry >> 4) * 64 + (rx >> 4)) * 2;
  uint block = prior ? zelda.outgoing[a - 0x2000] | zelda.outgoing[a - 0x2000 + 1] << 8
                     : cpu.wram[a] | cpu.wram[a + 1] << 8;
  uint r = zelda.tileBase + (block & 0x1fff) * 8 + ((rx >> 3) & 1) * 2 + ((ry >> 3) & 1) * 4;
  if(r + 1 >= cartridge.rom.size()) return -1;
  return cartridge.rom.data()[r] | cartridge.rom.data()[r + 1] << 8;
}
