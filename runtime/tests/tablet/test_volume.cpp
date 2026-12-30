// The volume tiles on the tablet: the rules (tablet/volume.h), and the whole of volume_panel.cpp around a stand-in of the
// game's button system, laid out as echovr.exe and libr15.so have it.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "evr/events.h"
#include "evr/symbol.h"
#include "tablet/volume.h"
#include "tablet/volume_panel.h"

namespace {
using namespace evr_volume;

TEST(VolumeLevels, StepsStopAtBothEnds) {
  Levels l;
  const auto p = KeyOf("Somebody");
  EXPECT_EQ(l.Of(p), 100);
  EXPECT_EQ(l.Step(p, false), 90);
  for (int i = 0; i < 30; ++i) l.Step(p, false);
  EXPECT_EQ(l.Of(p), 0);
  for (int i = 0; i < 30; ++i) l.Step(p, true);
  EXPECT_EQ(l.Of(p), 200);
  for (int i = 0; i < 10; ++i) l.Step(p, false);
  EXPECT_EQ(l.Of(p), 100);
  EXPECT_EQ(l.size(), 0u) << "100% needs no line";
  l.Step(0, true);
  EXPECT_EQ(l.size(), 0u);
}

TEST(VolumeLevels, NamesAreOneWhateverTheirCapitals) {
  EXPECT_EQ(KeyOf("Some-Body_1"), KeyOf(" some-body_1 "));
  EXPECT_NE(KeyOf("somebody"), KeyOf("somebodz"));
  EXPECT_EQ(KeyOf(""), 0u);
  EXPECT_EQ(KeyOf("  "), 0u);
}

TEST(VolumeLevels, TheFileComesBackAndHoldsNoName) {
  Levels a, b;
  a.Set(KeyOf("somebody"), 30);
  a.Set(KeyOf("other"), 200);
  EXPECT_EQ(a.Text().find("some"), std::string::npos);
  b.Read(a.Text());
  EXPECT_EQ(b.Of(KeyOf("SOMEBODY")), 30);
  EXPECT_EQ(b.Of(KeyOf("other")), 200);
  EXPECT_EQ(b.size(), 2u);
}

TEST(VolumeLevels, ABrokenFileIsReadAsFarAsItGoes) {
  Levels l;
  l.Read("rubbish\n\n0123456789abcdef 50\r\n0123456789abcde0 900\n0123456789abcde1 -5\n0123456789abcde2\n0123456789abcde3 60x\n0123 40\n0123456789abcde4 70");
  EXPECT_EQ(l.size(), 2u);
  EXPECT_EQ(l.Of(0x0123456789abcdefULL), 50);
  EXPECT_EQ(l.Of(0x0123456789abcde4ULL), 70);
  l.Read("");
  EXPECT_EQ(l.size(), 0u);
}

TEST(VolumeLevels, TheOldestGoesWhenItIsFull) {
  Levels l;
  for (std::uint64_t i = 1; i <= kMaxPlayers + 5; ++i) l.Set(i, 50);
  EXPECT_EQ(l.size(), kMaxPlayers);
  EXPECT_EQ(l.Of(1), 100);
  EXPECT_EQ(l.Of(kMaxPlayers + 5), 50);
}

TEST(VolumeScale, QuieterLouderAndNeverRound) {
  std::int16_t v[] = {0, 1000, -1000, 20000, 32767, -32768};
  std::int16_t half[6], twice[6], none[6], same[6];
  for (auto* c : {half, twice, none, same}) std::memcpy(c, v, sizeof(v));
  Scale(half, 6, 50), Scale(twice, 6, 200), Scale(none, 6, 0), Scale(same, 6, 100);
  EXPECT_EQ(half[1], 500);
  EXPECT_EQ(half[5], -16384);
  EXPECT_EQ(twice[1], 2000);
  EXPECT_EQ(twice[2], -2000);
  EXPECT_GT(twice[4], twice[3]);
  EXPECT_LT(twice[5], -30000);
  for (int i = 0; i < 6; ++i) {
    EXPECT_EQ(none[i], 0);
    EXPECT_EQ(same[i], v[i]);
  }
  int last = -40000;
  for (int i = -32768; i <= 32767; ++i) {
    std::int16_t s = static_cast<std::int16_t>(i);
    Scale(&s, 1, 200);
    ASSERT_GE(s, last) << i;
    last = s;
  }
}

constexpr unsigned kOther = 0b0000'0111, kOwn = 0b0000'1111;  // the options of another player and of oneself
constexpr unsigned kBoth = 1u << kDown | 1u << kUp;
Boxes Script(unsigned on) { return {on, 0xFFu & ~on}; }  // as the page's script leaves them

TEST(VolumePage, OnlyOnAnotherPlayersPage) {
  Page p;
  EXPECT_FALSE(p.Step({0, 0xFF}, 5, 100, 0).take) << "closed";
  EXPECT_FALSE(p.Step(Script(kOwn), 5, 100, 0).take) << "our own";
  EXPECT_FALSE(p.Step(Script(kOther), 0, 100, 0).take) << "no name yet";
  EXPECT_EQ(p.Pressable(), 0u);
  const Todo t = p.Step(Script(kOther), 5, 100, 0);
  EXPECT_TRUE(t.take && t.draw && !t.leave);
  EXPECT_EQ(p.Pressable(), 5u);
}

TEST(VolumePage, DrawnThreeTimesThenLeftAlone) {
  Page p;
  int draws = p.Step(Script(kOther), 5, 100, 1000).draw;
  const Boxes ours{kOther | kBoth, 0xFFu & ~(kOther | kBoth)};
  for (std::uint64_t t = 1011; t < 3000; t += 11) {
    const Todo d = p.Step(ours, 5, 100, t);
    EXPECT_FALSE(d.take);
    draws += d.draw;
  }
  EXPECT_EQ(draws, 3);
  EXPECT_TRUE(p.Step(ours, 5, 90, 3000).draw) << "a new level";
  EXPECT_TRUE(p.Step(Script(kOther), 5, 90, 5000).take) << "the script set the page up again (after MUTE)";
}

TEST(VolumePage, LeavesWhenItBecomesOurOwn) {
  Page p;
  p.Step(Script(kOther), 5, 100, 0);
  EXPECT_FALSE(p.Step({0, 0xFF}, 5, 100, 10).leave) << "closing: the tiles go with the page";
  EXPECT_EQ(p.Pressable(), 0u);
  EXPECT_TRUE(p.Step({kOwn | kBoth, 0}, 7, 100, 20).leave);
  EXPECT_FALSE(p.Step(Script(kOwn), 7, 100, 30).leave) << "once";
}

// ---- the whole ----

std::vector<unsigned char> Table() {
  std::vector<unsigned char> t(kTableHead + 10 * kRow);
  auto put = [&](std::size_t row, std::size_t at, const void* v, std::size_t n) { std::memcpy(&t[kTableHead + row * kRow + at], v, n); };
  for (std::size_t r = 0; r < 10; ++r) {
    const std::uint64_t name = r < 8 ? kBox + r : 77 + r, actor = r == 9 ? 1 : kPageActor;
    const float place[3] = {r == 7 ? 0.1164f : 0.0546f + 0.0636f * static_cast<float>(r % 4), r == 7 ? -0.1451f : r < 4 ? -0.082f : -0.156f, 0.015f};
    const float size[3] = {r == 7 ? 0.0212f : 0.02f, 0.02f, 0.015f};
    put(r, kRowName, &name, 8), put(r, kRowActor, &actor, 8), put(r, kRowPlace, place, 12), put(r, kRowSize, size, 12);
  }
  return t;
}

TEST(VolumeBox, MovedOnceAndOnlyInTheTableWeKnow) {
  auto t = Table();
  const auto stock = t;
  const auto* up = &t[kTableHead + 7 * kRow];
  EXPECT_FALSE(BoxInPlace(up, kUp));
  ASSERT_TRUE(PlaceBox(t.data(), t.size()));
  EXPECT_TRUE(BoxInPlace(up, kUp));
  EXPECT_EQ(std::memcmp(up + kRowSize, &t[kTableHead + 6 * kRow] + kRowSize, 12), 0);
  for (std::size_t i = 0; i < t.size(); ++i)
    if (i < kTableHead + 7 * kRow || i >= kTableHead + 8 * kRow) {
      EXPECT_EQ(t[i], stock[i]) << i;
    }
  EXPECT_FALSE(PlaceBox(t.data(), t.size())) << "already there";
  EXPECT_FALSE(PlaceBox(t.data(), t.size() - 1));
  EXPECT_FALSE(PlaceBox(t.data(), 10));
  const void* out = nullptr;
  std::uint64_t n = 0;
  EXPECT_FALSE(ServeTable(nullptr, 100, &out, &n, nullptr));
  ASSERT_TRUE(ServeTable(stock.data(), stock.size(), &out, &n, nullptr));
  EXPECT_EQ(n, stock.size());
  EXPECT_EQ(std::memcmp(out, t.data(), t.size()), 0);
  delete[] static_cast<const unsigned char*>(out);
}

struct Tablet {
  std::vector<unsigned char> table = Table();
  alignas(8) char buttons[0x200] = {};
  alignas(8) char resource[0x40] = {};
  std::uint16_t handles[20], slots[10], reasons[10] = {};
  std::vector<char> instances = std::vector<char>(10 * 400);
  std::map<std::uint64_t, std::string> texts;
  std::map<std::uint64_t, std::uint64_t> pictures;
  std::set<std::uint64_t> shown;
  std::vector<std::string> logs;
  std::string saved;
  std::uint64_t now = 1000;
  int updates = 0, canvases = 0;
  bool canvas = true, otherMod = false;

