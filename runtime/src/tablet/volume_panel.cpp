#include "tablet/volume_panel.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string_view>

#include "evr/events.h"
#include "evr/symbol.h"
#include "tablet/volume.h"

namespace evr_volume {

Platform g_platform;

namespace {

// CR15ButtonInteractCS. A box's place is [handles][slot]; reasons and instances go by place, `slots` leads back.
constexpr std::size_t kSpace = 0x80, kResource = 0xD0, kHandles = 0xE0, kSlots = 0xF0, kReasons = 0xF8, kCount = 0x10A, kInstances = 0x110;
constexpr std::size_t kInstance = 400;
constexpr std::size_t kResourceRows = 0x00, kResourceCount = 0x30;
constexpr std::uint16_t kByScript = 0x1;  // why a box is off: the page's script
constexpr std::size_t kNetGame = 0xB8;    // CR15NetVoipReceiverCS

constexpr std::uint64_t kTitle = evr::Symbol64("title");  // on a player's page: the name
constexpr std::uint64_t kRelease = evr::Symbol64("delegate_OnRelease");
constexpr std::uint64_t kSprite[2] = {0x233f428d38db6487ULL, evr::Symbol64("unmute")};  // a small and a big loudspeaker
constexpr const char* kLabel[2] = {"VOLUME -", "VOLUME +"};
struct Tile {
  std::uint64_t back, picture, label, level;
};
constexpr Tile kTiles[2] = {
    {evr::Symbol64("button_6_bg"), evr::Symbol64("button_6_sprite"), evr::Symbol64("option_6_action_label"), evr::Symbol64("option_6_state_label")},
    {evr::Symbol64("button_7_bg"), evr::Symbol64("button_7_sprite"), evr::Symbol64("option_7_action_label"), evr::Symbol64("option_7_state_label")}};

template <class T>
T At(const void* base, std::size_t offset) {
  T v;
  std::memcpy(&v, static_cast<const char*>(base) + offset, sizeof(v));
  return v;
}

std::mutex g_mutex;  // never held in a call to the game
Levels g_levels;
Page g_page;
void* g_owner = nullptr;  // the button system whose page `g_page` is
std::uint64_t g_nameless = 0;  // since when a player's page is up without a name, ms
std::atomic<bool> g_on{false};
std::atomic<unsigned> g_said{0};

void Say(unsigned bit, const char* line) {  // once
  if ((g_said.fetch_or(1u << bit) & 1u << bit) == 0 && g_platform.log != nullptr) g_platform.log(line);
}

/// The text an element shows now, read as CUICanvasInstance::SetText finds the place it writes to. "": none.
std::string_view TextOf(const Canvas& at, std::uint64_t name) {
  constexpr std::size_t kElements = 0x90, kElementCount = 0xC0, kStrings = 0x268;                     // CUICanvasInstance
  constexpr std::size_t kElement = 0xE0, kType = 0x08, kString = 0x90, kCapacity = 0x94, kChars = 0x38;  // an element; CStringTable
  constexpr std::uint32_t kText = 1;
  std::uint32_t number = ~0u;
  const void* const canvas = g_platform.element(at, name, &number);
  if (canvas == nullptr || number >= At<std::uint64_t>(canvas, kElementCount)) return {};
  const char* const elements = At<const char*>(canvas, kElements);
  if (elements == nullptr) return {};
  const char* const element = elements + number * kElement;
  if (At<std::uint32_t>(element, kType) != kText) return {};
  const char* const places = At<const char*>(canvas, kStrings);
  const char* const chars = At<const char*>(canvas, kStrings + kChars);
  if (places == nullptr || chars == nullptr) return {};
  const char* const text = chars + At<std::uint32_t>(places, std::size_t{At<std::uint32_t>(element, kString)} * 4);
  const std::size_t most = std::min<std::size_t>(At<std::uint32_t>(element, kCapacity), 128);
  std::size_t n = 0;
  while (n < most && text[n] != 0) ++n;
  return {text, n};
}

struct Found {
  unsigned here = 0;
  Boxes boxes;
  std::uint32_t handle[kOptions] = {};
  bool inPlace = true;
};

Found Look(const void* buttons) {
  Found f;
  const void* const resource = At<const void*>(buttons, kResource);
  if (resource == nullptr) return f;
  const auto* const rows = At<const unsigned char*>(resource, kResourceRows);
  const std::uint64_t known = At<std::uint64_t>(resource, kResourceCount);
  const std::size_t count = At<std::uint16_t>(buttons, kCount);
  const auto* const handles = At<const std::uint16_t*>(buttons, kHandles);
  const auto* const slots = At<const std::uint16_t*>(buttons, kSlots);
  const auto* const reasons = At<const std::uint16_t*>(buttons, kReasons);
  const auto* const instances = At<const char*>(buttons, kInstances);
  if (rows == nullptr || handles == nullptr || slots == nullptr || reasons == nullptr || instances == nullptr) return f;
  if (known > 8192 || count > known) return f;
  for (std::size_t i = 0; i < count; ++i) {
    const std::size_t row = At<std::uint16_t>(instances, i * kInstance);
    if (row >= known) return Found{};
    const unsigned char* const r = rows + row * kRow;
    const std::uint64_t option = At<std::uint64_t>(r, kRowName) - kBox;
    if (option >= kOptions || At<std::uint64_t>(r, kRowActor) != kPageActor) continue;
    const std::uint16_t slot = slots[i];
    if (slot >= known) return Found{};
    f.here |= 1u << option;
    f.handle[option] = slot | static_cast<std::uint32_t>(handles[slot * 2 + 1]) << 16;
    if (reasons[i] == 0) f.boxes.live |= 1u << option;
    if ((reasons[i] & kByScript) != 0) f.boxes.off |= 1u << option;
    if ((option == kDown || option == kUp) && !BoxInPlace(r, static_cast<unsigned>(option))) f.inPlace = false;
  }
  return f;
}

void Draw(const Canvas& at, int percent) {
  char level[8];
  std::snprintf(level, sizeof(level), "%d%%", percent);
  for (int i = 0; i < 2; ++i) {
    g_platform.picture(at, kTiles[i].picture, kSprite[i]);
    g_platform.text(at, kTiles[i].label, kLabel[i]);
    g_platform.text(at, kTiles[i].level, level);
    for (std::uint64_t e : {kTiles[i].back, kTiles[i].picture, kTiles[i].label, kTiles[i].level}) g_platform.show(at, e, true);
  }
}

void Hide(const Canvas& at) {
  for (const Tile& t : kTiles)
    for (std::uint64_t e : {t.back, t.picture, t.label, t.level}) g_platform.show(at, e, false);
}

void UpdatePage(void* buttons) {
  const Found f = Look(buttons);
  if (f.here == 0) return;  // another level's buttons
  if (f.here != (1u << kOptions) - 1 || !f.inPlace) return Say(0, "volume: off: the tablet's page differs");
  if (g_platform.otherMod != nullptr && (f.boxes.live & 1u << kStats) != 0) {
    static std::atomic<int> other{-1};
    if (other.load() < 0) other.store(g_platform.otherMod() ? 1 : 0);
    if (other.load() == 1) return Say(1, "volume: off: another tablet mod has its own");
  }
  Say(2, "volume: the tablet's player page is there");
  // The canvas is needed for whose page it is, so only while the page is up.
  Canvas at;
  if ((f.boxes.live & 1u << kStats) != 0) {
    at = g_platform.canvas(At<void*>(buttons, kSpace), kPageActor);
    if (at.system == nullptr) return Say(3, "volume: off: the tablet's player page has no canvas");
  }
  const std::uint64_t player = at.system != nullptr ? KeyOf(TextOf(at, kTitle)) : 0;
  const std::uint64_t now = g_platform.now();
  Todo todo;
  int percent = kStock;
  bool nameless = false;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_owner != buttons) {
      if ((f.boxes.live & 1u << kStats) == 0) return;
      g_owner = buttons;
      g_page = {};
    }
    percent = g_levels.Of(player);
    todo = g_page.Step(f.boxes, player, percent, now);
    if (at.system == nullptr || player != 0) g_nameless = 0;
    else if (g_nameless == 0) g_nameless = now;
    nameless = g_nameless != 0 && now - g_nameless > 1000;
  }
  if (nameless) Say(5, "volume: a player's page has no name on it");
  if (at.system != nullptr && (f.boxes.live & 1u << kGhostAll) != 0) Say(6, "volume: your own page: no volume there");
  if (todo.leave) {
    Hide(at);
    for (unsigned o : {kDown, kUp}) g_platform.disable(buttons, f.handle[o], kByScript);
  }
  if (todo.take)
    for (unsigned o : {kDown, kUp}) g_platform.enable(buttons, f.handle[o], kByScript);
  if (todo.draw) {
    Draw(at, percent);
    Say(4, "volume: shown on a player's page");
  }
}

}  // namespace

