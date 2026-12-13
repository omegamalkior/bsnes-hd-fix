//performance-focused, scanline-based, parallelized implementation of PPU

//limitations:
//* mid-scanline effects not support
//* vertical mosaic coordinates are not exact

#ifndef BSNES_HD_LINE_PIXELS
#define BSNES_HD_LINE_PIXELS 61440  //see emulator/hdtoolkit.hpp
#endif

#define PPU PPUfast

struct PPU : PPUcounter {
  alwaysinline auto interlace() const -> bool;
  alwaysinline auto overscan() const -> bool;
  alwaysinline auto vdisp() const -> uint;
  alwaysinline auto hires() const -> bool;
  alwaysinline auto hd() const -> bool;
  alwaysinline auto ss() const -> bool;
  alwaysinline auto hdScale() const -> uint;
  alwaysinline auto hdPerspective() const -> uint;
  alwaysinline auto hdSupersample() const -> uint;
  alwaysinline auto hdMosaic() const -> uint;
  alwaysinline auto widescreen() const -> uint;
  alwaysinline auto widescreenRaw() const -> uint;
  alwaysinline auto wsbg(uint bg) const -> uint;
  alwaysinline auto wsobj() const -> uint;
  alwaysinline auto winXad(uint x, bool bel) const -> uint;
  alwaysinline auto winXadHd(uint x, bool bel) const -> uint;
  alwaysinline auto strwin() const -> bool;
  alwaysinline auto wsNoRepeatOn() const -> bool;
  alwaysinline auto wsStaleOn() const -> bool;
  alwaysinline auto wsPanOn() const -> bool;
  alwaysinline auto wsOldOn() const -> bool;
  alwaysinline auto vramExt(uint addr) const -> uint;
  alwaysinline auto bgGrad() const -> uint;
  alwaysinline auto windRad() const -> uint;
  alwaysinline auto plainWindows() const -> bool;
  alwaysinline auto wsOverrideCandidate() const -> bool;
  alwaysinline auto wsOverride() const -> bool;
  alwaysinline auto wsBgCol() const -> bool;
  auto wsBackdropBlack() const -> bool;
  alwaysinline auto wsMarker() const -> uint;
  alwaysinline auto wsMarkerAlpha() const -> uint;
  alwaysinline auto deinterlace() const -> bool;
  alwaysinline auto renderCycle() const -> uint;
  alwaysinline auto noVRAMBlocking() const -> bool;

  //ppu.cpp
  PPU();
  ~PPU();

  auto synchronizeCPU() -> void;
  static auto Enter() -> void;
  alwaysinline auto step(uint clocks) -> void;
  auto main() -> void;
  auto scanline() -> void;
  auto refresh() -> void;
  auto load() -> bool;
  auto power(bool reset) -> void;

  //serialization.cpp
  auto serialize(serializer&) -> void;

public:
  struct Source { enum : uint8 { BG1, BG2, BG3, BG4, OBJ1, OBJ2, COL }; };
  struct TileMode { enum : uint8 { BPP2, BPP4, BPP8, Mode7, Inactive }; };
  struct ScreenMode { enum : uint8 { Above, Below }; };

  struct Latch {
    //serialization.cpp
    auto serialize(serializer&) -> void;

    bool interlace = 0;
    bool overscan = 0;
    bool hires = 0;
    bool hd = 0;
    bool ss = 0;

    uint16 vram = 0;
    uint8 oam = 0;
    uint8 cgram = 0;

    uint16 oamAddress = 0;
    uint8 cgramAddress = 0;

    uint8 mode7 = 0;
    bool counters = 0;
    bool hcounter = 0;  //hdot
    bool vcounter = 0;

    struct PPUstate {
      //serialization.cpp
      auto serialize(serializer&) -> void;

      uint8 mdr = 0;
      uint8 bgofs = 0;
    } ppu1, ppu2;
  };

  struct IO {
    //serialization.cpp
    auto serialize(serializer&) -> void;

