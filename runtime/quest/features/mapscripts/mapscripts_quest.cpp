#include "features/mapscripts/mapscripts_quest.h"

#include <dlfcn.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

#include "log/log.h"
#include "script-check/client_script.h"
#include "script-host/host.hpp"

namespace evr::quest::mapscripts {
namespace {

constexpr std::size_t kLargestProgram = 2u << 20;
constexpr std::uint64_t kScriptMemory = 4u << 20;
constexpr std::uint32_t kQuest = 1;  // client_script_limits::platform

struct CloseProgram {
    void operator()(const client_script_program* p) const { client_script_close(p); }
};
using Checked = std::unique_ptr<const client_script_program, CloseProgram>;

std::mutex g_mutex;
std::map<std::string, std::string> g_programs;  // under g_mutex, as the next
std::set<std::string> g_offered;

std::vector<std::uint8_t> ReadProgram(const std::string& path) {
    std::vector<std::uint8_t> bytes(kLargestProgram + 1);
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) return {};
    bytes.resize(std::fread(bytes.data(), 1, bytes.size(), f));
    std::fclose(f);
    return bytes;
}

Checked OpenProgram(const std::string& file, std::uint64_t memoryLeft, std::string* why) {
    const std::vector<std::uint8_t> bytes = ReadProgram(file);
    if (bytes.empty() || bytes.size() > kLargestProgram) return *why = "it cannot be read or is too large", nullptr;
    client_script_limits limits{};
    limits.platform = kQuest;
    limits.script_memory_max = kScriptMemory;
    limits.map_memory_left = memoryLeft;
    char refusal[512] = {};
    Checked program(client_script_open(bytes.data(), bytes.size(), &limits, refusal, sizeof refusal));
    if (!program) *why = refusal;
    return program;
}

/// This library, with one more reference: the game closes what it opened.
void* OwnLibrary() {
    Dl_info own = {};
    if (dladdr(reinterpret_cast<const void*>(&OwnLibrary), &own) == 0) return nullptr;
    return dlopen(own.dli_fname, RTLD_NOW | RTLD_NOLOAD);
}

/// Hands the program to the host, once.
bool Offer(const std::string& script, const std::string& file, std::string* why) {
    if (g_offered.count(script) != 0) return true;
    const Checked checked = OpenProgram(file, kPackMemory, why);
    if (!checked) return false;
    std::unique_ptr<script_host::Program> program = script_host::build_program(*checked, *why);
    if (!program) return false;
    if (!script_host::offer(std::strtoull(script.c_str(), nullptr, 16), std::move(program))) return *why = "too many scripts", false;
    g_offered.insert(script);
    return true;
}

}  // namespace

bool Check(const std::string& file, std::uint64_t* memoryLeft, std::string* why) {
    const Checked program = OpenProgram(file, *memoryLeft, why);
    if (!program || !script_host::build_program(*program, *why)) return false;
    *memoryLeft -= program->memory;
    return true;
}

void Use(std::map<std::string, std::string> programs) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_programs = std::move(programs);
}

void* Open(const std::string& library, bool* refused) {
    *refused = false;
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto it = g_programs.find(library.substr(3, 16));  // "lib<16 hex>.so"
    if (it == g_programs.end()) return nullptr;
    std::string why = "this runtime cannot name its own library";
    void* own = Offer(it->first, it->second, &why) ? OwnLibrary() : nullptr;
    *refused = own == nullptr;
    if (own == nullptr) log::Log("scripts: the map's script %s is refused: %s", it->first.c_str(), why.c_str());
    return own;
}

}  // namespace evr::quest::mapscripts

/// What the game looks up in each script's library and calls with its table for that script.
extern "C" __attribute__((visibility("default"), used)) void setup_bindings(script_host::Bindings* table) {
    script_host::setup(table);
}
