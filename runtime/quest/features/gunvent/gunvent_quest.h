// This player's gun hears its own vent and overheat events (runtime/src/combat/gun_event.h, the rule PC uses).
// README.md. Always on: it touches no other event.
#pragma once

#include <cstddef>
#include <cstdint>

namespace evr::quest::gunvent {

/// Hooks libr15's one call to SetWeaponActor and registers the event gate. False: the game's code differs.
bool Install(void* libr15, std::uint64_t bias);

// CR15NetPlayerEquipmentCS, as SetWeaponActor and GetWeaponActor read it (libr15.so, READ 2026-12-26); PC's is the same.
inline constexpr std::size_t kHandles = 0xc8, kRecords = 0xf8, kRecordSize = 0x58;
inline constexpr std::size_t kIsLocal = 0x10, kWeaponSpace = 0x38, kWeaponActor = 0x40;  // in a record

using SetFn = void (*)(void* system, std::uint64_t handle, std::uint64_t space, std::uint64_t actor);
void SetForTest(SetFn game);
void SetWeaponActor(void* system, std::uint64_t handle, std::uint64_t space, std::uint64_t actor);  // the hook's body
bool OnEvent(std::uint64_t space, std::uint64_t event);                                             // the gate: always true

}  // namespace evr::quest::gunvent
