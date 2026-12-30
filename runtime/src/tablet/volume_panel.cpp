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
bool g_linksOff = false;  // the page's links to the two tiles (SetLinks)
std::uint64_t g_nameless = 0;  // since when a player's page is up without a name, ms
std::atomic<bool> g_on{false};
std::atomic<unsigned> g_said{0};

void Say(unsigned bit, const char* line) {  // once
  if ((g_said.fetch_or(1u << bit) & 1u << bit) == 0 && g_platform.log != nullptr) g_platform.log(line);
}

// CUICanvasInstance, an element of it, and CStringTable
constexpr std::size_t kElements = 0x90, kElementCount = 0xC0, kStrings = 0x268;
constexpr std::size_t kElement = 0xE0, kType = 0x08, kHidden = 0x10, kColour = 0x78, kString = 0x90, kCapacity = 0x94, kChars = 0x38;
constexpr std::uint32_t kText = 1;

struct Element {
  const void* canvas = nullptr;
  char* row = nullptr;  // null: there is none
};
Element Find(const Canvas& at, std::uint64_t name) {
  std::uint32_t number = ~0u;
  const void* const canvas = g_platform.element(at, name, &number);
  if (canvas == nullptr || number >= At<std::uint64_t>(canvas, kElementCount)) return {};
  char* const rows = At<char*>(canvas, kElements);
  return rows != nullptr ? Element{canvas, rows + number * kElement} : Element{};
}

/// The text an element shows now, read as CUICanvasInstance::SetText finds the place it writes to. "": none.
std::string_view TextOf(const Canvas& at, std::uint64_t name) {
  const Element e = Find(at, name);
  if (e.row == nullptr || At<std::uint32_t>(e.row, kType) != kText) return {};
  const char* const places = At<const char*>(e.canvas, kStrings);
  const char* const chars = At<const char*>(e.canvas, kStrings + kChars);
  if (places == nullptr || chars == nullptr) return {};
  const char* const text = chars + At<std::uint32_t>(places, std::size_t{At<std::uint32_t>(e.row, kString)} * 4);
  const std::size_t most = std::min<std::size_t>(At<std::uint32_t>(e.row, kCapacity), 128);
  std::size_t n = 0;
  while (n < most && text[n] != 0) ++n;
  return {text, n};
}

// The page's script fills its elements through links that CCanvasUICS::UpdateBindings follows at every frame: a variable
// of the script goes to the text, the picture or the visibility of an element. For our tiles they would win over us at
// every frame, so they are off while the tiles are ours: that function passes over a kind above 7.
constexpr std::size_t kLinks = 0x138, kLinkCount = 0x168, kLinkLock = 0x178;                                    // CCanvasUICS
constexpr std::size_t kLink = 0x28, kLinkCanvas = 0x06, kLinkKind = 0x0C, kLinkElement = 0x10;                 // a link
constexpr std::uint32_t kLinkOff = 0x100, kColourLink = 2, kMostLinks = 1 << 16;

/// Switches the links of our tiles off or on. How many were; -1: the game holds the table, again at the next frame.
int SetLinks(const Canvas& at, bool on) {
  auto* const lock = At<std::atomic<std::uint32_t>*>(at.system, kLinkLock);
  if (lock == nullptr) return 0;
  for (int turn = 0;; ++turn) {  // the game's own spin lock
    std::uint32_t open = 0;
    if (lock->compare_exchange_weak(open, 1, std::memory_order_acquire)) break;
    if (turn == 2000) return -1;
  }
  int changed = 0;
  char* const links = At<char*>(at.system, kLinks);
  const std::uint64_t count = links != nullptr ? At<std::uint64_t>(at.system, kLinkCount) : 0;
  for (std::uint64_t i = 0; count <= kMostLinks && i < count; ++i) {
    char* const link = links + i * kLink;
    if (At<std::uint16_t>(link, kLinkCanvas) != (at.handle & 0xFFFF)) continue;
    const std::uint32_t kind = At<std::uint32_t>(link, kLinkKind);
    if (((kind & kLinkOff) != 0) != on) continue;
    const std::uint64_t element = At<std::uint64_t>(link, kLinkElement);
    for (const Tile& t : kTiles) {
      if (element != t.back && element != t.picture && element != t.label && element != t.level) continue;
      if (element == t.back && (kind & ~kLinkOff) == kColourLink) continue;  // all eight tiles have the same
      const std::uint32_t now = kind ^ kLinkOff;
      std::memcpy(link + kLinkKind, &now, sizeof(now));
      ++changed;
      break;
    }
  }
  lock->store(0, std::memory_order_release);
  return changed;
}

/// Something took the tiles off the page after all.
bool Hidden(const Canvas& at) {
  for (const Tile& t : kTiles)
    for (std::uint64_t name : {t.back, t.label}) {
      const Element e = Find(at, name);
      if (e.row != nullptr && At<std::uint32_t>(e.row, kHidden) != 0) return true;
    }
  return false;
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
    // The script never gave tile 6's level a colour: both have the one of the text above.
    const Element from = Find(at, kTiles[i].label), to = Find(at, kTiles[i].level);
    if (from.row != nullptr && to.row != nullptr) std::memcpy(to.row + kColour, from.row + kColour, 3 * sizeof(float));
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
  const bool up = (f.boxes.live & 1u << kStats) != 0;
  bool ours = false;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    ours = g_owner == buttons && (g_page.Taken() || g_linksOff);
  }
  if (up || ours) {
    at = g_platform.canvas(At<void*>(buttons, kSpace), kPageActor);
    if (at.system == nullptr) {
      std::lock_guard<std::mutex> lock(g_mutex);
      if (g_owner == buttons) g_page = {}, g_linksOff = false;  // the links went with the canvas
      if (up) Say(3, "volume: off: the tablet's player page has no canvas");
      return;
    }
  }
  const std::uint64_t player = at.system != nullptr ? KeyOf(TextOf(at, kTitle)) : 0;
  const std::uint64_t now = g_platform.now();
  Todo todo;
  int percent = kStock;
  bool nameless = false, taken = false, linksOff = false;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_owner != buttons) {
      if (!up) return;
      g_owner = buttons;
      g_page = {};
      g_linksOff = false;
    }
    percent = g_levels.Of(player);
    ours = g_page.Pressable() != 0;
    todo = g_page.Step(f.boxes, player, percent, now);
    if (!up || player != 0) g_nameless = 0;
    else if (g_nameless == 0) g_nameless = now;
    taken = g_page.Taken();
    linksOff = g_linksOff;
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
  if (!taken && linksOff && SetLinks(at, true) >= 0) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_linksOff = false;
  }
  if (taken) {
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      g_linksOff = true;
    }
    const int off = SetLinks(at, false);  // at every frame: the script may make new ones
    if (off > 0) {
      char line[96];
      std::snprintf(line, sizeof(line), "volume: %d of the page's own links to the two tiles are off", off);
      Say(7, line);
    }
    if (up && ours && !todo.draw && Hidden(at)) {
      Say(8, "volume: the tiles were hidden: shown again");
      todo.draw = true;
    }
  }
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
  g_linksOff = false;
  g_on = false;
  g_said = 0;
  g_levels = {};
  g_page = {};
  g_owner = nullptr;
  g_nameless = 0;
  g_platform = {};
}

}  // namespace evr_volume
