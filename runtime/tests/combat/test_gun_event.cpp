#include <gtest/gtest.h>

#include <cstdint>

#include "combat/gun_event.h"

using namespace evr_gun_event;

namespace {
constexpr std::uint64_t kSpace = 0xcb9977f7fc2b4526ull, kGun = 0x0000ffffffff0170ull;
struct Event {
  std::uint64_t symbol = kVentPressed, space = kSpace, ident = 0x0000ffffffff0170ull, component = 0x6aea99eeb2bab6c4ull;
  std::uint32_t tag = 0xffff;
  std::int32_t peer = kSelf;
};
static_assert(sizeof(Event) == evr::event_layout::kEventBytes);
}  // namespace

TEST(GunEvent, OurGunsEventIsLeftAlone) {
  Event e;
  EXPECT_EQ(Judge(&e, kSpace, kGun), Verdict::Fine);
  EXPECT_EQ(e.ident, kGun);
}

TEST(GunEvent, AnEventThatNamesNoGunGetsOurs) {
  for (const auto symbol : {kVentPressed, kOverheated}) {
    Event e;
    e.symbol = symbol;
    e.space = ~0ull;
    e.ident = 0x00ffffffffffffffull;
    EXPECT_EQ(Judge(&e, kSpace, kGun), Verdict::Repaired);
    EXPECT_EQ(e.space, kSpace);
    EXPECT_EQ(e.ident, kGun);
    EXPECT_EQ(e.component, 0x6aea99eeb2bab6c4ull);
    EXPECT_EQ(e.peer, kSelf);
    EXPECT_EQ(Judge(&e, kSpace, kGun), Verdict::Fine);
  }
}

TEST(GunEvent, OthersAndOtherEventsAreNeverTouched) {
  Event other;
  other.peer = 3;
  other.space = ~0ull;
  EXPECT_EQ(Judge(&other, kSpace, kGun), Verdict::NotOurs);
  EXPECT_EQ(other.space, ~0ull);
  Event press;
  press.symbol = 0xa4c9befac4773025ull;  // delegate_OnPress
  press.space = ~0ull;
  EXPECT_EQ(Judge(&press, kSpace, kGun), Verdict::NotOurs);
  EXPECT_EQ(press.space, ~0ull);
}

TEST(GunEvent, AnotherGunOrAnUnknownOneIsLeftAlone) {
  Event putBack;
  putBack.ident = 0x0000ffffffff01f7ull;
  EXPECT_EQ(Judge(&putBack, kSpace, kGun), Verdict::OtherGun);
  EXPECT_EQ(putBack.ident, 0x0000ffffffff01f7ull);
  Event none;
  none.space = ~0ull;
  EXPECT_EQ(Judge(&none, ~0ull, ~0ull), Verdict::NoGun);
  EXPECT_EQ(none.space, ~0ull);
}
