//widescreen: leave stale parts of streamed background maps out of the side areas.
//
//most 2D games keep their level in a background map only 512 (sometimes 256) pixels wide and write
//new columns into it just outside the picture as the camera moves. the rest of the map still holds
//columns written when the camera was a whole map width away, or a previous screen entirely. inside
//the original 256 pixel picture that never shows, but widescreen shows it in the side areas.
//
//every map word remembers where its layer was scrolled to when it was written. a column was written
//for the part of the level that was then next to the picture; if the map has wrapped around since,
//so that the same column now stands for a different part of the level, it is stale and left out.
//only layers the game actually streams (map writes at different scroll positions) are checked:
//maps written once and only scrolled (Mode 7 horizons, starfields, repeating skies) wrap on purpose.
//
//experimental and off unless the "Widescreen - Hide Stale Scenery" core option is on: games stream
//their maps in too many ways for this to be right every time (it cuts holes in TMNT IV).

auto PPU::wsReset() -> void {
  if(wsTag) memory::fill<WsMapTag>(wsTag, 32768);
  if(wsAge) memory::fill<uint32>(wsAge, 32768);
  for(auto& layer : wsLayer) layer = {};
  wsFrame = 1;
  for(uint n : range(4)) wsCutValid[n] = false, wsRestFrames[n] = 0, wsTurning[n] = false;
  wsShown = false, wsDarkFrom = 0, wsShownFrom = 0;
}

//a batch of at least this many words written to one map in one frame loads a screen or a level
//rather than streaming a column or row in. which part of the level such a bulk load stands for is
//unknown, so it is never judged (its words are tagged frame 0) and shows as it always did
static const uint wsBulkWords = 256;

//leftovers of earlier screens. when a game changes to a new screen (a title, a cut scene, a new room)
//the camera cuts: a layer's scroll jumps further in one frame than any game scrolls. the game redraws
//what the new screen needs inside the original picture, but the rest of the map still holds earlier
//screens, which were never meant to be seen with it. map words not written since the cut (or since the
//display went dark before it, while games load the new screen) are left out of the side areas.
static const int wsCutPixels = 48;

auto PPU::wsCutFrame() -> void {
  bool shown = !io.displayDisable && io.displayBrightness > 0;
  if(!shown && wsShown) wsDarkFrom = wsFrame;
  if(shown && !wsShown) wsShownFrom = wsFrame;
  IO::Background* layers[4] = {&io.bg1, &io.bg2, &io.bg3, &io.bg4};
  for(uint n : range(4)) {
    auto& bg = *layers[n];
    uint16 h = bg.hoffset & 1023, v = bg.voffset & 1023;
    if(wsCutValid[n] && bg.tileMode != TileMode::Mode7 && bg.tileMode != TileMode::Inactive) {
      int dh = (int)((h - wsCutH[n]) & 1023), dv = (int)((v - wsCutV[n]) & 1023);
      if(dh >= 512) dh -= 1024;
      if(dv >= 512) dv -= 1024;
      bool cut = abs(dh) >= wsCutPixels || abs(dv) >= wsCutPixels;
      uint32 cutScene = 0;
      //page turns (a story book turning to its next page): resting on a screen boundary, sliding
      //and coming to rest exactly one screen further. a camera following a player hardly ever
      //rests on screen boundaries at both ends
      if(h == wsCutH[n] && v == wsCutV[n]) {
        if(++wsRestFrames[n] == 8 && wsTurning[n]) {
          wsTurning[n] = false;
          int th = (int)((h - wsTurnFromH[n]) & 1023), tv = (int)((v - wsTurnFromV[n]) & 1023);
          if(th >= 512) th -= 1024;
          if(tv >= 512) tv -= 1024;
          bool boundaries = !(h & 255) && !(wsTurnFromH[n] & 255) && !(v & 255) && !(wsTurnFromV[n] & 255);
          //(what the game wrote while sliding still belonged to the page being turned away from)
          if(boundaries && ((abs(th) == 256 && !tv) || (abs(tv) == 256 && !th))) cut = true, cutScene = wsFrame - 8;
        }
        if(wsRestFrames[n] >= 8) wsRestH[n] = h, wsRestV[n] = v;
      } else {
        if(wsRestFrames[n] >= 8) wsTurning[n] = true, wsTurnFromH[n] = wsRestH[n], wsTurnFromV[n] = wsRestV[n], wsTurnStart[n] = wsFrame - 1;
        wsRestFrames[n] = 0;
      }
      if(cut) {
        auto& layer = wsLayer[n];
        if(bg.screenAddress != layer.screenAddress || bg.screenSize != layer.screenSize) {
          layer = {};
          layer.screenAddress = bg.screenAddress;
          layer.screenSize = bg.screenSize;
        }
        //cut while dark, or just after: the new screen was loaded while the display was dark
        bool dark = !shown || !wsShown || (wsShownFrom && wsFrame - wsShownFrom <= 2);
        layer.scene = cutScene ? cutScene : dark && wsDarkFrom ? wsDarkFrom : wsFrame - 1;
      }
    }
    wsCutH[n] = h, wsCutV[n] = v, wsCutValid[n] = true;
  }
  wsShown = shown;
}

