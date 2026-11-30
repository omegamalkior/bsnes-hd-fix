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
  for(auto& layer : wsLayer) layer = {};
  wsFrame = 1;
}

//a batch of at least this many words written to one map in one frame loads a screen or a level
//rather than streaming a column or row in. which part of the level such a bulk load stands for is
//unknown, so it is never judged (its words are tagged frame 0) and shows as it always did
static const uint wsBulkWords = 256;

auto PPU::wsMapWrite(uint address) -> void {
  address &= 0x7fff;
  if(!wsTag) {
    wsTag = new WsMapTag[32768];
    memory::fill<WsMapTag>(wsTag, 32768);
  }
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
