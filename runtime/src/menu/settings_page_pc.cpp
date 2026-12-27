// menu/settings_page_pc.cpp: see settings_page.h. The PC twin of runtime/quest/features/settingspage.
//
// The game's settings component (CR15UISettingsCS) reads its pages from a JSON object, keeps them, and gives every menu a copy.
// We hand it that object with our page added, put the player's picks into each copy, and hear about every press. The game's menu
// runs on worker threads too: nothing here is held over a call into the game.
#include "menu/settings_page.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "evr/core.h"
#include "evr/seh.h"
#include "menu/evr_settings.h"

namespace evr_settings_page {
namespace {

namespace S = evr::settings;
using evr::Log;
using evr::LogLevel;

std::mutex g_mutex;  // g_picks
S::Picks g_picks;
std::mutex g_fileMutex;  // one writer at a time; taken before g_mutex
std::atomic<bool> g_mapsOff{false}, g_ready{false};

std::string File() { return evr::PluginsDir() + "\\" + S::kFile; }

std::string ReadText(const std::string& path) {
  std::string text;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    char buf[4096];
    std::size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    std::fclose(f);
  }
  return text;
}

void Save() {
  std::lock_guard<std::mutex> file(g_fileMutex);
  S::Picks picks;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    picks = g_picks;
  }
  const std::string path = File(), tmp = path + ".tmp", text = S::WritePicks(picks, ReadText(path));
  bool ok = false;
  if (FILE* f = std::fopen(tmp.c_str(), "wb")) {
    ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = std::fclose(f) == 0 && ok && MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
  }
  if (!ok) Log(LogLevel::Warning, "[EVR.MENU] settings page: %s could not be written", S::kFile);
}

// ---- the game (CJson: party/party_pc.cpp uses the same functions) ----

using LoadFn = std::uint64_t (*)(void* self, void* data, void* json);
using UpdateFn = std::uint64_t (*)(void* self, std::uint64_t handle, void* json);
using EmitFn = std::uint64_t (*)(void* self, std::uint64_t handle, std::uint64_t page, std::uint64_t row);
LoadFn g_load = nullptr;
UpdateFn g_update = nullptr;
EmitFn g_emit = nullptr;

// CR15UISettingsCS::LoadSettingsFromJson, UpdateFromJson, EmitOnUISettingsChanged
constexpr std::uint64_t kLoadVA = 0x140A76A40, kUpdateVA = 0x140A7A490, kEmitVA = 0x140A75190;
constexpr std::uint8_t kLoadBytes[] = {0x4C, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55};
constexpr std::uint8_t kUpdateBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x54};
constexpr std::uint8_t kEmitBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x41, 0x56, 0x41, 0x57};

struct {
  std::uint32_t (*load)(void*, const char*, std::int64_t) = nullptr;  // 0: ok
  void (*clear)(void*) = nullptr;
  void (*serialize)(void*, void*, std::uint64_t, const char*) = nullptr;
  void (*blockReset)(void*) = nullptr;
  void (*blockDestroy)(void*) = nullptr;
} g_json;

template <class F, std::size_t N>
bool Get(std::uint64_t va, const std::uint8_t (&bytes)[N], F* out) {
  void* p = evr::ResolveVA(va);
  if (p == nullptr || !evr::CheckBytes(p, bytes, N)) return false;
  *out = reinterpret_cast<F>(p);
  return true;
}

bool ResolveJson() {
  constexpr std::uint8_t load[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x56, 0x57};
  constexpr std::uint8_t clear[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9};
  constexpr std::uint8_t serialize[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10};
  constexpr std::uint8_t reset[] = {0x83, 0x61, 0x1C, 0xFE, 0x33, 0xC0, 0x48, 0x89, 0x01};
  constexpr std::uint8_t destroy[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x83, 0x79, 0x08, 0x00};
  return Get(0x1405F0BD0, load, &g_json.load) && Get(0x1405ECE60, clear, &g_json.clear) && Get(0x1405F1DC0, serialize, &g_json.serialize) &&
         Get(0x1400D4E50, reset, &g_json.blockReset) && Get(0x1400D2760, destroy, &g_json.blockDestroy);
}