  template <class T>
  void Put(char* at, std::size_t offset, T v) { std::memcpy(at + offset, &v, sizeof(v)); }
  Tablet();
  void Up(unsigned options) {  // the page's script
    for (unsigned o = 0; o < 8; ++o) reasons[o] = (options >> o & 1) ? 0 : 1;
    for (int o : {6, 7})
      for (const char* e : {"button_%d_bg", "button_%d_sprite", "option_%d_action_label", "option_%d_state_label"}) Show(Sym(e, o), false);
  }
  // CUICanvasInstance: element 0 a picture, 1 the title, then the tiles' (0xE0 each)
  alignas(8) char page[0x2B0] = {};
  alignas(8) char elements[10 * 0xE0] = {};
  // CCanvasUICS with its links, followed at every frame as UpdateBindings does
  alignas(8) char system[0x200] = {};
  std::vector<char> links;
  std::uint32_t lock = 0;
  std::vector<std::uint64_t> tiles;
  int flips = 0;  // the visibility of an element went to and fro
  bool script = false;  // the page's script has 6 and 7 hidden
  void Link(std::uint64_t element, std::uint32_t kind, std::uint16_t canvas = 1) {
    links.resize(links.size() + 0x28);
    char* const l = &links[links.size() - 0x28];
    Put<std::uint16_t>(l, 6, canvas), Put<std::uint32_t>(l, 0xC, kind), Put<std::uint64_t>(l, 0x10, element);
    Put<const void*>(system, 0x138, links.data()), Put<std::uint64_t>(system, 0x168, links.size() / 0x28);
  }
  std::uint32_t Kind(std::size_t i) const {
    std::uint32_t k;
    std::memcpy(&k, &links[i * 0x28 + 0xC], 4);
    return k;
  }
  void Show(std::uint64_t e, bool on) {
    if (on != (shown.count(e) != 0)) ++flips;
    on ? (void)shown.insert(e) : (void)shown.erase(e);
    for (std::size_t i = 0; i < tiles.size(); ++i)
      if (tiles[i] == e) Put<std::uint32_t>(elements, (i + 2) * 0xE0 + 0x10, on ? 0 : 1);
  }
  void Bindings() {
    EXPECT_EQ(lock, 0u);
    for (std::size_t i = 0; i < links.size() / 0x28; ++i) {
      std::uint64_t e;
      std::uint16_t canvas;
      std::memcpy(&e, &links[i * 0x28 + 0x10], 8), std::memcpy(&canvas, &links[i * 0x28 + 6], 2);
      if (canvas != 1) continue;
      if (Kind(i) == 3) Show(e, false);
      if (Kind(i) == 0) texts[e] = "";
      if (Kind(i) == 6) pictures[e] = 0;
    }
  }
  std::uint32_t places[4] = {0, 0, 0, 5};
  char chars[64] = "none";
  void Title(const char* name) { std::snprintf(chars + 5, 30, "%s", name); }
  void Closed() {
    for (unsigned o = 0; o < 8; ++o) reasons[o] |= 2;
  }
  void Frames(int n) {
    for (int i = 0; i < n; ++i) {
      now += 100, OnUpdate(buttons);
      if (script) Bindings();
    }
  }
  void Press(std::uint64_t box, const char* what = "delegate_OnRelease") {
    char e[evr::event_layout::kEventBytes] = {};
    Put(e, evr::event_layout::kSymbolOffset, evr::Symbol64(what));
    Put(e, evr::event_layout::kComponentOffset, box);
    OnEvent(1, reinterpret_cast<std::uint64_t>(e));
  }
  static std::uint64_t Sym(const char* f, int n) {
    char s[40];
    std::snprintf(s, sizeof(s), f, n);
    return evr::Symbol64(std::string_view(s));
  }
  bool Said(const char* what) const {
    for (const auto& l : logs)
      if (l.find(what) != std::string::npos) return true;
    return false;
  }
};
Tablet* g_t = nullptr;
int g_netGame = 0;

Tablet::Tablet() {
  g_t = this;
  ResetForTest();
  PlaceBox(table.data(), table.size());
  Put<const void*>(resource, 0, table.data() + kTableHead);
  Put<std::uint64_t>(resource, 0x30, 10);
  for (std::uint16_t i = 0; i < 10; ++i) {
    slots[i] = static_cast<std::uint16_t>(9 - i);  // a slot is not the place
    handles[(9 - i) * 2] = i, handles[(9 - i) * 2 + 1] = static_cast<std::uint16_t>(3 + i);
    Put<std::uint16_t>(instances.data(), i * 400u, i);
  }
  Put<const void*>(buttons, 0xD0, resource), Put<const void*>(buttons, 0xE0, handles), Put<const void*>(buttons, 0xF0, slots);
  Put<const void*>(buttons, 0xF8, reasons), Put<const void*>(buttons, 0x110, instances.data()), Put<std::uint16_t>(buttons, 0x10A, 10);
  Put<const void*>(buttons, 0x80, this);
  g_platform.update = [](void*) { ++g_t->updates; };
  g_platform.enable = [](void*, std::uint32_t h, std::uint32_t why) {
    const std::uint16_t place = g_t->handles[(h & 0xFFFF) * 2];
    EXPECT_EQ(h >> 16, 3u + place);
    g_t->reasons[place] &= static_cast<std::uint16_t>(~why);
  };
  g_platform.disable = [](void*, std::uint32_t h, std::uint32_t why) { g_t->reasons[g_t->handles[(h & 0xFFFF) * 2]] |= static_cast<std::uint16_t>(why); };
  g_platform.canvas = [](void* space, std::uint64_t actor) {
    EXPECT_EQ(space, g_t);
    EXPECT_EQ(actor, kPageActor);
    ++g_t->canvases;
    return g_t->canvas ? Canvas{g_t->system, 0x20001} : Canvas{};
  };
  Put<const void*>(page, 0x90, elements), Put<std::uint64_t>(page, 0xC0, 10), Put<const void*>(page, 0x268, places);
  Put<const void*>(page, 0x268 + 0x38, chars);
  Put<std::uint32_t>(elements, 0xE0 + 8, 1), Put<std::uint32_t>(elements, 0xE0 + 0x90, 3), Put<std::uint32_t>(elements, 0xE0 + 0x94, 30);
  g_platform.element = [](const Canvas& at, std::uint64_t name, std::uint32_t* number) -> const void* {
    EXPECT_EQ(at.handle, 0x20001u);
    const auto tile = std::find(g_t->tiles.begin(), g_t->tiles.end(), name);
    if (name != evr::Symbol64("title") && tile == g_t->tiles.end()) return nullptr;
    *number = tile == g_t->tiles.end() ? 1 : 2 + static_cast<std::uint32_t>(tile - g_t->tiles.begin());
    return g_t->page;
  };
  g_platform.show = [](const Canvas&, std::uint64_t e, bool on) { g_t->Show(e, on); };
  g_platform.text = [](const Canvas& at, std::uint64_t e, const char* s) {
    EXPECT_EQ(at.handle, 0x20001u);
    g_t->texts[e] = s;
  };
  g_platform.picture = [](const Canvas&, std::uint64_t e, std::uint64_t s) { g_t->pictures[e] = s; };
  g_platform.now = [] { return g_t->now; };
  g_platform.userName = [](void*, std::uint32_t user) -> const char* { return user == 1 ? "SomeBody" : user == 2 ? "Other" : nullptr; };
  g_platform.read = [] { return g_t->saved; };
  g_platform.save = [](const std::string& s) { g_t->saved = s; };
  g_platform.log = [](const char* l) { g_t->logs.emplace_back(l); };
  for (int o : {6, 7})
    for (const char* e : {"button_%d_bg", "button_%d_sprite", "option_%d_action_label", "option_%d_state_label"}) tiles.push_back(Sym(e, o));
  Put<const void*>(system, 0x178, &lock);
  Up(0);
  Closed();
}

struct Voip {
  alignas(8) char at[0x100] = {};
  Voip() { const void* p = &g_netGame; std::memcpy(at + 0xB8, &p, 8); }
};

TEST(VolumeTablet, AnotherPlayersPage) {
  Tablet t;
  Voip v;
  ASSERT_TRUE(Start(true));
  t.Frames(3);
  EXPECT_EQ(t.canvases, 0) << "nothing is looked up while the page is closed";
  EXPECT_TRUE(t.shown.empty());
  t.Title("SomeBody");
  t.Up(kOther);
  t.Frames(1);
  EXPECT_EQ(t.shown.size(), 8u);
  EXPECT_EQ(t.texts[Tablet::Sym("option_%d_action_label", 6)], "VOLUME -");
  EXPECT_EQ(t.texts[Tablet::Sym("option_%d_action_label", 7)], "VOLUME +");
  EXPECT_EQ(t.texts[Tablet::Sym("option_%d_state_label", 7)], "100%");
  EXPECT_EQ(t.reasons[6], 0);
  EXPECT_EQ(t.reasons[7], 0);
  EXPECT_EQ(t.reasons[4], 1) << "the others stay the script's";
  t.Press(kBox + 6), t.Press(kBox + 6);
  t.Press(kBox + 6, "delegate_OnFullyDepressed");
  t.Press(kBox + 1);
  t.Frames(1);
  EXPECT_EQ(t.texts[Tablet::Sym("option_%d_state_label", 6)], "80%");
  EXPECT_EQ(PercentOf(v.at, 1), 80);
  EXPECT_EQ(PercentOf(v.at, 2), 100);
  EXPECT_EQ(PercentOf(v.at, 3), 100) << "gone";
  EXPECT_FALSE(t.saved.empty());
  EXPECT_EQ(t.saved.find("SomeBody"), std::string::npos);
  for (const auto& l : t.logs) EXPECT_EQ(l.find("SomeBody"), std::string::npos);
  t.Up(kOther);  // MUTE was pressed: the script starts over
  t.Frames(1);
  EXPECT_EQ(t.shown.size(), 8u);
  EXPECT_EQ(t.reasons[6], 0);
  t.Closed();
  t.Frames(1);
  t.Press(kBox + 7);
  EXPECT_EQ(PercentOf(v.at, 1), 80) << "a closed page takes no press";
  t.Title("Me");
  t.Up(kOwn);
  t.reasons[6] = t.reasons[7] = 0;  // the script forgot ours
  t.Frames(1);
  EXPECT_TRUE(t.shown.empty());
  EXPECT_EQ(t.reasons[6], 1);
  EXPECT_EQ(t.reasons[7], 1);
  EXPECT_EQ(t.updates, 8) << "the game's own update ran at every frame";
  // the next start of the game
  const std::string saved = t.saved;
  Tablet again;
  again.saved = saved;
  ASSERT_TRUE(Start(true));
  EXPECT_EQ(PercentOf(v.at, 1), 80);
}

// Seen in VR on 2026-12-30: the page's links hid the tiles again at every frame, and they flashed.
TEST(VolumeTablet, ThePagesOwnLinksDoNotWin) {
  Tablet t;
  const std::uint64_t bg = Tablet::Sym("button_%d_bg", 6), level = Tablet::Sym("option_%d_state_label", 7), other = Tablet::Sym("button_%d_bg", 4);
  for (std::uint64_t e : t.tiles) t.Link(e, 3);
  for (int o : {6, 7}) {
    t.Link(Tablet::Sym("option_%d_action_label", o), 0), t.Link(Tablet::Sym("option_%d_state_label", o), 0);
    t.Link(Tablet::Sym("button_%d_sprite", o), 6), t.Link(Tablet::Sym("option_%d_state_label", o), 2);
  }
  const std::size_t ours = t.links.size() / 0x28;
  t.Link(bg, 2), t.Link(other, 3), t.Link(bg, 3, 2);  // the colour all tiles have, another tile, another canvas
  t.script = true;
  const auto stock = t.links;
  const float grey[3] = {0.78f, 0.78f, 0.78f};
  std::memcpy(t.elements + (2 + 2) * 0xE0 + 0x78, grey, 12), std::memcpy(t.elements + (2 + 6) * 0xE0 + 0x78, grey, 12);
  ASSERT_TRUE(Start(true));
  t.Title("SomeBody");
  t.Frames(2);
  EXPECT_EQ(t.links, stock) << "closed: nothing is touched";
  t.Up(kOther);
  t.flips = 0;
  t.Frames(50);
  EXPECT_EQ(t.shown.size(), 8u);
  EXPECT_EQ(t.flips, 8) << "shown once, never flashing";
  EXPECT_EQ(t.texts[level], "100%");
  EXPECT_NE(t.pictures[Tablet::Sym("button_%d_sprite", 6)], 0u);
  EXPECT_EQ(std::memcmp(t.elements + (2 + 3) * 0xE0 + 0x78, grey, 12), 0);
  for (std::size_t i = 0; i < ours; ++i) EXPECT_GT(t.Kind(i), 7u) << i;
  EXPECT_EQ(t.Kind(ours), 2u);
  EXPECT_EQ(t.Kind(ours + 1), 3u);
  EXPECT_EQ(t.Kind(ours + 2), 3u);
  EXPECT_TRUE(t.Said("16 of the page's own links"));
  t.Press(kBox + 7), t.Frames(3);
  EXPECT_EQ(t.texts[level], "110%");
  t.Link(bg, 3);  // the script made a new one
  t.Frames(2);
  EXPECT_EQ(t.shown.size(), 8u);
  t.lock = 1;  // the game is at its table: we do not wait for it
  t.script = false, t.Frames(2), t.script = true;
  t.lock = 0;
  t.Closed();
  t.Frames(3);
  EXPECT_EQ(t.shown.size(), 8u) << "the tiles slide out with the page";
  t.lock = 1, t.script = false;
  t.Frames(10);
  EXPECT_GT(t.Kind(0), 7u) << "held just then";
  t.lock = 0, t.script = true;
  t.Frames(2);
  EXPECT_TRUE(t.shown.empty());
  EXPECT_EQ(std::memcmp(t.links.data(), stock.data(), stock.size()), 0) << "all given back";
  const int looks = t.canvases;
  t.Frames(5);
  EXPECT_EQ(t.canvases, looks) << "and nothing more to do";
  t.Up(kOther), t.Frames(2);
  EXPECT_EQ(t.shown.size(), 8u);
  t.Title("Me"), t.Up(kOwn), t.Frames(2);
  EXPECT_TRUE(t.shown.empty());
  EXPECT_EQ(std::memcmp(t.links.data(), stock.data(), stock.size()), 0);
}

TEST(VolumeTablet, TheCanvasGoesWhileItIsOurs) {
  Tablet t;
  t.Link(t.tiles[0], 3);
  Start(true);
  t.Title("SomeBody"), t.Up(kOther), t.Frames(2);
  t.canvas = false;
  t.Closed(), t.Frames(20);
  const int looks = t.canvases;
  t.Frames(5);
  EXPECT_EQ(t.canvases, looks);
  EXPECT_FALSE(t.Said("no canvas"));
}

TEST(VolumeTablet, WhatIsMissingKeepsItAway) {
  {
    Tablet t;
    EXPECT_FALSE(Start(false));
    EXPECT_TRUE(t.Said("voice fix"));
    t.Title("SomeBody"), t.Up(kOther), t.Frames(2);
    EXPECT_TRUE(t.shown.empty());
    EXPECT_EQ(t.updates, 2);
  }
  {
    Tablet t;
    t.canvas = false;
    Start(true);
    t.Title("SomeBody"), t.Up(kOther), t.Frames(20);
    EXPECT_TRUE(t.shown.empty());
    EXPECT_EQ(t.reasons[6], 1);
    EXPECT_EQ(std::count_if(t.logs.begin(), t.logs.end(), [](const std::string& l) { return l.find("no canvas") != std::string::npos; }), 1);
  }
  for (int what = 0; what < 5; ++what) {  // no name can be read
    Tablet t;
    Start(true);
    t.Title(what == 0 ? "" : "SomeBody");
    if (what == 1) t.Put<std::uint32_t>(t.elements, 0xE0 + 8, 2);
    if (what == 2) t.Put<std::uint64_t>(t.page, 0xC0, 1);
    if (what == 3) t.Put<const void*>(t.page, 0x90, nullptr);
    if (what == 4) g_platform.element = [](const Canvas&, std::uint64_t, std::uint32_t*) -> const void* { return nullptr; };
    t.Up(kOther), t.Frames(5);
    EXPECT_FALSE(t.Said("no name")) << "it may still come";
    t.Frames(20);
    EXPECT_TRUE(t.shown.empty()) << what;
    EXPECT_TRUE(t.Said("no name")) << what;
    if (what != 0) continue;
    t.Title("SomeBody"), t.Frames(1);
    EXPECT_EQ(t.shown.size(), 8u) << "late, but there";
  }
  {
    Tablet t;
    t.table = Table();  // option 7's box was not moved
    t.Put<const void*>(t.resource, 0, t.table.data() + kTableHead);
    Start(true);
    t.Title("SomeBody"), t.Up(kOther), t.Frames(20);
    EXPECT_TRUE(t.shown.empty());
    EXPECT_TRUE(t.Said("page differs"));
  }
  {
    Tablet t;  // another level's buttons, a table that is not one
    Start(true);
    t.Put<const void*>(t.buttons, 0xD0, nullptr);
    t.Frames(1);
    t.Put<const void*>(t.buttons, 0xD0, t.resource);
    t.Put<std::uint64_t>(t.resource, 0x30, 3);
    t.Frames(1);
    t.Put<std::uint64_t>(t.resource, 0x30, 1ULL << 40);
    t.Frames(1);
    EXPECT_EQ(t.updates, 3);
    EXPECT_EQ(t.canvases, 0);
  }
}

}  // namespace
