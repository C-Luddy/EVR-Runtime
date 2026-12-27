// The gun event gate on a stand-in of the game's equipment system.
#include <gtest/gtest.h>

#include <cstring>
#include <memory>

#include "combat/gun_event.h"
#include "evr/events.h"
#include "features/gunvent/gunvent_quest.h"

using namespace evr::quest::gunvent;

namespace evr {
void GateComponentEvents(EventGate) {}
}  // namespace evr

namespace {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u64 kSpace = 0xcb9977f7fc2b4526ull, kGun = 0x0000ffffffff0128ull, kNone = ~0ull;

// Forty players: handle n (generation 7) has record 39 - n.
struct System {
    alignas(16) u8 b[0x200] = {};
    u16 table[40][2] = {};
    alignas(8) u8 records[40][kRecordSize] = {};
    System() {
        for (u16 i = 0; i < 40; ++i) table[i][0] = static_cast<u16>(39 - i), table[i][1] = 7;
        const u64 t = reinterpret_cast<u64>(table), r = reinterpret_cast<u64>(records);
        std::memcpy(b + kHandles, &t, 8);
        std::memcpy(b + kRecords, &r, 8);
    }
    u8* Record(u64 handle) { return records[table[handle & 0xFFFF][0]]; }
    void SetLocal(u64 handle, u32 on) { std::memcpy(Record(handle) + kIsLocal, &on, 4); }
};
u64 Handle(int n) { return 7u << 16 | static_cast<u32>(n); }

// What libr15's SetWeaponActor does.
void GameSet(void* system, u64 handle, u64 space, u64 actor) {
    u8* record = static_cast<System*>(system)->Record(handle);
    std::memcpy(record + kWeaponSpace, &space, 8);
    std::memcpy(record + kWeaponActor, &actor, 8);
}

struct Event {
    u64 words[5] = {evr_gun_event::kVentPressed, kNone, 0x0000ffffffffffffull, 0x6aea99eeb2bab6c4ull, 0xfffffffe0000ffffull};
    bool Send() { return OnEvent(0, reinterpret_cast<u64>(words)); }
};

struct GunVent : testing::Test {
    std::unique_ptr<System> s = std::make_unique<System>();
    void SetUp() override { SetForTest(&GameSet); }
};
}  // namespace

TEST_F(GunVent, OurVentGetsOurGun) {
    s->SetLocal(Handle(3), 1);
    SetWeaponActor(s.get(), Handle(3), kSpace, kGun);
    SetWeaponActor(s.get(), Handle(4), kSpace, 0x0000ffffffff0200ull);  // another player's, set later
    Event e;
    EXPECT_TRUE(e.Send());
    EXPECT_EQ(e.words[1], kSpace);
    EXPECT_EQ(e.words[2], kGun);
    EXPECT_EQ(e.words[4], 0xfffffffe0000ffffull);
}

TEST_F(GunVent, TheGunIsReadWhenTheEventComes) {
    SetWeaponActor(s.get(), Handle(3), kSpace, kNone);
    s->SetLocal(Handle(3), 1);  // said only later
    GameSet(s.get(), Handle(3), kSpace, kGun);
    Event e;
    e.Send();
    EXPECT_EQ(e.words[2], kGun);
}

TEST_F(GunVent, ManyOtherPlayersDoNotPushOursOut) {
    s->SetLocal(Handle(0), 1);
    SetWeaponActor(s.get(), Handle(0), kSpace, kGun);
    for (int round = 0; round < 50; ++round)
        for (int i = 1; i < 16; ++i) SetWeaponActor(s.get(), Handle(i), kSpace, 0x0000ffffffff0300ull);
    Event e;
    e.Send();
    EXPECT_EQ(e.words[2], kGun);
}

TEST_F(GunVent, NothingKnownLeavesTheEvent) {
    Event e;
    EXPECT_TRUE(e.Send());
    EXPECT_EQ(e.words[1], kNone);
    SetWeaponActor(s.get(), Handle(4), kSpace, kGun);  // not this player's
    EXPECT_TRUE(e.Send());
    EXPECT_EQ(e.words[1], kNone);
}

TEST_F(GunVent, AnOldHandleOrALostSystemIsNotRead) {
    s->SetLocal(Handle(3), 1);
    SetWeaponActor(s.get(), Handle(3), kSpace, kGun);
    s->table[3][1] = 8;  // the place belongs to another player now
    Event e;
    e.Send();
    EXPECT_EQ(e.words[1], kNone);
    s->table[3][1] = 7;
    const u64 gone = 0x10;
    std::memcpy(s->b + kRecords, &gone, 8);
    EXPECT_TRUE(e.Send());
    EXPECT_EQ(e.words[1], kNone);
}

TEST_F(GunVent, OtherEventsAndOtherPlayersPass) {
    s->SetLocal(Handle(3), 1);
    SetWeaponActor(s.get(), Handle(3), kSpace, kGun);
    Event other;
    other.words[4] = 0x000000030000ffffull;
    EXPECT_TRUE(other.Send());
    EXPECT_EQ(other.words[1], kNone);
    Event click;
    click.words[0] = 1;
    EXPECT_TRUE(click.Send());
    EXPECT_EQ(click.words[1], kNone);
}