std::string TextOf(void* json) {
  alignas(16) std::uint8_t block[0x40] = {};
  g_json.serialize(json, block, 0, "");
  const char* text;
  std::uint64_t length;
  std::uint32_t flags;
  std::memcpy(&text, block, 8);
  std::memcpy(&length, block + 0x30, 8);
  std::memcpy(&flags, block + 0x1C, 4);
  std::string out(text != nullptr ? text : "", text != nullptr ? static_cast<std::size_t>(length) : 0);
  if ((flags & 6U) != 0) g_json.blockReset(block);
  g_json.blockDestroy(block);
  while (!out.empty() && out.back() == '\0') out.pop_back();
  return out;
}

// ---- the page ----

std::vector<S::Row> RowsNow() {
  S::Can can;
  can.maps = can.mapsLive = true;
  std::lock_guard<std::mutex> lock(g_mutex);
  return S::Rows(g_picks, can);
}

/// The settings file `json` with our page; "" when it is not the menu's.
std::string WithPage(void* json) {
  nlohmann::json j = nlohmann::json::parse(TextOf(json), nullptr, false);
  if (!j.is_object() || !j.contains("pages") || !j["pages"].is_array()) return {};
  std::vector<std::string> names;
  for (const auto& page : j["pages"])
    names.push_back(page.is_object() && page.contains("name") && page["name"].is_string() ? page["name"].get<std::string>() : std::string());
  if (!S::IsMenu(names)) return {};
  for (auto& page : S::Pages(RowsNow())) j["pages"].push_back(std::move(page));
  return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::uint64_t LoadHook(void* self, void* data, void* json) {
  std::string text;
  try {
    text = WithPage(json);
  } catch (const std::exception&) {
    text.clear();
  }
  if (text.empty()) return g_load(self, data, json);
  alignas(16) std::uint8_t ours[0x40] = {};  // a CJson: the object and its cache
  if (g_json.load(ours, text.data(), static_cast<std::int64_t>(text.size())) != 0) {
    Log(LogLevel::Warning, "[EVR.MENU] settings page: the game could not read it: its own pages only");
    g_json.clear(ours);
    return g_load(self, data, json);
  }
  const std::uint64_t r = g_load(self, data, ours);
  g_json.clear(ours);
  for (const S::Row& row : RowsNow())
    Log(LogLevel::Info, "[EVR.MENU] settings page added: %s = %s", row.name, row.values[static_cast<std::size_t>(row.shown)].c_str());
  return r;
}

/// Our row inside one menu's copy of the pages: where its value is (the index of the text shown).
struct Found {
  std::uint64_t page = 0, row = 0;
  std::uint64_t* value = nullptr;
};

template <class T>
T At(std::uint64_t address) {
  T v;
  std::memcpy(&v, reinterpret_cast<const void*>(address), sizeof v);
  return v;
}

/// Laid out as FindElementByName (0x140a75530) walks it; an element has its path at +8 and, a text list, its index at +0xd8.
bool Find(void* self, std::uint64_t handle, const char* path, Found* out) {
  bool found = false;
  EVR_TRY {
    const auto at = reinterpret_cast<std::uint64_t>(self);
    const std::uint64_t slot = At<std::uint16_t>(At<std::uint64_t>(at + 0xD0) + (handle & 0xFFFF) * 4);
    const std::uint64_t menu = At<std::uint64_t>(at + 0x100) + slot * 0x78;
    const std::uint64_t pages = At<std::uint64_t>(menu + 0x18), count = At<std::uint64_t>(menu + 0x48);
    for (std::uint64_t p = 0; !found && p < count && count <= 64; ++p) {
      const std::uint64_t rows = At<std::uint64_t>(pages + p * 0x80), n = At<std::uint64_t>(pages + p * 0x80 + 0x30);
      for (std::uint64_t i = 0; !found && i < n && n <= 64; ++i) {
        const std::uint64_t element = At<std::uint64_t>(rows + i * 8);
        if (std::strncmp(reinterpret_cast<const char*>(element + 8), path, S::kMaxText + 1) != 0) continue;
        *out = {p, i, reinterpret_cast<std::uint64_t*>(element + 0xD8)};
        found = *out->value < 64;
      }
    }
  }
  EVR_EXCEPT(EXCEPTION_EXECUTE_HANDLER) { return false; }
  return found;
}

/// The game's copy has the values from when the pages were read.
void ShowPicks(void* self, std::uint64_t handle) {
  for (const S::Row& row : RowsNow()) {
    Found f;
    if (Find(self, handle, row.path, &f)) *f.value = static_cast<std::uint64_t>(row.shown);
  }
}

void Changed(void* self, std::uint64_t handle, std::uint64_t page, std::uint64_t index) {
  for (const S::Row& row : RowsNow()) {
    Found f;
    if (!Find(self, handle, row.path, &f) || f.page != page || f.row != index) continue;
    const std::uint64_t value = *f.value;
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      if (value == static_cast<std::uint64_t>(row.shown) || !S::Pick(row, value, &g_picks)) return;
      g_mapsOff = g_picks.disableMaps;
    }
    Log(LogLevel::Info, "[EVR.MENU] settings page: %s = %s", row.name, row.values[value].c_str());
    return Save();
  }
}

