#include <sfc/sfc.hpp>

namespace SuperFamicom {

Settings settings;
#include "configuration.cpp"

auto Interface::information() -> Information {
  Information information;
  information.manufacturer = "Nintendo";
  information.name         = "Super Famicom";
  information.extension    = "sfc";
  information.resettable   = true;
  return information;
}

auto Interface::display() -> Display {
  Display display;
  display.type   = Display::Type::CRT;
  display.colors = 1 << 19;
  display.width  = 256;
  display.height = 240;
  display.internalWidth  = 512;
  display.internalHeight = 480;
  display.aspectCorrection = 8.0 / 7.0;
  return display;
}

auto Interface::color(uint32 color) -> uint64 {
  uint r = color >>  0 & 31;
  uint g = color >>  5 & 31;
  uint b = color >> 10 & 31;
  uint l = color >> 15 & 15;

  //luma=0 is not 100% black; but it's much darker than normal linear scaling
  //exact effect seems to be analog; requires > 24-bit color depth to represent accurately
  double L = (1.0 + l) / 16.0 * (l ? 1.0 : 0.25);
  uint64 R = L * image::normalize(r, 5, 16);
  uint64 G = L * image::normalize(g, 5, 16);
  uint64 B = L * image::normalize(b, 5, 16);

  if(SuperFamicom::configuration.video.colorEmulation) {
    static const uint8 gammaRamp[32] = {
      0x00, 0x01, 0x03, 0x06, 0x0a, 0x0f, 0x15, 0x1c,
      0x24, 0x2d, 0x37, 0x42, 0x4e, 0x5b, 0x69, 0x78,
      0x88, 0x90, 0x98, 0xa0, 0xa8, 0xb0, 0xb8, 0xc0,
      0xc8, 0xd0, 0xd8, 0xe0, 0xe8, 0xf0, 0xf8, 0xff,
    };
    R = L * gammaRamp[r] * 0x0101;
    G = L * gammaRamp[g] * 0x0101;
    B = L * gammaRamp[b] * 0x0101;
  }

  return R << 32 | G << 16 | B << 0;
}

auto Interface::loaded() -> bool {
  return system.loaded();
}

auto Interface::hashes() -> vector<string> {
  return cartridge.hashes();
}

auto Interface::manifests() -> vector<string> {
  return cartridge.manifests();
}

auto Interface::titles() -> vector<string> {
  return cartridge.titles();
}

auto Interface::title() -> string {
  return cartridge.title();
}

auto Interface::load() -> bool {
  return system.load(this);
}

auto Interface::save() -> void {
  system.save();
}

auto Interface::unload() -> void {
  save();
  system.unload();
}

auto Interface::ports() -> vector<Port> { return {
  {ID::Port::Controller1, "Controller Port 1"},
  {ID::Port::Controller2, "Controller Port 2"},
  {ID::Port::Expansion,   "Expansion Port"   }};
}

auto Interface::devices(uint port) -> vector<Device> {
  if(port == ID::Port::Controller1) return {
    {ID::Device::None,    "None"   },
    {ID::Device::Gamepad, "Gamepad"},
    {ID::Device::Mouse,   "Mouse"  }
  };

  if(port == ID::Port::Controller2) return {
    {ID::Device::None,          "None"          },
    {ID::Device::Gamepad,       "Gamepad"       },
    {ID::Device::Mouse,         "Mouse"         },
    {ID::Device::SuperMultitap, "Super Multitap"},
    {ID::Device::SuperScope,    "Super Scope"   },
    {ID::Device::Justifier,     "Justifier"     },
    {ID::Device::Justifiers,    "Justifiers"    }
  };

  if(port == ID::Port::Expansion) return {
    {ID::Device::None,        "None"       },
    {ID::Device::Satellaview, "Satellaview"},
    {ID::Device::S21FX,       "21fx"       }
  };

  return {};
}

auto Interface::inputs(uint device) -> vector<Input> {
  using Type = Input::Type;

  if(device == ID::Device::None) return {
  };

  if(device == ID::Device::Gamepad) return {
    {Type::Hat,     "Up"    },
    {Type::Hat,     "Down"  },
    {Type::Hat,     "Left"  },
    {Type::Hat,     "Right" },
    {Type::Button,  "B"     },
    {Type::Button,  "A"     },
    {Type::Button,  "Y"     },
    {Type::Button,  "X"     },
    {Type::Trigger, "L"     },
    {Type::Trigger, "R"     },
    {Type::Control, "Select"},
    {Type::Control, "Start" }
  };

  if(device == ID::Device::Mouse) return {
    {Type::Axis,   "X-axis"},
    {Type::Axis,   "Y-axis"},
    {Type::Button, "Left"  },
    {Type::Button, "Right" }
  };

  if(device == ID::Device::SuperMultitap) {
    vector<Input> inputs;
    for(uint p = 2; p <= 5; p++) inputs.append({
      {Type::Hat,     {"Port ", p, " - ", "Up"    }},
      {Type::Hat,     {"Port ", p, " - ", "Down"  }},
      {Type::Hat,     {"Port ", p, " - ", "Left"  }},
      {Type::Hat,     {"Port ", p, " - ", "Right" }},
      {Type::Button,  {"Port ", p, " - ", "B"     }},
      {Type::Button,  {"Port ", p, " - ", "A"     }},
      {Type::Button,  {"Port ", p, " - ", "Y"     }},
      {Type::Button,  {"Port ", p, " - ", "X"     }},
      {Type::Trigger, {"Port ", p, " - ", "L"     }},
      {Type::Trigger, {"Port ", p, " - ", "R"     }},
      {Type::Control, {"Port ", p, " - ", "Select"}},
      {Type::Control, {"Port ", p, " - ", "Start" }}
    });
    return inputs;
  }

  if(device == ID::Device::SuperScope) return {
    {Type::Axis,    "X-axis" },
    {Type::Axis,    "Y-axis" },
    {Type::Control, "Trigger"},
    {Type::Control, "Cursor" },
    {Type::Control, "Turbo"  },
    {Type::Control, "Pause"  }
  };

  if(device == ID::Device::Justifier) return {
    {Type::Axis,    "X-axis" },
    {Type::Axis,    "Y-axis" },
    {Type::Control, "Trigger"},
    {Type::Control, "Start"  }
  };

  if(device == ID::Device::Justifiers) return {
    {Type::Axis,    "Port 1 - X-axis" },
    {Type::Axis,    "Port 1 - Y-axis" },
    {Type::Control, "Port 1 - Trigger"},
    {Type::Control, "Port 1 - Start"  },
    {Type::Axis,    "Port 2 - X-axis" },
    {Type::Axis,    "Port 2 - Y-axis" },
    {Type::Control, "Port 2 - Trigger"},
    {Type::Control, "Port 2 - Start"  }
  };

  if(device == ID::Device::Satellaview) return {
  };

  if(device == ID::Device::S21FX) return {
  };

  return {};
}

auto Interface::connected(uint port) -> uint {
  if(port == ID::Port::Controller1) return settings.controllerPort1;
  if(port == ID::Port::Controller2) return settings.controllerPort2;
  if(port == ID::Port::Expansion) return settings.expansionPort;
  return 0;
}

auto Interface::connect(uint port, uint device) -> void {
  if(port == ID::Port::Controller1) controllerPort1.connect(settings.controllerPort1 = device);
  if(port == ID::Port::Controller2) controllerPort2.connect(settings.controllerPort2 = device);
  if(port == ID::Port::Expansion) expansionPort.connect(settings.expansionPort = device);
}

auto Interface::power() -> void {
  system.power(/* reset = */ false);
}

auto Interface::reset() -> void {
  system.power(/* reset = */ true);
}

auto Interface::run() -> void {
  system.run();
}

auto Interface::rtc() -> bool {
  if(cartridge.has.EpsonRTC) return true;
  if(cartridge.has.SharpRTC) return true;
  return false;
}

auto Interface::synchronize(uint64 timestamp) -> void {
  if(!timestamp) timestamp = chrono::timestamp();
  if(cartridge.has.EpsonRTC) epsonrtc.synchronize(timestamp);
  if(cartridge.has.SharpRTC) sharprtc.synchronize(timestamp);
}

auto Interface::serialize(bool synchronize) -> serializer {
  return system.serialize(synchronize);
}

auto Interface::unserialize(serializer& s) -> bool {
  return system.unserialize(s);
}

auto Interface::read(uint24 address) -> uint8 {
  return cpu.readDisassembler(address);
}

auto Interface::cheats(const vector<string>& list) -> void {
  if(cartridge.has.ICD) {
    icd.cheats.assign(list);
    return;
  }

  //make all ROM data writable temporarily
  Memory::GlobalWriteEnable = true;

  Cheat oldCheat = cheat;
  Cheat newCheat;
  newCheat.assign(list);

  //determine all old codes to remove
  for(auto& oldCode : oldCheat.codes) {
    bool found = false;
    for(auto& newCode : newCheat.codes) {
      if(oldCode == newCode) {
        found = true;
        break;
      }
    }
    if(!found) {
      //remove old cheat
      if(oldCode.enable) {
        bus.write(oldCode.address, oldCode.restore);
      }
    }
  }

  //determine all new codes to create
  for(auto& newCode : newCheat.codes) {
    bool found = false;
    for(auto& oldCode : oldCheat.codes) {
      if(newCode == oldCode) {
        found = true;
        break;
      }
    }
    if(!found) {
      //create new cheat
      newCode.restore = bus.read(newCode.address);
      if(!newCode.compare || newCode.compare() == newCode.restore) {
        newCode.enable = true;
        bus.write(newCode.address, newCode.data);
      } else {
        newCode.enable = false;
      }
    }
  }

  cheat = newCheat;

  //restore ROM write protection
  Memory::GlobalWriteEnable = false;
}

auto Interface::configuration() -> string {
  return SuperFamicom::configuration.read();
}

auto Interface::configuration(string name) -> string {
  return SuperFamicom::configuration.read(name);
}

auto Interface::configure(string configuration) -> bool {
  return SuperFamicom::configuration.write(configuration);
}

auto Interface::configure(string name, string value) -> bool {
  return SuperFamicom::configuration.write(name, value);
}

auto Interface::frameSkip() -> uint {
  return system.frameSkip;
}

auto Interface::setFrameSkip(uint frameSkip) -> void {
  system.frameSkip = frameSkip;
  system.frameCounter = frameSkip;
}

auto Interface::runAhead() -> bool {
  return system.runAhead;
}

auto Interface::setRunAhead(bool runAhead) -> void {
  system.runAhead = runAhead;
}

}