    bool displayDisable = 1;
    uint8 displayBrightness = 0;
    uint16 oamBaseAddress = 0;
    uint16 oamAddress = 0;
    bool oamPriority = 0;
    bool bgPriority = 0;
    uint8 bgMode = 0;
    bool vramIncrementMode = 0;
    uint8 vramMapping = 0;
    uint8 vramIncrementSize = 0;
    uint16 vramAddress = 0;
    uint8 cgramAddress = 0;
    bool cgramAddressLatch = 0;
    uint16 hcounter = 0;  //hdot
    uint16 vcounter = 0;
    bool interlace = 0;
    bool overscan = 0;
    bool pseudoHires = 0;
    bool extbg = 0;

    struct Mosaic {
      //serialization.cpp
      auto serialize(serializer&) -> void;

      uint8 size = 1;
      uint8 counter = 0;
    } mosaic;

    struct Mode7 {
      //serialization.cpp
      auto serialize(serializer&) -> void;

      bool hflip = 0;
      bool vflip = 0;
      uint repeat = 0;
      uint16 a = 0;
      uint16 b = 0;
      uint16 c = 0;
      uint16 d = 0;
      uint16 x = 0;
      uint16 y = 0;
      uint16 hoffset = 0;
      uint16 voffset = 0;
    } mode7;

    struct Window {
      //serialization.cpp
      auto serialize(serializer&) -> void;

      uint8 oneLeft = 0;
      uint8 oneRight = 0;
      uint8 twoLeft = 0;
      uint8 twoRight = 0;
    } window;

    struct WindowLayer {
      //serialization.cpp
      auto serialize(serializer&) -> void;

      bool oneEnable = 0;
      bool oneInvert = 0;
      bool twoEnable = 0;
      bool twoInvert = 0;
      uint mask = 0;
      bool aboveEnable = 0;
      bool belowEnable = 0;
    };

    struct WindowColor {
      //serialization.cpp
      auto serialize(serializer&) -> void;

      bool oneEnable = 0;
      bool oneInvert = 0;
      bool twoEnable = 0;
      bool twoInvert = 0;
      uint mask = 0;
      uint aboveMask = 0;
      uint belowMask = 0;
    };

    struct Background {
      //serialization.cpp
      auto serialize(serializer&) -> void;

      WindowLayer window;

      bool aboveEnable = 0;
      bool belowEnable = 0;
      bool mosaicEnable = 0;
      uint16 tiledataAddress = 0;
      uint16 screenAddress = 0;
      uint8 screenSize = 0;
      bool tileSize = 0;
      uint16 hoffset = 0;
      uint16 voffset = 0;
      uint8 tileMode = 0;
      uint8 priority[2] = {};
    } bg1, bg2, bg3, bg4;

    struct Object {
      //serialization.cpp
      auto serialize(serializer&) -> void;

      WindowLayer window;

      bool aboveEnable = 0;
      bool belowEnable = 0;
      bool interlace = 0;
      uint8 baseSize = 0;
      uint8 nameselect = 0;
      uint16 tiledataAddress = 0;
      uint8 first = 0;
      bool rangeOver = 0;
      bool timeOver = 0;
      uint8 priority[4] = {};
    } obj;

    struct Color {
      //serialization.cpp
      auto serialize(serializer&) -> void;

      WindowColor window;

      bool enable[7] = {};
      bool directColor = 0;
      bool blendMode = 0;  //0 = fixed; 1 = pixel
      bool halve = 0;
      bool mathMode = 0;   //0 = add; 1 = sub
      uint16 fixedColor = 0;
    } col;
  };

  struct Object {
    //serialization.cpp
    auto serialize(serializer&) -> void;

    uint16 x = 0;
    uint8 y = 0;
    uint8 character = 0;
    bool nameselect = 0;
    bool vflip = 0;
    bool hflip = 0;
    uint8 priority = 0;
    uint8 palette = 0;
    bool size = 0;
  };

  struct ObjectItem {
    bool valid = 0;
    uint8 index = 0;
    uint8 width = 0;
    uint8 height = 0;
  };