template <class F>
void Safely(F&& f) {  // out of memory in here must not end the game
  try {
    f();
  } catch (const std::exception&) {
  }
}

std::uint64_t UpdateHook(void* self, std::uint64_t handle, void* json) {
  Safely([&] { ShowPicks(self, handle); });
  return g_update(self, handle, json);
}

std::uint64_t EmitHook(void* self, std::uint64_t handle, std::uint64_t page, std::uint64_t row) {
  const bool reset = page == ~std::uint64_t{0};  // "reset" puts the page's first values back; ours stay what the player picked
  if (reset) Safely([&] { ShowPicks(self, handle); });
  const std::uint64_t r = g_emit(self, handle, page, row);
  if (!reset) Safely([&] { Changed(self, handle, page, row); });
  return r;
}

}  // namespace

void Prepare() {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_picks = S::ParsePicks(ReadText(File()));
  g_mapsOff = g_picks.disableMaps;
  g_ready = true;
  if (g_picks.disableMaps) Log(LogLevel::Info, "[EVR.MENU] Disable CDN Maps is on: the CDN's maps are not loaded");
}

void Install(bool maps) {
  if (!maps) return;
  // The page last: without the other two it would show a wrong value or do nothing.
  if (!ResolveJson() ||
      !evr::HookVA(kEmitVA, kEmitBytes, reinterpret_cast<void*>(&EmitHook), reinterpret_cast<void**>(&g_emit), "settings change") ||
      !evr::HookVA(kUpdateVA, kUpdateBytes, reinterpret_cast<void*>(&UpdateHook), reinterpret_cast<void**>(&g_update), "settings values") ||
      !evr::HookVA(kLoadVA, kLoadBytes, reinterpret_cast<void*>(&LoadHook), reinterpret_cast<void**>(&g_load), "settings pages"))
    Log(LogLevel::Warning, "[EVR.MENU] no settings page: this is not the known game build");
}

bool MapsOff() { return g_mapsOff.load(std::memory_order_relaxed); }

void MapsListed(const std::vector<std::string>& names) {
  if (!g_ready.load()) return;
  std::string fresh;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    const S::Picks before = g_picks;
    fresh = S::MapsListed(names, &g_picks);
    if (g_picks == before) return;
  }
  // g_mapsOff stays for this run: the new map is only there from the next start on.
  if (!fresh.empty()) Log(LogLevel::Info, "[EVR.MENU] Disable CDN Maps is off again from the next start: %s is new", fresh.c_str());
  Save();
}

}  // namespace evr_settings_page