//leftovers are only left out when they look like another screen. the tiles of a sky, a pattern or a
//floor are the same ones the picture itself shows, so a layer whose old side tiles are mostly tiles
//also inside the picture keeps them: they continue what is on screen
//(games with Mode 7 scenes keep panoramas above the horizon, rebuilt as the view turns: never judged)
auto PPU::wsJudgeFrame() -> void {
  bool mode7 = wsMode7Seen;
  wsMode7Seen = false;
  IO::Background* layers[4] = {&io.bg1, &io.bg2, &io.bg3, &io.bg4};
  for(uint n : range(4)) {
    auto& layer = wsLayer[n];
    layer.foreign = false;
    auto& bg = *layers[n];
    if(mode7 || !layer.scene || !wsAge || !wsExt || bg.tileMode == TileMode::Mode7 || bg.tileMode == TileMode::Inactive) continue;
    if(bg.screenAddress != layer.screenAddress || bg.screenSize != layer.screenSize) continue;
    uint tile = 8 << bg.tileSize;
    uint mapW = (bg.screenSize & 1 ? 64 : 32) * tile, mapH = (bg.screenSize & 2 ? 64 : 32) * tile;
    auto word = [&](uint px, uint py) -> uint {  //map word address at map pixel position
      px &= mapW - 1, py &= mapH - 1;
      uint tx = px / tile, ty = py / tile;
      uint offset = (ty & 31) << 5 | (tx & 31);
      if(tx & 32) offset += 1024;
      if(ty & 32) offset += bg.screenSize & 1 ? 2048 : 1024;
      return (bg.screenAddress + offset) & 0x7fff;
    };
    //the tiles inside the picture
    static uint64 seen[1024];
    memory::fill<uint64>(seen, 1024);
    for(uint py = 0; py < 224; py += tile) for(uint px = 0; px < 256 + tile; px += tile) {
      uint16 w = vram[word(bg.hoffset + px, bg.voffset + py)];
      seen[w >> 6] |= 1ull << (w & 63);
    }
    //the old tiles in the side areas (each different tile counted once: a sky or a pattern repeats a
    //few tiles, another screen is mostly tiles of its own)
    static uint64 counted[1024];
    memory::fill<uint64>(counted, 1024);
    uint old = 0, known = 0;
    int ext = min((int)wsExt, (int)(mapW - 256) / 2);
    for(uint py = 0; py < 224; py += tile) {
      for(int px = -ext; px < 256 + ext; px += tile) {
        if(px > -(int)tile && px < 256) continue;
        uint a = word(bg.hoffset + px, bg.voffset + py);
        if(wsAge[a] >= layer.scene) continue;
        uint16 w = vram[a];
        if(!w || counted[w >> 6] >> (w & 63) & 1) continue;
        counted[w >> 6] |= 1ull << (w & 63);
        old++;
        if(seen[w >> 6] >> (w & 63) & 1) known++;
      }
    }
    layer.foreign = old && known * 100 < old * 45;
    layer.judgedOld = old, layer.judgedKnown = known;
  }
}