  struct ObjectTile {
    bool valid = 0;
    uint16 x = 0;
    uint8 y = 0;
    uint8 priority = 0;
    uint8 palette = 0;
    bool hflip = 0;
    uint32 data = 0;
  };

  struct Pixel {
    uint8 source = 0;
    uint8 priority = 0;
    uint32 color = 0;
  };

  //io.cpp
  auto latchCounters(uint hcounter, uint vcounter) -> void;
  auto latchCounters() -> void;
  alwaysinline auto vramAddress() const -> uint;
  alwaysinline auto readVRAM() -> uint16;
  template<bool Byte> alwaysinline auto writeVRAM(uint8 data) -> void;
  alwaysinline auto readOAM(uint10 address) -> uint8;
  alwaysinline auto writeOAM(uint10 address, uint8 data) -> void;
  template<bool Byte> alwaysinline auto readCGRAM(uint8 address) -> uint8;
  alwaysinline auto writeCGRAM(uint8 address, uint15 data) -> void;
  auto readIO(uint address, uint8 data) -> uint8;
  auto writeIO(uint address, uint8 data) -> void;
  auto updateVideoMode() -> void;

  //object.cpp
  auto oamAddressReset() -> void;
  auto oamSetFirstObject() -> void;
  auto readObject(uint10 address) -> uint8;
  auto writeObject(uint10 address, uint8 data) -> void;

//serialized:
  Latch latch;
  IO io;

  uint16 vram[32 * 1024 * 2] = {}; //0-ffff
  uint16 cgram[256] = {};
  Object objects[128] = {};

  //[unserialized]
  uint32* output = {};
  uint32* lightTable[16] = {};
  uint luminance = 222;
  uint saturation = 222;
  uint gamma = 222;
  uint wsExt = 0;

  //smwide.cpp: built-in widescreen support for unmodified Super Metroid
  struct SMWide {
    bool cart = false;    //Super Metroid is loaded
    bool level = false;   //the room is on screen and the side areas are valid
    bool hud = false;     //the status bar is on screen (lines above 32 are not masked or panned)
    int pan = 0;          //how far the picture is shifted to keep the room in view near its edges
    int panTarget = 0;
    int panFrom = 0;      //door transitions: shift of the room being left
    int panTo = 0;        //door transitions: shift of the room being entered
    uint doorFrames = 0;  //door transitions: frames spent scrolling
    bool box = false;     //a message box is open (the text layer stays in the original picture)
    int16_t maskL[240];   //per line: first visible x (relative to the original 256-wide picture)
    int16_t maskR[240];   //per line: one past the last visible x
    uint fadeIn = 0;      //door transition stage that fades the new room in (learned while running)
    bool hooks = false;   //the CPU-side hooks are active (Super Metroid with a widescreen setting)
    //true horizontal position of every sprite. the game computes a full 16-bit position but OAM only
    //holds its low 9 bits, which is ambiguous once the picture is wider than 256+128 pixels: a sprite
    //just past the right edge would reappear on the left. the position is recorded when the game
    //writes the sprite (Build), handed over when it finishes the sprite list (Pending) and takes
    //effect when the list is copied to the PPU (True). 0x7fff = not recorded.
    int16_t sprBuild[128];
    int16_t sprPending[128];
    int16_t sprTrue[128];
    //self-check counters (per frame, previous frame in *Last): sprite tiles drawn in the side areas
    //without a recorded position, and with one
    uint statSide = 0, statSideLast = 0;
    uint statTrue = 0, statTrueLast = 0;
    //the room layers as a 1024 pixel wide tilemap (the SNES one is only 512 wide, too narrow for
    //pictures wider than about 21:9). [0] BG1, [1] BG2; row-major, 128 tiles per row, 32 rows
    uint16_t wide[2][32 * 128];
    bool wideBg2 = false;  //BG2 holds room data this frame (rather than a repeating backdrop)
  } smw;
  auto smwPower() -> void;