bool BoxInPlace(const unsigned char* row, unsigned option) {
  const float x = At<float>(row, kRowPlace), y = At<float>(row, kRowPlace + 4);
  const float wantX = option == kDown ? 0.182f : 0.245f, wantY = -0.156f;
  return x > wantX - 0.004f && x < wantX + 0.004f && y > wantY - 0.004f && y < wantY + 0.004f;
}

bool PlaceBox(unsigned char* table, std::size_t size) {
  if (size < kTableHead || (size - kTableHead) % kRow != 0) return false;
  unsigned char *up = nullptr, *down = nullptr;
  for (std::size_t at = kTableHead; at < size; at += kRow) {
    if (At<std::uint64_t>(table, at + kRowActor) != kPageActor) continue;
    if (At<std::uint64_t>(table, at + kRowName) == kBox + kDown) down = table + at;
    if (At<std::uint64_t>(table, at + kRowName) == kBox + kUp) up = table + at;
  }
  if (up == nullptr || down == nullptr || !BoxInPlace(down, kDown) || BoxInPlace(up, kUp)) return false;
  float place[3], size3[3];
  std::memcpy(place, down + kRowPlace, sizeof(place));
  std::memcpy(size3, down + kRowSize, sizeof(size3));
  place[0] += 0.0633f;  // from one tile to the next
  std::memcpy(up + kRowPlace, place, sizeof(place));
  std::memcpy(up + kRowSize, size3, sizeof(size3));
  return true;
}

