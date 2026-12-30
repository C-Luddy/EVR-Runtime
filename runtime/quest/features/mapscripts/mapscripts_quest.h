// A map's own scripts on Quest (README.md, docs/MAP-SCRIPTS.md): data that is checked first and then run by EchoConstruct's
// script host (third_party/echoconstruct). No machine code comes from the map: for such a script the game gets this
// runtime as the script's library, and setup_bindings leads to the host.
#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace evr::quest::mapscripts {

/// Whether the program in `file` may run. `memoryLeft`: what the pack's scripts may still use together; goes down by this one's.
bool Check(const std::string& file, std::uint64_t* memoryLeft, std::string* why);
inline constexpr std::uint64_t kPackMemory = 32u << 20;

/// The programs of the packs in use, "<16 hex>" -> file. Before the game loads its first script.
void Use(std::map<std::string, std::string> programs);

/// The library for "lib<16 hex>.so" when a pack in use has a program for it, with one more reference, as dlopen gives it. Null: it
/// has none, or it is no longer the one that was checked (*refused, logged): the game must not get another script then.
void* Open(const std::string& library, bool* refused);

}  // namespace evr::quest::mapscripts