extern "C" uint8_t* bsnes_hd_wram() { return SuperFamicom::cpu.wram; }
//debug (headless tests): VRAM and the background registers of the fast PPU
extern "C" uint16_t* bsnes_hd_vram() { return (uint16_t*)SuperFamicom::ppufast.vram; }
extern "C" uint16_t* bsnes_hd_bgregs() {
  static uint16_t r[64];
  auto& ppu = SuperFamicom::ppufast;
  auto& io = ppu.io;
  SuperFamicom::PPUfast::IO::Background* b[4] = {&io.bg1, &io.bg2, &io.bg3, &io.bg4};
  for(int i = 0; i < 4; i++) {
    r[i*12+0] = b[i]->screenAddress; r[i*12+1] = b[i]->screenSize; r[i*12+2] = b[i]->tiledataAddress;
    r[i*12+3] = b[i]->hoffset; r[i*12+4] = b[i]->voffset; r[i*12+5] = b[i]->tileSize | io.bgMode << 4;
    r[i*12+6] = b[i]->aboveEnable | b[i]->belowEnable << 1 | b[i]->window.oneEnable << 2 | b[i]->window.oneInvert << 3
              | b[i]->window.twoEnable << 4 | b[i]->window.twoInvert << 5 | b[i]->window.aboveEnable << 6 | b[i]->window.belowEnable << 7
              | b[i]->window.mask << 8;
    auto& l = ppu.wsLayer[i];
    r[i*12+7] = l.scene & 0xffff; r[i*12+8] = l.streams << 1 | l.foreign << 2 | l.foreignSide[0] << 4 | l.foreignSide[1] << 6 | l.zeroSide[0] << 8 | l.zeroSide[1] << 9; r[i*12+9] = ppu.wsFrame & 0xffff;
    r[i*12+10] = l.judgedOld; r[i*12+11] = l.judgedKnown;
  }
  r[48] = io.window.oneLeft; r[49] = io.window.oneRight; r[50] = io.window.twoLeft; r[51] = io.window.twoRight;
  r[52] = io.col.window.aboveMask | io.col.window.belowMask << 4;
  r[53] = ppu.mmx.cart | ppu.mmx.on[0] << 1 | ppu.mmx.on[1] << 2; r[54] = ppu.mmx.screens[0]; r[55] = ppu.mmx.screens[1];
  return r;
}
extern "C" uint32_t* bsnes_hd_wsage() { return SuperFamicom::ppufast.wsAge; }
