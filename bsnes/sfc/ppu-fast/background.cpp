//bitplaneSpread[b]: the 8 bits of b spread over 8 bytes, leftmost pixel (bit 7) in the lowest byte
static uint64 bitplaneSpread[256];
static const bool bitplaneSpreadReady = []() -> bool {
  for(uint b = 0; b < 256; b++) {
    uint64 v = 0;
    for(uint k = 0; k < 8; k++) v |= (uint64)(b >> (7 - k) & 1) << (8 * k);
    bitplaneSpread[b] = v;
  }
  return true;
}();

auto PPU::Line::renderBackground(PPU::IO::Background& self, uint8 source) -> void {
  if(!self.aboveEnable && !self.belowEnable) return;
  if(self.tileMode == TileMode::Mode7) return renderMode7(self, source);
  if(self.tileMode == TileMode::Inactive) return;

  uint wsConf = ppufast.wsbg(source);
  if(wsConf == 14) {
    return;
  }
  bool autoCrop = false;
  int ws = (int)ppufast.widescreen();
  if(ws > 0) {
    if(ppufast.wsOverride()) {
      ws = 0;
    } else if(wsConf == 12) {
      ws = -8;
    } else if(wsConf == 13) {
      ws = 0;
      autoCrop = true;
    } else if(wsConf == 15 || wsConf == 16) {
      //auto: a layer whose map is only one screen (256 pixels) wide can only show its own other edge
      //again in the widescreen areas (repeated menu text, title screens), so it is not widened.
      //(wider maps are left alone: their wrap-around is what Mode 7 horizons and starfields rely on)
      bool oneScreenWide = self.tileSize == 0 && !(self.screenSize & 1);
      //(but one the game scrolls sideways wraps around on screen by design, such as a sky or a sea in
      //bands moving at their own speeds, or rippling water: repeated it continues seamlessly. lines
      //left unscrolled, such as status bar text, stay as they are)
      //(only a layer that itself shows at the edges of the picture, as a sky does, and there only on lines
      //where nothing covers it at the edges but sprites or layers that are widened too: under a still
      //panel it would bring out what the panel covers, and a figure drawn on a layer would be repeated)
      //(a line whose shift happens to be a whole screen right now is still part of a scrolling layer: a sky
      //passing through 0, or a line of rippling water. it counts as scrolled if it was scrolled before on
      //this screen while other lines of the layer are shifted now (a layer that slid in and came to rest
      //at 0 as a whole, such as credits text, is a still picture again), or when scrolled lines lie close
      //both above and below it, unlike a status bar's band)
      bool scrollingLayer = false;
      bool lineScrolled = (self.hoffset & 255) || (this->y < 240 && ppufast.wsLineMoved[source][this->y]
                       && ppufast.wsOffLines[source] > 0);
      if(!lineScrolled && this->y < 240) {
        bool above = false, below = false;
        for(int d = 1; d <= 3; d++) {
          int u = (int)this->y - d, v = (int)this->y + d;
          if(u >= 0 && (ppufast.wsLineScroll[source][u] & 255)) above = true;
          if(v < 240 && (ppufast.wsLineScroll[source][v] & 255)) below = true;
        }
        lineScrolled = above && below;
      }
      //(a level layer the game clips with a window at both edges of the picture is hiding the columns
      //where it redraws the level as it scrolls, such as the rooms of Super Mario RPG, which live on a
      //one-screen map: repeated, the room would show again beside itself. the third layer, a sky there,
      //is left as it is)
      auto windowMasks = [&](int x) -> bool {
        auto& w = self.window;
        bool one = (x >= (int)io.window.oneLeft && x <= (int)io.window.oneRight) ^ w.oneInvert;
        bool two = (x >= (int)io.window.twoLeft && x <= (int)io.window.twoRight) ^ w.twoInvert;
        if(w.oneEnable && !w.twoEnable) return one;
        if(w.twoEnable && !w.oneEnable) return two;
        if(!w.oneEnable) return false;
        switch(w.mask) {
        case 0: return one | two;
        case 1: return one & two;
        case 2: return one ^ two;
        }
        return !(one ^ two);
      };
      bool edgesClipped = self.aboveEnable && self.window.aboveEnable
                       && windowMasks(0) && windowMasks(255) && !windowMasks(128);
      if(edgesClipped && source <= Source::BG2) lineScrolled = false;
      // DKC3 lakeside water uses a scrolling BG3 reflection blended with BG1.
      // Both layers must extend together even before the level layout is verified.
      // The main and sub screens swap roles below the reflection.
      const bool lakeBlend = ppufast.mmx.dkc && ppufast.mmx.dkcLayer == 1 && io.bgMode == 1
          && (source == Source::BG1 || source == Source::BG3) && io.col.blendMode
          && ((io.bg1.belowEnable && io.bg3.aboveEnable) || (io.bg1.aboveEnable && io.bg3.belowEnable))
          && io.bg1.screenAddress == 0x7000 && io.bg1.screenSize == 2
          && io.bg2.screenAddress == 0x7800 && io.bg2.screenSize == 1
          && io.bg3.screenAddress == 0x6c00 && io.bg3.screenSize == 0
          && io.bg3.tiledataAddress == 0x6000;
      if(oneScreenWide && lineScrolled && this->y < 240
      && (lakeBlend || (ppufast.wsPattern(source) && ppufast.wsEdgeLines[source] >= 16
                     && ppufast.wsEdgeShown[source][this->y])))
        oneScreenWide = false, scrollingLayer = true;
      //(a layer whose side areas come from verified level data is part of the level, wherever it is scrolled)
      bool levelData = source <= Source::BG2 && (ppufast.mmx.on[source] || ppufast.zelda.on[source]);
      if (levelData) {}
      //(Chrono Trigger world map: the layers hold nothing real beyond the picture)
      else if (ppufast.ctWorldMap && source <= Source::BG3) ws = 0;
      else if (oneScreenWide) ws = 0;
      //(a line of a scrolling one-screen layer that sits at 0 right now is still part of it, such as the
      //still bands of Contra III's shaking city, not a fixed overlay)
      else if (scrollingLayer) {}
      else if (wsConf == 15 && self.tileSize == 0 && self.hoffset == 0) ws = 0;
      else if (wsConf == 16 && self.tileSize == 0 && self.hoffset == 0 && self.voffset == 0) ws = 0;
    } else if(wsConf == 0
        || (wsConf >= 2 && wsConf <= 11 && (((wsConf % 2) != 0) == (y < (((int)(wsConf / 2)) * 40))))
        || (wsConf >= 1000 && wsConf < 3000 && ((wsConf < 2000) != (y < ((int)(wsConf % 1000)))))
        ) {
      ws = 0;
    }
  } 

  wsWide[source] = ws > 0;

  bool windowAbove[1024];
  bool windowBelow[1024];
  renderWindow(self.window, self.window.aboveEnable, windowAbove,
               ppufast.widescreen(), ppufast.strwin());
  renderWindow(self.window, self.window.belowEnable, windowBelow,
               ppufast.widescreen(), ppufast.strwin());

  bool hires = io.bgMode == 5 || io.bgMode == 6;
  bool offsetPerTileMode = io.bgMode == 2 || io.bgMode == 4 || io.bgMode == 6;
  bool directColorMode = io.col.directColor && source == Source::BG1 && (io.bgMode == 3 || io.bgMode == 4);
  uint colorShift = 3 + self.tileMode;
  int width = 256 << hires;

  uint tileHeight = 3 + self.tileSize;
  uint tileWidth = !hires ? tileHeight : 4;
  uint tileMask = 0x0fff >> self.tileMode;
  uint tiledataIndex = self.tiledataAddress >> 3 + self.tileMode;

  uint paletteBase = io.bgMode == 0 ? source << 5 : 0;
  uint paletteShift = 2 << self.tileMode;

  uint hscroll = self.hoffset;
  if(ppufast.smw.pan && !(source == Source::BG3 && (ppufast.smw.box || (ppufast.smw.hud && this->y < 32)))) hscroll += ppufast.smw.pan;
  //(Donkey Kong Country level ends: the view is moved, see dkcPan. the game's own picture then lies at
  //gx = x + lpan in 0..255, and everything decided by "inside the picture or beside it" goes by gx)
  const uint hscroll0 = hscroll;
  const int lpan = ppufast.mmx.pan && source <= Source::BG4 && io.bgMode == 1 ? ppufast.dkcLayerPan(source, self.hoffset)
                 : ppufast.zelda.pan && source <= Source::BG2 ? ppufast.zelda.pan : 0;
  hscroll += lpan;
  uint vscroll = self.voffset;
  uint hmask = (width << self.tileSize << !!(self.screenSize & 1)) - 1;
  uint vmask = (width << self.tileSize << !!(self.screenSize & 2)) - 1;

  //Super Metroid rooms are drawn from the 1024 pixel wide copy of the room layers (smwide.cpp)
  const uint16_t* smwWide = nullptr;
  if(ppufast.smw.level && !hires && !offsetPerTileMode && !self.tileSize) {
    if(source == Source::BG1) smwWide = ppufast.smw.wide[0];
    else if(source == Source::BG2 && ppufast.smw.wideBg2) smwWide = ppufast.smw.wide[1];
  }
  if(smwWide) hmask = 1023;

  uint y = this->y;
  if(self.mosaicEnable) y -= io.mosaic.size - io.mosaic.counter;
  if(hires) {
    hscroll <<= 1;
    if(io.interlace) {
      y = y << 1 | field();
      if(self.mosaicEnable) y -= io.mosaic.size - io.mosaic.counter + field();
    }
  }

  uint mosaicCounter = 1;
  uint mosaicPalette = 0;
  uint8 mosaicPriority = 0;
  uint16 mosaicColor = 0;

  auto luma = ppu.lightTable[io.displayBrightness];
  bool lastCropped = false;
  int x = 0 - (hscroll & 7) - ws;
  int xlo = -ws, xhi = width + ws;
  //A Link to the Past overworld: the side areas come from the game's area data (zelda.cpp)
  const bool zeldaSides = ws > 0 && source <= Source::BG2 && ppufast.zelda.on[source] && !hires && !offsetPerTileMode
                       // A one-pixel mosaic is transparent. Both hacks leave the flag set outdoors.
                       && (!self.mosaicEnable || (io.mosaic.size == 1 && (ppufast.zelda.shadow || ppufast.zelda.redux)))
                       && !self.tileSize && (self.hoffset & 1023) == (ppufast.zelda.scrollX[source] & 1023)
                       && (self.voffset & 1023) == (ppufast.zelda.scrollY[source] & 1023);
  //Mega Man X stages: the side areas come from the game's stage data (mmxwide.cpp). each line is
  //checked on its own at its own scroll position (layers scroll at different speeds in bands)
  bool mmxSides = ws > 0 && source <= Source::BG2 && ppufast.mmx.on[source] && !hires && !offsetPerTileMode
               && !self.mosaicEnable && !self.tileSize;
  if(mmxSides) {
    uint wrong = 0;
    for(int cx = -(int)(hscroll0 & 7); cx < 256; cx += 8) {
      int word = ppufast.mmxLineWord(source, (int)hscroll0 + cx, (int)(y + vscroll), 0);
      if(word < 0 || (uint)word != getTile(self, (cx + hscroll0) & hmask, (y + vscroll) & vmask)) wrong++;
    }
    mmxSides = wrong <= 1;
  }
  //(the other layers of the overworld then hold overlays: sky, fog or tree tops, made to repeat)
  const bool zeldaOverlay = (ppufast.zelda.on[0] || ppufast.zelda.on[1]) && !zeldaSides;
  if(ws > 0 && !hires && !offsetPerTileMode && !smwWide && !zeldaSides && !mmxSides && !zeldaOverlay && ppufast.wsNoRepeatOn()
  && ppufast.wsLayer[source].streams) {
    //a line wider than the layer's map would show the same map columns twice. for a layer the game
    //streams its level into (wsstale.cpp) the console holds nothing for the rest, so draw each column
    //once, centred on the original picture, and leave the far edges empty instead of repeating the
    //other side of the map. layers loaded once and only scrolled (skies, starfields, patterns) are
    //made to repeat and keep doing so
    int mapWidth = (int)hmask + 1;
    if(width + 2 * ws > mapWidth) {
      xlo = max(xlo, (width - mapWidth) / 2);
      xhi = min(xhi, (width + mapWidth) / 2);
    }
  }
  if(!hires && !autoCrop && !self.mosaicEnable) {
    //skip the tiles that lie entirely in the masked part of the line
    xlo = max(xlo, clipL), xhi = min(xhi, clipR);
    if(x + 8 <= xlo) x += (xlo - x) / 8 * 8;
  }
  const bool simple = ppufast.smw.cart && rscale == 1 && !hires && !ppufast.hires() && !autoCrop && !self.mosaicEnable
                   && !directColorMode && !ppufast.interlace() && ppufast.plainWindows();
  const uint64 planeMask = self.tileMode >= TileMode::BPP8 ? ~0ull : self.tileMode >= TileMode::BPP4 ? 0xffffffffull : 0xffffull;
  const uint wsAll = ppufast.widescreen();
  const bool aboveOn = self.aboveEnable, belowOn = self.belowEnable;
  //leave stale parts of a streamed map out of the side areas (wsstale.cpp)
  const bool wsCheck = ws > 0 && !hires && !offsetPerTileMode && !self.mosaicEnable && !smwWide
                    && !ppufast.smw.cart && ppufast.wsStaleOn() && ppufast.wsTag && ppufast.wsLayer[source].streams && ppufast.wsSteady[source];
  //which side's part of the map a side area tile shows (wider than the map, the side areas repeat it:
  //the far left shows the part of the map judged as the right side, see wsJudgeFrame)
  auto wsOldRight = [](int x, uint hmask) -> bool {
    int width = hmask + 1, r = ((x % width) + width) % width;
    return r >= 256 && r < 256 + (width - 256) / 2;
  };
  //(layers drawn from the game's own level data this frame, see zelda.cpp and mmxwide.cpp)
  const bool levelLayer = source <= Source::BG2 && (ppufast.mmx.on[source] || ppufast.zelda.on[source]);
  const bool wsOldCheck = ws > 0 && !hires && !offsetPerTileMode && !self.mosaicEnable && !smwWide && !zeldaSides && !mmxSides
                       && !ppufast.smw.cart && ppufast.wsOldOn() && ppufast.wsLayer[source].foreign;
  //offset per tile (Mode 2): games tilt or bend a layer by giving each column of the picture its own
  //scroll position (Star Fox tilts its sky when banking). the table only covers the original picture;
  //where its positions follow a straight line across the picture, the line is continued into the side
  //areas, so the layer keeps lining up with the picture
  bool tiltOn[2] = {false, false};
  double tiltA[2] = {0, 0}, tiltB[2] = {0, 0};
  if(offsetPerTileMode && io.bgMode == 2 && ws > 0 && !hires) {
    uint validBit = 0x2000 << source;
    for(uint k : range(2)) {
      int vals[31];
      bool all = true;
      for(uint c = 0; c < 31 && all; c++) {
        uint w = getTile(io.bg3, c * 8 + (io.bg3.hoffset & ~7), io.bg3.voffset + k * 8);
        if(!(w & validBit)) { all = false; break; }
        int v = w & 0x3ff;
        if(c) {  //(positions wrap at 1024)
          while(v - vals[c - 1] >= 512) v -= 1024;
          while(v - vals[c - 1] < -512) v += 1024;
        }
        vals[c] = v;
      }
      if(!all) continue;
      //least squares line over picture columns 1..31 (table entry c is used from column c + 1)
      double sx = 0, sy = 0, sxx = 0, sxy = 0;
      for(uint c : range(31)) { double t = c + 1; sx += t, sy += vals[c], sxx += t * t, sxy += t * vals[c]; }
      double b = (31 * sxy - sx * sy) / (31 * sxx - sx * sx), a = (sy - b * sx) / 31;
      double worst = 0;
      for(uint c : range(31)) worst = max(worst, fabs(vals[c] - (a + b * (c + 1))));
      if(worst > 1.5) continue;
      tiltOn[k] = true, tiltA[k] = a, tiltB[k] = b;
    }
  }
  while(x < xhi) {
    const int gx = x + lpan;
    uint hoffset = x + hscroll;
    uint voffset = y + vscroll;
    //(the first column of the picture has no table entry and is never tilted; Super FX games hide it
    //behind their frame, so where the frame is left out (wsFrameTiles) it is tilted as well)
    bool frameGone = ppufast.wsFrameWord[0] >= 0 || ppufast.wsFrameWord[1] >= 0 || ppufast.wsFrameWord[2] >= 0 || ppufast.wsFrameWord[3] >= 0;
    if(offsetPerTileMode && (tiltOn[0] || tiltOn[1]) && (x + 8 <= 0 || x >= 256 || (frameGone && x + (int)(hscroll & 7) < 8))) {
      int offsetX = x + (int)(hscroll & 7);
      int t = offsetX >= 0 ? offsetX >> 3 : -((7 - offsetX) >> 3);
      if(tiltOn[0]) hoffset = offsetX + ((int)lround(tiltA[0] + tiltB[0] * t) & ~7);
      if(tiltOn[1]) voffset = y + (int)lround(tiltA[1] + tiltB[1] * t);
    } else if(offsetPerTileMode) {
      uint validBit = 0x2000 << source;
      uint offsetX = x + (hscroll & 7);
      if(offsetX >= 8) {  //first column is exempt
        uint hlookup = getTile(io.bg3, (offsetX - 8) + (io.bg3.hoffset & ~7), io.bg3.voffset + 0);
        if(io.bgMode == 4) {
          if(hlookup & validBit) {
            if(!(hlookup & 0x8000)) {
              hoffset = offsetX + (hlookup & ~7);
            } else {
              voffset = y + hlookup;
            }
          }
        } else {
          uint vlookup = getTile(io.bg3, (offsetX - 8) + (io.bg3.hoffset & ~7), io.bg3.voffset + 8);
          if(hlookup & validBit) {
            hoffset = offsetX + (hlookup & ~7);
          }
          if(vlookup & validBit) {
            voffset = y + vlookup;
          }
        }
      }
    }
    hoffset &= hmask;
    voffset &= vmask;

    if(wsOldCheck && (gx + 8 <= 0 || gx >= 256) && wsOld(source, self, hoffset, voffset, wsOldRight(gx, hmask))) {
      x += 8;  //left over from an earlier screen (wsstale.cpp)
      continue;
    }

    if(wsCheck && !zeldaSides && !mmxSides && (gx + 8 <= 0 || gx >= 256)
    && wsStale(self, hoffset, voffset, x + (int)hscroll, (int)(y + vscroll), hmask, vmask)) {
      x += 8;  //only tiles wholly in the side areas: the original picture is never changed
      continue;
    }

    //(never written map memory, see wsJudgeFrame. where another layer's map was never written at all,
    //its room or level has ended, and this layer is left out as well)
    if(ws > 0 && (gx + 8 <= 0 || gx >= 256) && !hires && !offsetPerTileMode && ppufast.wsOldOn() && !levelLayer) {
      bool outside = false;
      for(uint n = 0; n < 4 && !outside; n++) {
        const auto& layer = ppufast.wsLayer[n];
        PPU::IO::Background& other = n == 0 ? io.bg1 : n == 1 ? io.bg2 : n == 2 ? io.bg3 : io.bg4;
        if(other.tileMode == TileMode::Inactive || other.tileMode == TileMode::Mode7 || other.screenAddress != layer.screenAddress) continue;
        if(n <= 1 && (ppufast.mmx.on[n] || ppufast.zelda.on[n])) continue;  //(drawn from the game's own data)
        if(n != source && (!(other.aboveEnable || other.belowEnable) || !wsWide[n] || !ppufast.wsWritesKnown || !ppufast.wsAge)) continue;
        uint ohmask = (width << other.tileSize << !!(other.screenSize & 1)) - 1;
        uint ovmask = (width << other.tileSize << !!(other.screenSize & 2)) - 1;
        if(!layer.zeroSide[wsOldRight(gx, ohmask)]) continue;
        uint ox = n == source ? hoffset : ((uint)(x + 4) + other.hoffset) & ohmask;
        uint oy = n == source ? voffset : (y + other.voffset) & ovmask;
        if(getTile(other, ox, oy)) continue;
        if(n == source) { outside = true; continue; }
        //(the other layer's word must never have been written: a word 0 the game wrote is an empty tile
        //of its level, with this layer showing through)
        uint tileSize = 3 + other.tileSize;
        uint tileX = ox >> tileSize, tileY = oy >> tileSize;
        uint offset = (tileY & 0x1f) << 5 | (tileX & 0x1f);
        if(tileX & 0x20) offset += other.screenSize & 1 ? 32 << 5 : 0;
        if(tileY & 0x20) offset += other.screenSize & 2 ? 32 << 5 + (other.screenSize & 1) : 0;
        outside = ppufast.wsAge[(other.screenAddress + offset) & 0x7fff] == 0;
      }
      if(outside) { x += 8; continue; }
    }

    //(only one copy of a single object on a two screen wide layer, see wsFrameTiles)
    if(ws > 0 && (gx + 8 <= 0 || gx >= 256) && ppufast.wsObjectOn[source] && !hires && !offsetPerTileMode && !levelLayer
    && self.screenAddress == ppufast.wsObjectMap[source] && self.hoffset == ppufast.wsObjectH[source]
    && (x + 8 <= ppufast.wsObjectX[source] || x >= ppufast.wsObjectX[source] + 256)) {
      x += 8;
      continue;
    }

    //(the frame a Super FX game draws around its 3D view, see wsFrameTiles)
    if(ppufast.wsFrameWord[source] >= 0 && x + 8 > 0 && x < 256 && (x < 16 || x + 8 > 240)
    && getTile(self, hoffset, voffset) == (uint)ppufast.wsFrameWord[source]) {
      x += 8;
      continue;
    }

    int zeldaWord = -2;
    if(zeldaSides && (gx + 8 <= 0 || gx >= 256)) {
      zeldaWord = ppufast.zeldaTile(source, gx, (int)y);
      if(zeldaWord < 0) { x += 8; continue; }  //beyond the edge of the area: nothing there
    } else if(mmxSides && (gx + 8 <= 0 || gx >= 256)) {
      zeldaWord = ppufast.mmxLineWord(source, (int)hscroll + x, (int)(y + vscroll), gx < 0 ? -1 : 1);
      if(zeldaWord < 0) { x += 8; continue; }  //beyond the edge of the stage
    }

    uint tileNumber = zeldaWord >= 0 ? (uint)zeldaWord : smwWide ? smwWide[(voffset >> 3 & 31) * 128 + (hoffset >> 3 & 127)] : getTile(self, hoffset, voffset);
    uint mirrorY = tileNumber & 0x8000 ? 7 : 0;
    uint mirrorX = tileNumber & 0x4000 ? 7 : 0;
    uint8 tilePriority = self.priority[bool(tileNumber & 0x2000)];
    uint paletteNumber = tileNumber >> 10 & 7;
    uint paletteIndex = paletteBase + (paletteNumber << paletteShift) & 0xff;

    if(tileWidth  == 4 && (bool(hoffset & 8) ^ bool(mirrorX))) tileNumber +=  1;
    if(tileHeight == 4 && (bool(voffset & 8) ^ bool(mirrorY))) tileNumber += 16;
    tileNumber = (tileNumber & 0x03ff) + tiledataIndex & tileMask;

    uint16 address;
    address = ppu.vramExt((tileNumber << colorShift) + (voffset & 7 ^ mirrorY)) /*& 0x7fff*/;

    uint64 data;
    data  = (uint64)ppu.vram[address +  0] <<  0;
    data |= (uint64)ppu.vram[address +  8] << 16;
    data |= (uint64)ppu.vram[address + 16] << 32;
    data |= (uint64)ppu.vram[address + 24] << 48;

    if(simple) {
      //the common case (no mosaic, hires, direct colour or cropping, rendered at the original
      //resolution): decode the whole tile row at once and write its pixels directly
      uint64 d = data & planeMask;
      if(!d) { x += 8; continue; }  //fully transparent tile row
      uint64 colors = bitplaneSpread[d & 255] | bitplaneSpread[d >> 8 & 255] << 1;
      if(self.tileMode >= TileMode::BPP4) {
        colors |= bitplaneSpread[d >> 16 & 255] << 2 | bitplaneSpread[d >> 24 & 255] << 3;
        if(self.tileMode >= TileMode::BPP8) {
          colors |= bitplaneSpread[d >> 32 & 255] << 4 | bitplaneSpread[d >> 40 & 255] << 5
                 |  bitplaneSpread[d >> 48 & 255] << 6 | bitplaneSpread[d >> 56 & 255] << 7;
        }
      }
      if(mirrorX) colors = __builtin_bswap64(colors);
      const bool inside = x >= xlo && x + 8 <= xhi;
      for(uint tileX = 0; tileX < 8; tileX++, x++, colors >>= 8) {
        uint color = colors & 255;
        if(!color) continue;
        if(!inside && (x < xlo || x >= xhi)) continue;
        uint px = x + wsAll;
        bool plotA = aboveOn && !windowAbove[px] && tilePriority > above[px].priority;
        bool plotB = belowOn && !windowBelow[px] && tilePriority > below[px].priority;
        if(!plotA && !plotB) continue;
        uint32 c = luma[cgram[paletteIndex + color]];
        if(plotA) above[px] = {source, tilePriority, c};
        if(plotB) below[px] = {source, tilePriority, c};
      }
      continue;
    }

    for(uint tileX = 0; tileX < 8; tileX++, x++) {
      if(x < xlo || x >= xhi) continue;
      if(--mosaicCounter == 0) {
        uint color, shift = mirrorX ? tileX : 7 - tileX;
      /*if(self.tileMode >= TileMode::BPP2)*/ {
          color  = data >> shift +  0 &   1;
          color += data >> shift +  7 &   2;
        }
        if(self.tileMode >= TileMode::BPP4) {
          color += data >> shift + 14 &   4;
          color += data >> shift + 21 &   8;
        }
        if(self.tileMode >= TileMode::BPP8) {
          color += data >> shift + 28 &  16;
          color += data >> shift + 35 &  32;
          color += data >> shift + 42 &  64;
          color += data >> shift + 49 & 128;
        }

        mosaicCounter = self.mosaicEnable ? io.mosaic.size : 1;
        mosaicPalette = color;
        mosaicPriority = tilePriority;
        if(directColorMode) {
          mosaicColor = directColor(paletteNumber, mosaicPalette);
        } else {
          mosaicColor = cgram[paletteIndex + mosaicPalette];
        }
      }
      if(!mosaicPalette) { lastCropped = false; continue; };
      if(autoCrop && (lastCropped || x < 8 || x > 255-8) && mosaicColor == 0) { lastCropped = true; continue; } else { lastCropped = false; }

      uint32 mctc = luma[mosaicColor];

      if(!hires) {
        if(ppufast.hires() && ppufast.hd()) {
          // In hires mode non-hires backgrounds seem to be rendered on every second pixel (see water in Kirby)
          if(self.aboveEnable && !windowAbove[ppufast.winXad(x, false)]) plotHD(above, x, source, mosaicPriority, mctc, true, true);
          if(self.aboveEnable && !windowAbove[ppufast.winXad(x, false)]) plotHD(below, x, source, mosaicPriority, mctc, true, true);
          // So we force low priority for half of every pixel
          if(self.aboveEnable && !windowAbove[ppufast.winXad(x, false)]) plotHD(above, x, source, self.priority[0], mctc, true, false);
          if(self.aboveEnable && !windowAbove[ppufast.winXad(x, false)]) plotHD(below, x, source, self.priority[0], mctc, true, false);
        } else {
          if(self.aboveEnable && !windowAbove[ppufast.winXad(x, false)]) plotAbove(x, source, mosaicPriority, mctc);
          if(self.belowEnable && !windowBelow[ppufast.winXad(x, true)]) plotBelow(x, source, mosaicPriority, mctc);
        }
      } else {
        int X = x / 2;
        if(!ppufast.hd()) {
          if(x & 1) {
            if(self.aboveEnable && !windowAbove[ppufast.winXad(X, false)]) plotAbove(X, source, mosaicPriority, mctc);
          } else {
            if(self.belowEnable && !windowBelow[ppufast.winXad(X, true)]) plotBelow(X, source, mosaicPriority, mctc);
          }
        } else {
          if(self.aboveEnable && !windowAbove[ppufast.winXad(X, false)]) plotHD(above, X, source, mosaicPriority, mctc, true, x & 1);
          if(self.belowEnable && !windowBelow[ppufast.winXad(X, true)]) plotHD(below, X, source, mosaicPriority, mctc, true, x & 1);
        }
      }
    }
  }
}

auto PPU::Line::getTile(PPU::IO::Background& self, uint hoffset, uint voffset) -> uint {
  bool hires = io.bgMode == 5 || io.bgMode == 6;
  uint tileHeight = 3 + self.tileSize;
  uint tileWidth = !hires ? tileHeight : 4;
  uint screenX = self.screenSize & 1 ? 32 << 5 : 0;
  uint screenY = self.screenSize & 2 ? 32 << 5 + (self.screenSize & 1) : 0;
  uint tileX = hoffset >> tileWidth;
  uint tileY = voffset >> tileHeight;
  uint offset = (tileY & 0x1f) << 5 | (tileX & 0x1f);
  if(tileX & 0x20) offset += screenX;
  if(tileY & 0x20) offset += screenY;
  return ppu.vram[ppu.vramExt(self.screenAddress + offset) /*& 0x7fff*/];
}
