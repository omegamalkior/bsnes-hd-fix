// Optional fast-PPU display state. Keep the original size in the BST
// header so legacy states remain readable in both directions. The suffix
// has constant size for these two titles, including outside a scroll.
static constexpr uint zeldaStateSize = 6 * sizeof(uint32_t) + sizeof ppufast.zelda.outgoing;
static auto zeldaState(serializer& s) -> void {
  auto& z = ppufast.zelda;
  uint32_t magic = 0x31444c5a;  //ZLD1
  int32_t pan = z.pan, left = z.oldLeft;
  int32_t top = left >= 0 ? z.oldTop : 0, side = left >= 0 ? z.oldSize : 0;
  s.integer(magic);
  s.integer(pan);
  s.integer(left);
  s.integer(top);
  s.integer(side);
  uint32_t buttons = 0;
  auto pad = controllerPort1.device;
  if(pad && s.mode() == serializer::Save) pad->gamepadState(buttons, false);
  s.integer(buttons);
  if(s.mode() == serializer::Load) {
    z.oldLeft = -1;
    if(magic != 0x31444c5a || pan < -384 || pan > 384) return;
    if(pad) pad->gamepadState(buttons, true);
    z.pan = pan;
    if((side != 512 && side != 1024) || left < 0 || left > 4096 - side || (left & 511)
    || top < 0 || top > 4096 - side || (top & 511)) return;
    z.oldLeft = left;
    z.oldTop = top;
    z.oldSize = side;
    s.array(z.outgoing, (side / 16) * 128);
  } else {
    uint used = (side / 16) * 128;
    s.array(z.outgoing, used);
    uint8_t zero = 0;
    for(uint i = used; i < sizeof z.outgoing; i++) s.integer(zero);
  }
}

auto System::serialize(bool synchronize) -> serializer {
  //deterministic serialization (synchronize=false) is only possible with select libco methods
  if(!co_serializable()) synchronize = true;

  if(!information.serializeSize[synchronize]) return {};  //should never occur
  if(synchronize) runToSave();

  uint signature = 0x31545342;
  uint serializeSize = information.serializeSize[synchronize];
  char version[16] = {};
  char description[512] = {};
  memory::copy(&version, (const char*)Emulator::SerializerVersion, Emulator::SerializerVersion.size());

  bool extra = hacks.fastPPU && (ppufast.zelda.shadow || ppufast.zelda.redux);
  serializer s(serializeSize + (extra ? zeldaStateSize : 0));
  s.integer(signature);
  s.integer(serializeSize);
  s.array(version);
  s.array(description);
  s.boolean(synchronize);
  s.boolean(hacks.fastPPU);
  serializeAll(s, synchronize);
  if(extra) zeldaState(s);
  return s;
}

auto System::unserialize(serializer& s) -> bool {
  uint signature = 0;
  uint serializeSize = 0;
  char version[16] = {};
  char description[512] = {};
  bool synchronize = false;
  bool fastPPU = false;

  s.integer(signature);
  s.integer(serializeSize);
  s.array(version);
  s.array(description);
  s.boolean(synchronize);
  s.boolean(fastPPU);

  if(signature != 0x31545342) return false;
  if(serializeSize != information.serializeSize[synchronize]) return false;
  if(string{version} != Emulator::SerializerVersion) return false;
  if(fastPPU != hacks.fastPPU) return false;

  ppufast.wsLoadBegin();  //(the widescreen bookkeeping decides after the load whether it still holds)
  if(synchronize) power(/* reset = */ false);
  serializeAll(s, synchronize);
  if(fastPPU && (ppufast.zelda.shadow || ppufast.zelda.redux)) {
    ppufast.zelda.oldLeft = -1;
    ppufast.zelda.pan = 0;
    if(s.capacity() >= s.size() + zeldaStateSize) zeldaState(s);
  }

  return true;
}

//internal

auto System::serializeAll(serializer& s, bool synchronize) -> void {
  random.serialize(s);
  cartridge.serialize(s);
  cpu.serialize(s);
  smp.serialize(s);
  ppu.serialize(s);
  dsp.serialize(s);

  if(cartridge.has.ICD) icd.serialize(s);
  if(cartridge.has.MCC) mcc.serialize(s);
  if(cartridge.has.DIP) dip.serialize(s);
  if(cartridge.has.Event) event.serialize(s);
  if(cartridge.has.SA1) sa1.serialize(s);
  if(cartridge.has.SuperFX) superfx.serialize(s);
  if(cartridge.has.ARMDSP) armdsp.serialize(s);
  if(cartridge.has.HitachiDSP) hitachidsp.serialize(s);
  if(cartridge.has.NECDSP) necdsp.serialize(s);
  if(cartridge.has.EpsonRTC) epsonrtc.serialize(s);
  if(cartridge.has.SharpRTC) sharprtc.serialize(s);
  if(cartridge.has.SPC7110) spc7110.serialize(s);
  if(cartridge.has.SDD1) sdd1.serialize(s);
  if(cartridge.has.OBC1) obc1.serialize(s);
  if(cartridge.has.MSU1) msu1.serialize(s);

  if(cartridge.has.Cx4) cx4.serialize(s);
  if(cartridge.has.DSP1) dsp1.serialize(s);
  if(cartridge.has.DSP2) dsp2.serialize(s);
  if(cartridge.has.DSP4) dsp4.serialize(s);
  if(cartridge.has.ST0010) st0010.serialize(s);

  if(cartridge.has.BSMemorySlot) bsmemory.serialize(s);
  if(cartridge.has.SufamiTurboSlotA) sufamiturboA.serialize(s);
  if(cartridge.has.SufamiTurboSlotB) sufamiturboB.serialize(s);

  controllerPort1.serialize(s);
  controllerPort2.serialize(s);
  expansionPort.serialize(s);

  if(!synchronize) {
    cpu.serializeStack(s);
    smp.serializeStack(s);
    ppu.serializeStack(s);
    for(auto coprocessor : cpu.coprocessors) {
      coprocessor->serializeStack(s);
    }
  }
}

//perform dry-run state save:
//determines exactly how many bytes are needed to save state for this cartridge,
//as amount varies per game (eg different RAM sizes, special chips, etc.)
auto System::serializeInit(bool synchronize) -> uint {
  serializer s;

  uint signature = 0;
  uint serializeSize = 0;
  char version[16] = {};
  char description[512] = {};

  s.integer(signature);
  s.integer(serializeSize);
  s.array(version);
  s.array(description);
  s.boolean(synchronize);
  s.boolean(hacks.fastPPU);
  serializeAll(s, synchronize);
  return s.size();
}
