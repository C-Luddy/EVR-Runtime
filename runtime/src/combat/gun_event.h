// combat/gun_event.h: the vent and overheat events this player's own gun sends (pure logic).
//
// A gun does not vent when its button is pressed. Its script tells everyone (nevt_to_all_vent_pressed) and vents when
// its own copy of that event comes back. The game's handler for such copies (0x14015d810) looks the gun up by its
// 16-bit network handle (0x140ca5ba0). When that finds nothing the event names no actor, the gun's script leaves it
// out, and the vent is seen by the server alone: the gun stays hot and the player can press again and again.
#pragma once

#include <cstdint>
#include <cstring>

#include "evr/events.h"

namespace evr_gun_event {

constexpr std::uint64_t kVentPressed = 0x7a891445f2ac8220ull;  // nevt_to_all_vent_pressed
constexpr std::uint64_t kOverheated = 0x8ab42b1c7e918494ull;   // nevt_to_all_overheated
constexpr std::size_t kPeerOffset = 0x24;                      // who sent it: the handler writes -2 for this machine
constexpr std::int32_t kSelf = -2;
constexpr std::uint64_t kIdentMask = 0x0000FFFFFFFFFFFFull;    // the handler clears the word's top byte; scripts skip it

enum class Verdict {
  NotOurs,   // another event, or another player's
  Fine,      // it names this player's gun
  OtherGun,  // it names another gun (one just put back): left alone
  Repaired,  // it named nothing: now it names this player's gun
  NoGun,     // it named nothing, and this player's gun is not known
};

/// `event` is an SComponentEvent (event_layout); space / ident: this player's gun, ~0 while not known.
inline Verdict Judge(void* event, std::uint64_t gunSpace, std::uint64_t gunIdent) {
  namespace at = evr::event_layout;
  auto* bytes = static_cast<std::uint8_t*>(event);
  std::uint64_t symbol, space, ident;
  std::int32_t peer;
  std::memcpy(&symbol, bytes + at::kSymbolOffset, 8);
  std::memcpy(&peer, bytes + kPeerOffset, 4);
  if ((symbol != kVentPressed && symbol != kOverheated) || peer != kSelf) return Verdict::NotOurs;
  std::memcpy(&space, bytes + at::kSpaceIdOffset, 8);
  std::memcpy(&ident, bytes + at::kSenderOffset, 8);
  const bool known = gunSpace != ~0ull && (gunIdent & 0xFFFF) != at::kNoSender;
  if (space != ~0ull && (ident & 0xFFFF) != at::kNoSender)
    return known && space == gunSpace && (ident & kIdentMask) == (gunIdent & kIdentMask) ? Verdict::Fine : Verdict::OtherGun;
  if (!known) return Verdict::NoGun;
  gunIdent &= kIdentMask;
  std::memcpy(bytes + at::kSpaceIdOffset, &gunSpace, 8);
  std::memcpy(bytes + at::kSenderOffset, &gunIdent, 8);
  return Verdict::Repaired;
}

inline const char* Name(Verdict v) {
  switch (v) {
    case Verdict::Fine: return "names our gun";
    case Verdict::OtherGun: return "names another gun";
    case Verdict::Repaired: return "named no gun: ours put in";
    case Verdict::NoGun: return "names no gun, and ours is not known";
    default: return "not ours";
  }
}

}  // namespace evr_gun_event