  //zelda.cpp: the overworld of A Link to the Past drawn into the side areas from the game's area data
  struct Zelda {
    bool shadow = false, redux = false, firstPan = true;
    uint tileBase = 0x78000;
    // A small area is replaced in WRAM while its last columns are still in view.
    uint8_t outgoing[64 * 128] = {};
    int oldLeft = -1, oldTop = -1, oldSize = 0;
    bool crossing = false;
    // One entry per tile row in the visible slice. Only ROM translations
    // are reused. Every VRAM word is still checked on every frame.
    struct TileRow {
      int phase = -1;
      uint8_t blocks[34];
      uint16_t words[32];
    } rows[28];
    bool cart = false;   //A Link to the Past (or a hack of it) is loaded
    bool on[2] = {};     //BG1, BG2: the side areas are drawn from the area data this frame
    int scrollX[2] = {}, scrollY[2] = {};
    int left = 0, top = 0, width = 0, height = 0;  //the area, in world pixels
    int room = -1, roomScrollX = 0;  //indoors: the room, and where its camera started
    uint8 module = 0, submodule = 0;  //the game's mode (the one a message or menu was opened from)
    bool roomMoved = false;          //...the camera has moved sideways in it
    int pan = 0;                     //pixels the view is moved right, so it does not show past the area or room (zeldaPan)
  } zelda;
  auto zeldaPan() -> void;
  //Chrono Trigger: on the world map the game writes whole rows of its 512 pixel wide maps as the camera
  //moves, but only the part around the picture holds scenery: the rest is whatever was in its buffer
  bool ctCart = false, ctWorldMap = false;
  auto zeldaPower() -> void;
  auto zeldaIndoors() -> void;

  //mmxwide.cpp: Mega Man X2/X3 stages drawn into the side areas from the game's stage data
  struct MmxWide {
    bool cart = false;    //a Mega Man X game is loaded
    bool on[2] = {};      //BG1, BG2: the side areas are drawn from the stage data this frame
    uint screens[2] = {}; //where the layer's screens are in work RAM (0: not found)
    uint table = 0xc0000; //where the blocks are in the ROM
    uint retry[2] = {};   //frames until the next search
    int scrollX[2] = {}, scrollY[2] = {};
    const uint8_t* rom = nullptr;
    uint romSize = 0;
    bool dkc = false;     //Donkey Kong Country 1, 2 or 3 is loaded (drawn the same way from its level layout)
    bool dkc1 = false;    //...Donkey Kong Country (its layouts are in the ROM)
    uint dkcLayer = 0;    //the layer that holds the level (Donkey Kong Country 3: BG2)
    uint dkcTable = 0x10000;  //where its block designs are in work RAM (the level layout ends there; found by search)
    //Donkey Kong Country: at a level's left end the view is moved right, so the picture starts at the
    //level's edge instead of showing the nothing before it (see mmxFrame)
    int pan = 0;          //pixels the view is moved right this frame
    bool panHeld = false; //the level's ends below are known (kept while the level cannot be confirmed for a moment)
    int panLeft = 0;      //where the level begins (level position)
    int panRight = 0;     //where it ends, as far as the view could reach
    int panSx = 0;        //the level layer's scroll position the view was worked out from
    int panRate[4] = {};  //how fast each layer scrolls compared with the level layer, in sixteenths (0: not moved)
    bool panRated = false;
  } mmx;
  auto dkcPan() -> void;
  auto dkcLayerPan(uint n, int hoffset) const -> int;
  auto dkcHud(uint index) const -> bool;
  //how far the view is moved sideways (Super Metroid rooms, Donkey Kong Country level ends)
  auto wsPan() const -> int { return smw.pan + mmx.pan + zelda.pan; }
  auto dkcWord(int wx, int wy) const -> int;
  auto mmxPower() -> void;
  auto mmxFrame() -> void;
  auto mmxWord(uint n, uint screens, int wx, int wy, int dir) const -> int;
  auto mmxCheck(uint n, uint screens, uint step, uint& checked, uint& wrong, uint& varied) const -> void;
  auto mmxTile(uint n, int x, int y) const -> int;
  auto mmxLineWord(uint n, int wx, int wy, int dir) const -> int;
  auto zeldaFrame() -> void;
  auto zeldaTile(uint n, int x, int y) const -> int;
  auto smwFrame() -> void;
  auto smwSpriteFinalize() -> void;
  auto smwSpriteLatch() -> void;
  auto smwSpriteX(uint index, uint x9, bool& recorded) const -> int;