auto PPU::wsMapWrite(uint address) -> void {
  address &= 0x7fff;
  if(!wsTag) {
    wsTag = new WsMapTag[32768];
    memory::fill<WsMapTag>(wsTag, 32768);
    wsAge = new uint32[32768];
    memory::fill<uint32>(wsAge, 32768);
  }
  wsAge[address] = wsFrame;
  IO::Background* layers[4] = {&io.bg1, &io.bg2, &io.bg3, &io.bg4};
  bool tagged = false;
  for(uint n : range(4)) {
    auto& bg = *layers[n];
    auto& layer = wsLayer[n];
    if(bg.tileMode == TileMode::Mode7 || bg.tileMode == TileMode::Inactive) continue;
    uint words = 1024 << ((bg.screenSize & 1) + (bg.screenSize >> 1 & 1));
    if(((address - bg.screenAddress) & 0x7fff) >= words) continue;
    if(bg.screenAddress != layer.screenAddress || bg.screenSize != layer.screenSize) {
      layer = {};  //the layer now uses a different map: start over
      layer.screenAddress = bg.screenAddress;
      layer.screenSize = bg.screenSize;
    }
    uint16 h = bg.hoffset & 1023, v = bg.voffset & 1023;
    if(layer.frame != wsFrame) {
      //the previous batch is complete: a small one at a new scroll position means streaming
      if(layer.frame && layer.count < wsBulkWords) {
        if(layer.small) {
          uint dh = (layer.h - layer.smallH) & 1023, dv = (layer.v - layer.smallV) & 1023;
          if((dh >= 8 && dh <= 1016) || (dv >= 8 && dv <= 1016)) {
            if(++layer.streamed >= 2) layer.streams = true;
          }
        }
        layer.small = true;
        layer.smallH = layer.h;
        layer.smallV = layer.v;
      }
      layer.frame = wsFrame;
      layer.count = 0;
      layer.h = h;
      layer.v = v;
    }
    if(++layer.count == wsBulkWords) {
      //this batch turned out to be a bulk load: forget the tags written so far in it
      for(uint w : range(words)) {
        auto& tag = wsTag[(bg.screenAddress + w) & 0x7fff];
        if(tag.frame == wsFrame) tag.frame = 0;
      }
    }
    if(!tagged) {
      //which way the layer is scrolling: games write the columns coming into view ahead of the camera
      int d = (int)((h - wsScrollCur[n]) & 1023);
      if(!d) d = (int)((wsScrollCur[n] - wsScrollPrev[n]) & 1023);
      if(d >= 512) d -= 1024;
      int8_t dir = d > 0 ? 1 : d < 0 ? -1 : 0;
      wsTag[address] = {h, v, layer.count >= wsBulkWords ? 0u : wsFrame, dir};
      tagged = true;
    }
  }
}

//a tile of a layer in the side areas: is it left over from a screen before the current one?
auto PPU::Line::wsOld(uint source, PPU::IO::Background& self, uint hoffset, uint voffset) const -> bool {
  const auto& layer = ppufast.wsLayer[source];
  if(!layer.scene || !ppufast.wsAge) return false;
  if(self.screenAddress != layer.screenAddress || self.screenSize != layer.screenSize) return false;
  uint tileSize = 3 + self.tileSize;
  uint screenX = self.screenSize & 1 ? 32 << 5 : 0;
  uint screenY = self.screenSize & 2 ? 32 << 5 + (self.screenSize & 1) : 0;
  uint tileX = hoffset >> tileSize;
  uint tileY = voffset >> tileSize;
  uint offset = (tileY & 0x1f) << 5 | (tileX & 0x1f);
  if(tileX & 0x20) offset += screenX;
  if(tileY & 0x20) offset += screenY;
  return ppufast.wsAge[(self.screenAddress + offset) & 0x7fff] < layer.scene;
}

//hoffset, voffset: position of the tile in the map (already wrapped to the map size).
//worldX, worldY: the same position before wrapping (picture position plus scroll), at most 10 bits.
auto PPU::Line::wsStale(PPU::IO::Background& self, uint hoffset, uint voffset, int worldX, int worldY,
                        uint hmask, uint vmask) const -> bool {
  uint tileSize = 3 + self.tileSize;
  uint screenX = self.screenSize & 1 ? 32 << 5 : 0;
  uint screenY = self.screenSize & 2 ? 32 << 5 + (self.screenSize & 1) : 0;
  uint tileX = hoffset >> tileSize;
  uint tileY = voffset >> tileSize;
  uint offset = (tileY & 0x1f) << 5 | (tileX & 0x1f);
  if(tileX & 0x20) offset += screenX;
  if(tileY & 0x20) offset += screenY;
  const auto& tag = ppufast.wsTag[(self.screenAddress + offset) & 0x7fff];
  if(!tag.frame) return false;  //not written since power on or loading a state: nothing to go by

  //where the column was relative to the picture when it was written. a map one width W wide cannot
  //tell "x ahead" from "x - W behind", so the way the layer was scrolling decides: a game moving
  //right writes ahead to the right, one moving left ahead to the left
  int width = hmask + 1;
  int relX = (int)((hoffset - tag.h) & hmask);
  int lo = tag.dir > 0 ? -64 : tag.dir < 0 ? 256 + 64 - width : -(width - 256) / 2;
  if(relX >= lo + width) relX -= width;
  if(relX < lo) relX += width;
  //only the horizontal position is judged: the side areas are to the left and right, and games
  //rewrite rows in ways that do not follow the vertical scroll (two-level maps, row buffers)
  return ((int)tag.h + relX - worldX) & 1023;
}
