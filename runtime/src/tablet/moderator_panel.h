// tablet/moderator_panel.h: the MOD tab on the tablet, one code for PC and Quest. The rules: moderator.h, the look:
// moderator_page.h. The game's functions are VOLUME's (volume_panel.h), whose hook also calls OnUpdate.
#pragma once

#include <cstdint>
#include <string>

#include "tablet/moderator.h"

namespace evr_moderator {

struct Platform {
  void (*alpha)(void* canvas, float value) = nullptr;  // CUICanvasInstance::SetCanvasAlpha
  void (*send)(const Call& call) = nullptr;            // calls Atlas on a thread of its own, then OnReply
  std::int64_t (*utc)() = nullptr;
  std::string (*read)() = nullptr;                     // what `save` was given last, "" at first
  void (*save)(const std::string& text) = nullptr;     // any thread, does not wait
  void (*log)(const char* line) = nullptr;
};
extern Platform g_platform;

/// Everything of `g_platform`, and of VOLUME's, is there and hooked.
bool Start();

/// Hooks. Any thread.
void OnUpdate(void* buttons);                            // each CR15ButtonInteractCS::Update, before the game's
void OnEvent(std::uint64_t space, std::uint64_t event);  // evr/events.h
void OnReply(std::uint32_t number, const Reply& reply);
/// Serves the tablet's root page and the level's button table with our parts (evr/resources.h).
bool ServePage(const void* original, std::uint64_t size, const void** out, std::uint64_t* outSize, void* user);
bool ServeTable(const void* original, std::uint64_t size, const void** out, std::uint64_t* outSize, void* user);

void ResetForTest();

}  // namespace evr_moderator