  //wsstale.cpp: games that stream their level into a background map column by column only keep the
  //part around the camera up to date; the rest of the map still holds what was there when the camera
  //was elsewhere. widescreen shows that part in the side areas. every map word remembers the layer's
  //scroll position when it was written, so stale map content can be left out of the side areas.
  struct WsMapTag { uint16 h = 0, v = 0; uint32 frame = 0; int8_t dir = 0; };  //dir: way the layer was scrolling
  struct WsLayer {
    uint16 screenAddress = 0xffff;
    uint8 screenSize = 0xff;
    uint32 frame = 0;       //frame of the current batch of writes to this layer's map
    uint count = 0;         //words written in that batch
    uint16 h = 0, v = 0;    //scroll position during that batch
    bool small = false;     //a previous batch was a small one (a column or row streamed in)
    uint16 smallH = 0, smallV = 0;
    uint streamed = 0;      //small batches at a new scroll position
    bool streams = false;   //the game streams this layer's map while it scrolls
    //leftovers of earlier screens (wsstale.cpp, wsOld): the camera cutting to a new screen means
    //map words not written since belong to the screens before
    uint32 scene = 0;       //frame the current screen started being drawn (0: no cut seen)
    uint32 loaded = 0, loadedLast = 0;  //frames the last bulk load of this map began and went on to
    uint32 oldBefore[2] = {};   //per side area: map words written before this frame are the leftovers
    bool foreign = false;   //this frame, what is left over in the side areas does not look like the picture
    uint8 foreignSide[2] = {};  //per side area (left, right): 1 leftovers (old tiles), 2 garbage (all tiles)
    bool zeroSide[2] = {};      //per side area: map words 0 there are memory never written (see wsJudgeFrame)
    uint judgedOld = 0, judgedKnown = 0;  //(debug)
  };
  uint32* wsAge = nullptr;  //one per VRAM word: frame it was last written (0: not since power on or a state load)
  WsMapTag* wsTag = nullptr;  //one per VRAM word
  WsLayer wsLayer[4];
  uint16 wsScrollPrev[4] = {}, wsScrollCur[4] = {};  //each layer's scroll in the last two frames
  uint32 wsLineScroll[4][240] = {};  //each layer's scroll on each line of the last frame
  bool wsLineMoved[4][240] = {};  //each line of each layer was scrolled off a whole screen at some time on this screen
  uint wsOffLines[4] = {};  //on how many lines each layer is shifted off a whole screen (as last drawn)
  bool wsScrolled[4] = {};  //some line of the layer was scrolled in the last frame
  uint32 wsScrollFrames[4] = {};  //frames the layer was scrolled in since its screen began
  //the layer scrolls (follows a camera, or moves as a sky or water does): for a second or more in all
  //since its screen began. it stays so until the next screen (a sky stays when the player stops)
  //(in a Donkey Kong Country level whose layout is verified, a layer scrolled for 8 frames already moves: what
  //scrolls there besides the level is its sky, sea or fog, which otherwise fills the sides a second late)
  auto wsMoving(uint n) const -> bool { return wsScrollFrames[n] >= (mmx.dkc && mmx.on[mmx.dkcLayer] ? 8u : 60u); }
  //how far the layer as a whole has got from where it was when its screen began, in pixels: the average
  //over the lines the game has moved of how far each is from where it began (within half a screen either
  //way), at most so far on this screen. and how far its lines got from each other: how much further the
  //lines are from where they began on average than the layer as a whole is
  uint32 wsLineStart[4][240] = {};  //(each line's scroll before the game first moved it)
  bool wsLineTouched[4][240] = {};
  uint32 wsTravelled[4] = {}, wsTorn[4] = {};
  //a one-screen layer scrolling as a pattern that wraps around (a sky, a sea, a scrolling backdrop): it
  //moves, and is not a picture torn into lines that swing far either way while it stays where it is (the
  //Prince of Persia title dissolving in waves). a sea rippling a few pixels or a city shaking stays one
  auto wsPattern(uint n) const -> bool {
    return wsMoving(n) && ((mmx.dkc && mmx.on[mmx.dkcLayer]) || wsTravelled[n] >= 32 || wsTorn[n] < 24);
  }
  bool wsSteady[4] = {};  //the layer has the same horizontal scroll on every line being rendered
  uint32 wsFrame = 1;
  auto wsReset() -> void;
  auto wsMapWrite(uint address) -> void;
  auto wsCutFrame() -> void;
  auto wsJudgeFrame() -> void;
  auto wsBg(uint n) -> IO::Background&;
  auto wsFrameTiles() -> void;
  bool wsLoading = false;  //a state is being loaded (see serialization.cpp)
  bool wsWritesKnown = false;  //every map write since the game was powered on has been seen (no state of
                               //another session loaded since), so a word never written is known as such
  uint16* wsVramBefore = nullptr;  //video memory before it
  auto wsLoadBegin() -> void;
  int wsFrameWord[4] = {-1, -1, -1, -1};  //the tile a Super FX game frames its 3D view with, per layer
  bool wsObjectOn[4] = {};  //the layer holds one object in half of a two screen wide map (see wsFrameTiles)
  int wsObjectX[4] = {};    //...where that half stands in the picture
  uint16 wsObjectMap[4] = {}, wsObjectH[4] = {};  //...the map and scroll it was judged at
  uint wsMode7Seen = 0;  //how many Mode 7 lines the frame being drawn has
  uint16 wsMidH[4] = {}, wsMidV[4] = {};  //each layer's scroll in the middle of the last frame
  IO::Background wsMidBg[4];  //each layer as the middle of the last frame was drawn with it (games
                              //change maps and scroll for status bars after line 0)
  bool wsMidValid = false;
  //each layer, on each line of the last frame: was it what shows at the left or right edge of the
  //picture, or covered there only by sprites or by layers that go on into the side areas themselves
  bool wsEdgeShown[4][240];
  bool wsEdgeSelf[4][240];  //...was it itself what shows there
  //the backdrop colour in the side areas. where no layer reaches, the side areas show the backdrop colour,
  //which is right for a sky. but a game whose picture is covered completely never shows its backdrop
  //colour, whatever it is set to (Donkey Kong Country 2's cabin: bright blue behind the room), so while
  //the original picture shows none of it, the side areas are black where nothing is drawn
  uint16 wsBackdropLine[240] = {};  //pixels of each line of the original picture showing the backdrop
  uint wsCoveredFrames = 0;         //frames in a row the picture showed (next to) none
  bool wsBackdropCovered = false;
  uint wsEdgeLines[4] = {};  //on how many lines of the last frame each layer itself showed at an edge
  uint16 wsCutH[4] = {}, wsCutV[4] = {};  //each layer's scroll at the start of the previous frame
  bool wsCutValid[4] = {};
  uint16 wsCutAddr[4] = {};
  uint8 wsCutSize[4] = {};
  //page turns: a layer resting on a screen boundary slides exactly one screen to the next one
  uint16 wsRestH[4] = {}, wsRestV[4] = {};
  uint wsRestFrames[4] = {};
  bool wsTurning[4] = {};
  uint16 wsTurnFromH[4] = {}, wsTurnFromV[4] = {};
  uint32 wsTurnStart[4] = {};
  bool wsShown = false;     //the previous frame was displayed (not blanked or faded out)
  uint32 wsDarkFrom = 0;    //first frame of the latest period the display was blanked or faded out
  uint32 wsShownFrom = 0;   //first frame the display was shown again after it


