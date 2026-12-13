struct Gamepad : Controller {
  enum : uint {
    Up, Down, Left, Right, B, A, Y, X, L, R, Select, Start,
  };

  Gamepad(uint port);

  auto data() -> uint2;
  auto latch(bool data) -> void;

  // The CPU can be midway through automatic input polling at a frame boundary.
  auto gamepadState(uint32_t& bits, bool load) -> void override {
    boolean* buttons[] = {&b, &y, &select, &start, &up, &down, &left, &right, &a, &x, &l, &r};
    if(load) {
      if(!(bits & 0x80000000) || ((bits >> 16) & 31) > 16) return;
      latched = bits & 0x1000;
      counter = (bits >> 16) & 31;
      for(uint i : range(12)) *buttons[i] = (bits >> i) & 1;
    } else {
      bits = 0x80000000 | (counter << 16) | (latched << 12);
      for(uint i : range(12)) bits |= (uint)*buttons[i] << i;
    }
  }

private:
  bool latched;
  uint counter;

  boolean b, y, select, start;
  boolean up, down, left, right;
  boolean a, x, l, r;
};