bool ServeTable(const void* original, std::uint64_t size, const void** out, std::uint64_t* outSize, void*) {
  if (original == nullptr || size == 0 || size > 1 << 20) return false;
  auto table = std::make_unique<unsigned char[]>(static_cast<std::size_t>(size));
  std::memcpy(table.get(), original, static_cast<std::size_t>(size));
  if (!PlaceBox(table.get(), static_cast<std::size_t>(size))) return false;
  // Kept for good: 12 KB, and the game reads the tablet's level once or twice.
  *out = table.release();
  *outSize = size;
  return true;
}

bool Start(bool voices) {
  const Platform& p = g_platform;
  if (p.log == nullptr) return false;
  if (!voices) return p.log("volume: off: it needs the voice fix, which is off"), false;
  if (p.read != nullptr) {
    const std::string text = p.read();
    std::lock_guard<std::mutex> lock(g_mutex);
    g_levels.Read(text);
  }
  g_on.store(true, std::memory_order_release);
  p.log("volume: on: VOLUME - and VOLUME + on the tablet's page of a player");
  return true;
}

void OnUpdate(void* buttons) {
  if (buttons != nullptr && g_on.load(std::memory_order_acquire)) UpdatePage(buttons);
  g_platform.update(buttons);
}

void OnEvent(std::uint64_t, std::uint64_t event) {
  if (!g_on.load(std::memory_order_acquire)) return;
  const auto* const e = reinterpret_cast<const char*>(event);
  if (At<std::uint64_t>(e, evr::event_layout::kSymbolOffset) != kRelease) return;
  const std::uint64_t box = At<std::uint64_t>(e, evr::event_layout::kComponentOffset);
  if (box != kBox + kDown && box != kBox + kUp) return;
  std::string text;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    const std::uint64_t player = g_page.Pressable();
    if (player == 0) return;
    g_levels.Step(player, box == kBox + kUp);  // drawn at the page's next update
    text = g_levels.Text();
  }
  if (g_platform.save != nullptr) g_platform.save(text);
}

int PercentOf(void* voip, std::uint32_t user) {
  if (!g_on.load(std::memory_order_acquire)) return kStock;
  void* const netGame = At<void*>(voip, kNetGame);
  const char* const name = netGame != nullptr ? g_platform.userName(netGame, user) : nullptr;
  if (name == nullptr) return kStock;
  const std::uint64_t player = KeyOf(name);
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_levels.Of(player);
}

void ResetForTest() {
  g_on = false;
  g_said = 0;
  g_levels = {};
  g_page = {};
  g_owner = nullptr;
  g_nameless = 0;
  g_platform = {};
}

}  // namespace evr_volume