  uint ItemLimit = 0;
  uint TileLimit = 0;

  struct Line {
    //line.cpp
    inline auto field() const -> bool { return fieldID; }
    static auto flush() -> void;
    auto cache() -> void;
    auto render(bool field) -> void;

    alwaysinline auto pixel(uint x, Pixel above, Pixel below, uint ws, uint wsm,
                            uint wsma, uint32 bgFixedColor) const -> uint32;
    alwaysinline auto blend(uint x, uint y, bool halve) const -> uint32;
    alwaysinline auto directColor(uint paletteIndex, uint paletteColor) const -> uint32;
    alwaysinline auto plotAbove(int x, uint8 source, uint8 priority, uint32 color) -> void;
    alwaysinline auto plotBelow(int x, uint8 source, uint8 priority, uint32 color) -> void;
    alwaysinline auto plotHD(Pixel*, int x, uint8 source, uint8 priority, uint32 color, bool hires, bool subpixel) -> void;

    alwaysinline auto avgBgC(uint dist, uint offset) const -> uint32;

    //background.cpp
    auto renderBackground(PPU::IO::Background&, uint8 source) -> void;
    alwaysinline auto getTile(PPU::IO::Background&, uint hoffset, uint voffset) -> uint;
    //wsstale.cpp
    auto wsOld(uint source, PPU::IO::Background&, uint hoffset, uint voffset, bool right) const -> bool;
    auto wsStale(PPU::IO::Background&, uint hoffset, uint voffset, int worldX, int worldY,
                 uint hmask, uint vmask) const -> bool;

