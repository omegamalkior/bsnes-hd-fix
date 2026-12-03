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

//a layer as the game shows it: as the middle of the last frame was drawn (games set up their maps and
//scroll positions during the frame, for status bars and split screens), else the registers now
auto PPU::wsBg(uint n) -> IO::Background& {
  if(wsMidValid) return wsMidBg[n];
  return n == 0 ? io.bg1 : n == 1 ? io.bg2 : n == 2 ? io.bg3 : io.bg4;
}

auto PPU::wsReset() -> void {
  if(wsTag) memory::fill<WsMapTag>(wsTag, 32768);
  if(wsAge) memory::fill<uint32>(wsAge, 32768);
  for(auto& layer : wsLayer) layer = {};
  wsFrame = 1;
  for(uint n : range(4)) wsCutValid[n] = false, wsRestFrames[n] = 0, wsTurning[n] = false;
  wsShown = false, wsDarkFrom = 0, wsShownFrom = 0;
  wsMidValid = false;
  for(uint n : range(4)) for(uint y : range(240)) wsEdgeShown[n][y] = true, wsEdgeSelf[n][y] = false;
  for(uint n : range(4)) for(uint y : range(240)) wsLineScroll[n][y] = 0;
  for(uint n : range(4)) wsOffLines[n] = 0;
  for(uint n : range(4)) wsScrolled[n] = false, wsScrollFrames[n] = 0;
  for(uint n : range(4)) wsTravelled[n] = 0, wsTorn[n] = 0;
  for(uint n : range(4)) for(uint y : range(240)) wsLineTouched[n][y] = false;
  for(uint n : range(4)) for(uint y : range(240)) wsLineMoved[n][y] = false;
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
  for(uint n : range(4)) {
    auto& bg = wsBg(n);
    uint16 h = bg.hoffset & 1023, v = bg.voffset & 1023;
    //(a layer not shown as a tile map in this mode keeps what it had: games switch a layer to another map
    //while it is off or in Mode 7, and that is a new screen as well once it is shown again)
    if(bg.tileMode == TileMode::Inactive || bg.tileMode == TileMode::Mode7) continue;
    if(wsCutValid[n]) {
      int dh = (int)((h - wsCutH[n]) & 1023), dv = (int)((v - wsCutV[n]) & 1023);
      if(dh >= 512) dh -= 1024;
      if(dv >= 512) dv -= 1024;
      //(on a map one screen (256 pixels) wide or high, a jump by a whole screen along it shows the same
      //picture: a game may wrap the scroll of a one-screen pattern at 256, as Super Mario RPG's name
      //screen does, and that is not a new screen. larger maps keep it: games warp by whole rooms there)
      if(!(bg.screenSize & 1) && !bg.tileSize) dh = ((dh % 256) + 256 + 128) % 256 - 128;
      if(!(bg.screenSize & 2) && !bg.tileSize) dv = ((dv % 256) + 256 + 128) % 256 - 128;
      //(a layer scrolled line by line, such as waves, jumps about every frame without changing screens)
      bool steady = true;
      int first = -1;
      for(uint y = 1; y < 224 && steady; y++) {
        const auto& lio = lines[y].io;
        const auto& lb = n == 0 ? lio.bg1 : n == 1 ? lio.bg2 : n == 2 ? lio.bg3 : lio.bg4;
        if(lio.displayDisable || (!lb.aboveEnable && !lb.belowEnable)) continue;
        if(first < 0) first = lb.hoffset & 1023;
        else if((lb.hoffset & 1023) != first) steady = false;
      }
      bool cut = steady && (abs(dh) >= wsCutPixels || abs(dv) >= wsCutPixels);
      //(switching the layer to another map in memory is a new screen too)
      if(bg.screenAddress != wsCutAddr[n] || bg.screenSize != wsCutSize[n]) cut = true;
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
        wsScrollFrames[n] = 0;  //(scrolling before a new screen says nothing about it)
        wsTravelled[n] = 0, wsTorn[n] = 0;
        for(uint y : range(240)) wsLineTouched[n][y] = false;
        for(uint y : range(240)) wsLineMoved[n][y] = false;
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
    wsCutAddr[n] = bg.screenAddress, wsCutSize[n] = bg.screenSize;
  }
  wsShown = shown;
}

//leftovers are only left out when they look like another screen. the tiles of a sky, a pattern or a
//floor are the same ones the picture itself shows, so a layer whose old side tiles are mostly tiles
//also inside the picture keeps them: they continue what is on screen
//(games with Mode 7 scenes keep panoramas above the horizon, rebuilt as the view turns: never judged)
auto PPU::wsJudgeFrame() -> void {
  //(a Mode 7 scene, not a few Mode 7 lines used as a bar or a border)
  bool mode7 = wsMode7Seen >= 32;
  wsMode7Seen = 0;
  for(uint n : range(4)) {
    auto& layer = wsLayer[n];
    layer.foreign = false;
    layer.foreignSide[0] = layer.foreignSide[1] = false;
    layer.zeroSide[0] = layer.zeroSide[1] = false;
    auto& bg = wsBg(n);
    if(mode7 || !wsAge || !wsExt || bg.tileMode == TileMode::Mode7 || bg.tileMode == TileMode::Inactive) continue;
    if(layer.scene && (bg.screenAddress != layer.screenAddress || bg.screenSize != layer.screenSize)) continue;
    uint tile = 8 << bg.tileSize;
    //judged at the scroll position each line of the last frame had (status bars and bands are often
    //scrolled differently from the rest)
    auto lineBg = [&](uint py) -> const IO::Background& {
      const auto& lio = lines[min(py, 223u)].io;
      return n == 0 ? lio.bg1 : n == 1 ? lio.bg2 : n == 2 ? lio.bg3 : lio.bg4;
    };
    auto lineScroll = [&](uint py, uint16& sh, uint16& sv) {
      const auto& lb = lineBg(py);
      sh = lb.hoffset, sv = lb.voffset;
    };
    //(lines drawn from another map, such as a status bar, are not part of this layer's side areas)
    auto lineOwn = [&](uint py) -> bool {
      const auto& lb = lineBg(py);
      return lb.screenAddress == bg.screenAddress && lb.screenSize == bg.screenSize && lb.tileMode == bg.tileMode;
    };
    uint mapW = (bg.screenSize & 1 ? 64 : 32) * tile, mapH = (bg.screenSize & 2 ? 64 : 32) * tile;
    auto word = [&](uint px, uint py) -> uint {  //map word address at map pixel position
      px &= mapW - 1, py &= mapH - 1;
      uint tx = px / tile, ty = py / tile;
      uint offset = (ty & 31) << 5 | (tx & 31);
      if(tx & 32) offset += 1024;
      if(ty & 32) offset += bg.screenSize & 1 ? 2048 : 1024;
      return (bg.screenAddress + offset) & 0x7fff;
    };
    auto wordAt = [&](int px, uint py) -> uint {  //map word at picture position (px, py)
      uint16 sh, sv;
      lineScroll(py, sh, sv);
      return word(sh + px, sv + py);
    };
    //the tiles inside the picture
    static uint64 seen[1024];
    memory::fill<uint64>(seen, 1024);
    uint palettes = 0;  //palettes the picture's tiles use
    uint32 pictureAge = ~0u;  //when the oldest tile inside the picture was written
    for(uint py = 0; py < 224; py += tile) for(uint px = 0; px < 256 + tile; px += tile) {
      if(!lineOwn(py)) continue;
      uint16 w = vram[wordAt(px, py)];
      pictureAge = min(pictureAge, wsAge[wordAt(px, py)]);
      seen[w >> 6] |= 1ull << (w & 63);
      if(w) palettes |= 1 << (w >> 10 & 7);
    }
    //each side area: its tiles (after a cut: only those not written since), each different tile counted
    //once. a sky or a pattern repeats a few tiles the picture also shows; another screen, or garbage
    //(map memory the game never wrote for this layer, or uses for something else), is mostly tiles of its own
    //(always the whole rest of the map, half of it on each side, whatever the aspect ratio: every ratio
    //shows the same verdict, and further out the map repeats, so parts of the side areas beyond that
    //half show the other side's part of the map)
    int ext = (int)(mapW - 256) / 2;
    //how coherent a region is: how often neighbouring tiles share a palette, and have nearby tile
    //numbers. art is drawn in coherent pieces; garbage is not
    auto coherence = [&](int x0, int x1, uint& pairs, uint& samePalette, uint& near) {
      pairs = samePalette = near = 0;
      for(uint py = 0; py + tile < 224; py += tile) {
        if(!lineOwn(py) || !lineOwn(py + tile)) continue;
        for(int px = x0; px + (int)tile < x1; px += (int)tile) {
          uint16 a = vram[wordAt(px, py)];
          if(!a) continue;
          uint16 others[2] = {vram[wordAt(px + tile, py)], vram[wordAt(px, py + tile)]};
          for(uint16 o : others) {
            if(!o) continue;
            pairs++;
            samePalette += (a >> 10 & 7) == (o >> 10 & 7);
            near += abs((int)(a & 1023) - (int)(o & 1023)) <= 16;
          }
        }
      }
    };
    uint picPairs, picSame, picNear;
    coherence(0, 256, picPairs, picSame, picNear);
    uint olds = 0;
    for(uint side : range(2)) {
      //all: every tile in the side area; old: only those not written since the screen began
      uint all = 0, allKnown = 0, allUnseen = 0, old = 0, oldKnown = 0, older = 0, olderKnown = 0;
      //(the last bulk load of this map, if it wrote the whole picture: the screen being shown was loaded
      //then, whether or not the camera cut. it can lie before the cut, as when a scene goes on in a level
      //loaded earlier, or after it, as when a game loads its next room without moving the camera)
      uint32 load = layer.loaded && pictureAge >= layer.loaded && layer.loaded != layer.scene ? layer.loaded : 0;
      uint cells = 0, zeros = 0;
      static uint64 counted[1024];
      memory::fill<uint64>(counted, 1024);
      for(uint py = 0; py < 224; py += tile) {
        if(!lineOwn(py)) continue;
        for(int px = side ? 256 : -ext; px < (side ? 256 + ext : -(int)tile + 1); px += tile) {
          uint a = wordAt(px, py);
          uint16 w = vram[a];
          cells++, zeros += !w;
          if(!w || counted[w >> 6] >> (w & 63) & 1) continue;
          counted[w >> 6] |= 1ull << (w & 63);
          bool known = seen[w >> 6] >> (w & 63) & 1;
          all++, allKnown += known;
          if(!(palettes >> (w >> 10 & 7) & 1)) allUnseen++;
          if(layer.scene && wsAge[a] < layer.scene) old++, oldKnown += known;
          if(load && wsAge[a] < load) older++, olderKnown += known;
        }
      }
      //after a cut: leftovers of the screen before (only the tiles not written since are left out)
      uint8 mode = 0;
      //(what was written before the load is judged by itself as well: the tiles since may continue the
      //picture while those from before do not. Secret of Mana keeps a few columns of an earlier area at
      //the far end of its map, The Lost Vikings 2 two columns it wrote just before loading the level.
      //the later of the two moments is tried first: it leaves out more)
      bool byScene = layer.scene && old && oldKnown * 100 < old * 45;
      //(next to none of them shown in the picture: games also redraw the picture as a whole in the middle
      //of a level and keep the scenery they streamed in beside it before, as Yoshi's Island and Mega Man X do)
      bool byLoad = older >= 8 && olderKnown * 100 < older * 5;
      layer.oldBefore[side] = layer.scene;
      if(byLoad && (load > layer.scene || !byScene)) mode = 1, layer.oldBefore[side] = load;
      else if(byScene) mode = 1;
      //at any time: what is plainly unrelated to the picture (garbage: map memory the game never wrote
      //for this layer, or uses for something else) -- tiles the picture does not show, many of them in
      //colours (palettes) the picture does not use at all. new scenery coming into view uses the level's
      //own colours. the whole side area of the layer is left out
      uint minimum = 48 / (tile / 8) / (tile / 8);  //(16x16 tiles: a quarter as many)
      if(!mode && all >= min(minimum, 16u)) {
        //almost nothing the picture shows, mostly in colours it does not use: a stray copy of other art
        uint pairs, same, near;
        coherence(side ? 256 : -ext, side ? 256 + ext : 0, pairs, same, near);
        bool lessCoherent = pairs >= minimum && picPairs >= minimum
                         && near * 100 * picPairs <= (picNear * 100 - picPairs * 10) * pairs;
        //(a layer the picture shows nothing of has no colours or tiles to compare with: scenery about to
        //come into view on it is not judged so)
        bool unrelated = palettes && all >= minimum && ((allKnown * 100 < all * 3 && allUnseen * 100 >= all * 60)
                                         //(or little the picture shows, much of it in other colours, and in
                                         //pieces less coherent than the picture's: new scenery coming into
                                         //view in colours of its own is drawn as coherently as the rest)
                                         || (allKnown * 100 < all * 25 && allUnseen * 100 >= all * 40 && lessCoherent));
        //little the picture shows, and much less coherent than the picture: garbage
        bool incoherent = palettes && pairs >= minimum && picPairs >= minimum && allKnown * 100 < all * 25
                       && same * 100 * picPairs <= (picSame * 100 - picPairs * 20) * pairs
                       && near * 100 * picPairs <= (picNear * 100 - picPairs * 20) * pairs;
        //a still screen (a menu, a game over screen) whose side areas show next to nothing the picture
        //shows: another screen's text or pieces. (a level still being entered continues the picture
        //with the same blocks, and its new scenery comes with scrolling)
        //(art running on across the edge of the picture, such as a big boss drawn on a layer, belongs to it)
        uint edges = 0, contacts = 0;
        for(uint py = 0; py < 224; py += tile) {
          if(!lineOwn(py)) continue;
          uint16 in = vram[wordAt(side ? 256 - (int)tile : 0, py)];
          uint16 out = vram[wordAt(side ? 256 : -(int)tile, py)];
          edges += in != 0, contacts += in && out;
        }
        bool still = !wsMoving(n) && all >= 16 && allKnown * 100 < all * 3 && contacts * 4 < max(edges, 1u);
        if(unrelated || incoherent || still) mode = 2;
      }
      //leftovers left out, and all that remains is a sliver right beside the picture (at most 32 pixels,
      //with nothing further out): the margin a game's loader writes around a screen, never meant to be
      //seen, which in a one-screen room holds copies of the room's own edge (The Lost Vikings 2 ship
      //screen). a strip of scenery with black beyond it is no use either: the whole side is left out
      //(a level being streamed grows past it as soon as the camera moves on)
      if(mode == 1) {
        bool sliver = true, any = false;
        for(int c = 0; c * (int)tile < ext && sliver; c++) {
          int px = side ? 256 + c * (int)tile : -(c + 1) * (int)tile;
          bool fresh = false;
          for(uint py = 0; py < 224 && !fresh; py += tile) {
            if(!lineOwn(py)) continue;
            uint a = wordAt(px, py);
            if(vram[a] && wsAge[a] >= layer.oldBefore[side]) fresh = true;
          }
          if(fresh) any = true;
          if(fresh && (c + 1) * (int)tile > 32) sliver = false;
        }
        if(sliver && any) mode = 2;
      }
      layer.foreignSide[side] = mode;
      //map word 0 (tile 0) is what map memory holds where nothing was written. most games keep tile 0
      //blank, but some keep graphics there (Spider-Man: Maximum Carnage), which would fill the side
      //areas. on a layer whose picture never uses word 0, it is left out of the side areas
      layer.zeroSide[side] = zeros && !(seen[0] & 1);
      if(side == 0) layer.judgedOld = all, layer.judgedKnown = allKnown;
    }
    layer.foreign = layer.foreignSide[0] || layer.foreignSide[1];
  }
}

//Super FX games (Star Fox) draw their 3D view on a layer inside a frame of solid black tiles, two
//columns wide on each side. the layers behind it (sky, mountains) are complete, and in widescreen they
//go on beside the frame, so the frame stands as two black bars between the view and the side areas.
//with widescreen on, the frame is left out, so the backdrop runs on without a break (the 3D view itself
//is drawn by the chip at its original width)
auto PPU::wsFrameTiles() -> void {
  //a layer two screens wide (512 pixels) with one half empty holds a single object in the other half,
  //such as a boss drawn on a background layer (Demon's Crest). the side areas together are wider than
  //the half off screen, so the object would show twice: once joined to the part in the picture, and once
  //more on the other side. only the copy joined to the picture (or, off screen, the nearest) is shown
  for(uint n : range(4)) {
    wsObjectOn[n] = false;
    auto& bg = wsBg(n);
    if(!wsExt || bg.tileMode > TileMode::BPP8 || bg.tileSize || (bg.screenSize & 1) == 0) continue;
    //(a layer the game streams its level into holds only the part around the picture: not an object)
    if(wsLayer[n].streams) continue;
    uint filled[2] = {};
    uint rows = (224 + (bg.voffset & 7) + 7) >> 3;  //(the map rows the picture shows)
    for(uint ty : range(rows)) {
      uint row = ((bg.voffset >> 3) + ty) & (bg.screenSize & 2 ? 63 : 31);
      uint rowBase = (row & 31) * 32 + (row & 32 ? 2048 : 0);  //(a map two screens tall: the lower ones)
      for(uint half : range(2)) {
        for(uint tx : range(32)) filled[half] += vram[(bg.screenAddress + rowBase + half * 1024 + tx) & 0x7fff] != 0;
      }
    }
    if((filled[0] == 0) == (filled[1] == 0)) continue;
    //(the empty half shows tile 0: only empty if tile 0 is blank, some games fill a wall with it)
    uint bpp = 2 << bg.tileMode;
    bool blank = true;
    for(uint i : range(4 * bpp)) if(vram[(bg.tiledataAddress + i) & 0x7fff]) blank = false;
    if(!blank) continue;
    int object = filled[0] ? 0 : 256;                 //where the object half is in the map
    int h = bg.hoffset & 511;
    int start = ((object - h) % 512 + 512) % 512;     //one copy, in 0..511
    //(the copy joined to the picture: the one overlapping it. copies are 512 pixels apart, so one of
    //them always overlaps the 256 pixel picture, unless both just touch its edges)
    if(start > 256) start -= 512;
    wsObjectOn[n] = true, wsObjectX[n] = start, wsObjectMap[n] = bg.screenAddress, wsObjectH[n] = bg.hoffset;
  }

  for(auto& w : wsFrameWord) w = -1;
  if(!cartridge.has.SuperFX || !wsExt || wsMode7Seen) return;
  for(uint n : range(4)) {
    auto& bg = wsBg(n);
    if(bg.tileMode > TileMode::BPP8 || bg.tileSize || (bg.hoffset & 7)) continue;
    auto word = [&](uint px, uint py) -> uint16 {
      uint mx = ((bg.hoffset + px) >> 3) & 63, my = ((bg.voffset + py) >> 3) & 63;
      uint offset = (my & 31) << 5 | (mx & 31);
      if(mx & 32 && bg.screenSize & 1) offset += 1024;
      if(my & 32 && bg.screenSize & 2) offset += bg.screenSize & 1 ? 2048 : 1024;
      return vram[(bg.screenAddress + offset) & 0x7fff];
    };
    int frame = -1;
    uint rows = 0, inner = 0;
    for(uint py = 24; py < 200; py += 8) {
      uint16 w = word(0, py);
      if(w != word(8, py) || w != word(240, py) || w != word(248, py)) continue;
      if(frame < 0) frame = w;
      if(w != frame) continue;
      rows++;
      inner += word(16, py) != w;
    }
    if(frame <= 0 || rows < 16 || inner * 2 < rows) continue;
    //(a solid tile: every pixel the same colour)
    uint bpp = 2 << bg.tileMode;
    uint base = (bg.tiledataAddress + (frame & 1023) * 4 * bpp) & 0x7fff;
    bool solid = true;
    for(uint r : range(8)) {
      for(uint p = 0; p < bpp / 2 && solid; p++) {
        uint16 d = vram[(base + p * 8 + r) & 0x7fff];
        uint16 d0 = vram[(base + p * 8) & 0x7fff];
        if(d != d0 || ((d & 0xff) != 0 && (d & 0xff) != 0xff) || ((d >> 8) != 0 && (d >> 8) != 0xff)) solid = false;
      }
    }
    if(solid) wsFrameWord[n] = frame;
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
  bool tagged = false;
  for(uint n : range(4)) {
    auto& bg = wsBg(n);
    auto& layer = wsLayer[n];
    if(bg.tileMode == TileMode::Mode7 || bg.tileMode == TileMode::Inactive) continue;
    uint words = 1024 << ((bg.screenSize & 1) + (bg.screenSize >> 1 & 1));
    if(((address - bg.screenAddress) & 0x7fff) >= words) continue;
    if(bg.screenAddress != layer.screenAddress || bg.screenSize != layer.screenSize) {
      uint32 scene = layer.scene;
      layer = {};  //the layer now uses a different map: start over (keeping when its screen began)
      layer.screenAddress = bg.screenAddress;
      layer.screenSize = bg.screenSize;
      layer.scene = scene;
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
      //(a load spread over a few frames is one load)
      if(wsFrame - layer.loadedLast > 8) layer.loaded = wsFrame;
      layer.loadedLast = wsFrame;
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
auto PPU::Line::wsOld(uint source, PPU::IO::Background& self, uint hoffset, uint voffset, bool right) const -> bool {
  const auto& layer = ppufast.wsLayer[source];
  if(!layer.foreignSide[right] || !ppufast.wsAge) return false;
  if(layer.foreignSide[right] == 2) return true;  //unrelated to the picture altogether
  if(self.screenAddress != layer.screenAddress || self.screenSize != layer.screenSize) return false;
  uint tileSize = 3 + self.tileSize;
  uint screenX = self.screenSize & 1 ? 32 << 5 : 0;
  uint screenY = self.screenSize & 2 ? 32 << 5 + (self.screenSize & 1) : 0;
  uint tileX = hoffset >> tileSize;
  uint tileY = voffset >> tileSize;
  uint offset = (tileY & 0x1f) << 5 | (tileX & 0x1f);
  if(tileX & 0x20) offset += screenX;
  if(tileY & 0x20) offset += screenY;
  return ppufast.wsAge[(self.screenAddress + offset) & 0x7fff] < layer.oldBefore[right];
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
