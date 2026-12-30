// tablet/volume_panel.h: VOLUME - and VOLUME + on the tablet's page of another player, one code for PC and Quest: the
// game's button system (CR15ButtonInteractCS) and its canvas calls are laid out alike on both. The rules: volume.h.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace evr_volume {

struct Canvas {
  void* system = nullptr;  // CCanvasUICS
  std::uint32_t handle = 0;
};

/// The game's functions, and the files, of one platform.
struct Platform {
  void (*update)(void* buttons) = nullptr;                                         // CR15ButtonInteractCS::Update
  void (*enable)(void* buttons, std::uint32_t handle, std::uint32_t why) = nullptr;
  void (*disable)(void* buttons, std::uint32_t handle, std::uint32_t why) = nullptr;
  Canvas (*canvas)(void* space, std::uint64_t actor) = nullptr;
  // An element of the canvas by name: the CUICanvasInstance it is in and its number there. Null: none.
  const void* (*element)(const Canvas& at, std::uint64_t name, std::uint32_t* number) = nullptr;
  void (*show)(const Canvas& at, std::uint64_t element, bool on) = nullptr;
  void (*text)(const Canvas& at, std::uint64_t element, const char* text) = nullptr;
  void (*picture)(const Canvas& at, std::uint64_t element, std::uint64_t sprite) = nullptr;
  std::uint64_t (*now)() = nullptr;                                                // ms
  const char* (*userName)(void* netGame, std::uint32_t user) = nullptr;            // null: no such player
  bool (*otherMod)() = nullptr;  // another mod has its own volume on this page: ours stays away
  std::string (*read)() = nullptr;
  void (*save)(const std::string& text) = nullptr;  // any thread, does not wait
  void (*log)(const char* line) = nullptr;
};
extern Platform g_platform;

/// Everything of `g_platform` is there and hooked: reads the levels and starts. `voices`: the voice hooks are in
/// (voice/receiver.h); without them a level would do nothing, so the tiles stay away.
bool Start(bool voices);

/// Hooks. Any thread.
void OnUpdate(void* buttons);                                                      // calls the game's
void OnEvent(std::uint64_t space, std::uint64_t event);                            // evr/events.h
/// Serves the level's button table with option 7's box in its place (evr/resources.h).
bool ServeTable(const void* original, std::uint64_t size, const void** out, std::uint64_t* outSize, void* user);
inline constexpr std::uint64_t kTableLevel = 0x3f9915d3001dc28eULL;

/// For the voice hooks: the level of `user` in the voice system `voip`.
int PercentOf(void* voip, std::uint32_t user);

void ResetForTest();

}  // namespace evr_volume