    //mode7.cpp
    auto renderMode7(PPU::IO::Background&, uint8 source) -> void;

    //mode7hd.cpp
    static auto cacheMode7HD() -> void;
    auto renderMode7HD(PPU::IO::Background&, uint8 source) -> void;
    alwaysinline auto lerp(float pa, float va, float pb, float vb, float pr) -> float;

    //object.cpp
    auto renderObject(PPU::IO::Object&) -> void;

    //window.cpp
    alwaysinline auto renderWindow(PPU::IO::WindowLayer&, bool enable,
                                   bool output[1024], uint ws, bool stretch) -> void;
    alwaysinline auto renderWindow(PPU::IO::WindowColor&, uint mask, bool *output,
                                   int oneLeft, int oneRight, int twoLeft, int twoRight,
                                   uint scale, uint offset, uint ws) -> void;

  //unserialized:
    uint y;  //constant
    bool fieldID;
    uint rscale = 1;         //scale this line is rendered at (1 when it can simply be enlarged afterwards)
    bool wsWide[4] = {};     //which layers this line draws into the side areas
    int clipL = -65536;      //backgrounds are only drawn for x in [clipL, clipR): the rest is masked anyway
    int clipR = 65536;

    IO io;
    uint16 cgram[256];

    ObjectItem items[128];  //32 on real hardware
    ObjectTile tiles[128];  //34 on real hardware; 1024 max (128 * 64-width tiles)

    Pixel *above = new Pixel[BSNES_HD_LINE_PIXELS];
    Pixel *below = new Pixel[BSNES_HD_LINE_PIXELS];

    bool *windowAbove = new bool[BSNES_HD_LINE_PIXELS] ;
    bool *windowBelow = new bool[BSNES_HD_LINE_PIXELS] ;

    //flush()
    static uint start;
    static uint count;
  };

//unserialized:
  Line lines[240];

  //used to help detect when the video output size changes between frames to clear overscan area.
  struct Frame {
    uint pitch = 0;
    uint width = 0;
    uint height = 0;
  } frame;

  struct Mode7LineGroups {
    int count = -1;
    int startLine[240];
    int endLine[240];
    int startLerpLine[240];
    int endLerpLine[240];
  } mode7LineGroups;
};

extern PPU ppufast;

#undef PPU
