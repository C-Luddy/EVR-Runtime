#include "features/gunvent/gunvent_quest.h"

#include <dlfcn.h>
#include <sys/uio.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <mutex>

#include "combat/gun_event.h"
#include "hook/import_hook.h"
#include "log/log.h"

namespace evr::quest::gunvent {
namespace {

using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using ull = unsigned long long;
using evr_gun_event::Verdict;

constexpr const char* kSetName = "_ZN10NRadEngine8NRadGame24CR15NetPlayerEquipmentCS14SetWeaponActorENS_18SCompactPoolHandleENS_10SActorGUIDE";
constexpr u64 kSetVaddr = 0x217d0b4;
constexpr u32 kSetCode[2] = {0xf9406408, 0x92403c29};  // ldr x8, [x0, #0xc8]; and x9, x1, #0xffff

SetFn g_set = nullptr;
std::atomic<int> g_logLeft{200};

// The equipment whose gun was set, the latest first, each once. Which one is this player's is asked at the event: the game
// may say so only after the gun is set.
struct Holder {
    u64 system = 0;
    u32 handle = 0;
    bool operator==(const Holder& o) const { return system == o.system && handle == o.handle; }
};
constexpr int kHolders = 32;
Holder g_holders[kHolders];
std::mutex g_mutex;

// Guarded: a system may be gone with its level.
template <class T>
bool Read(u64 at, T* out) {
    at &= ~0ULL >> 8;  // Android marks heap addresses in the top byte
    if (at < 0x1000) return false;
    iovec l{out, sizeof(T)}, r{reinterpret_cast<void*>(at), sizeof(T)};
    return process_vm_readv(getpid(), &l, 1, &r, 1, 0) == static_cast<ssize_t>(sizeof(T));
}

struct Gun {
    u64 space = ~0ull, actor = ~0ull;
};

bool LocalGun(const Holder& h, Gun* gun) {
    u64 table = 0, records = 0;
    u16 entry[2] = {};  // the record's place, the handle's generation
    u32 local = 0;
    if (h.system == 0 || !Read(h.system + kHandles, &table) || !Read(h.system + kRecords, &records) ||
        !Read(table + (h.handle & 0xFFFF) * 4, &entry) || entry[1] != h.handle >> 16)
        return false;
    const u64 record = records + entry[0] * kRecordSize;
    Gun found;
    if (!Read(record + kIsLocal, &local) || local == 0 || !Read(record + kWeaponSpace, &found.space) ||
        !Read(record + kWeaponActor, &found.actor))
        return false;
    *gun = found;
    return true;
}

Gun OurGun() {
    Holder all[kHolders];
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        std::copy(g_holders, g_holders + kHolders, all);
    }
    Gun gun;
    for (const Holder& h : all)
        if (LocalGun(h, &gun)) break;
    return gun;
}

}  // namespace

void SetForTest(SetFn game) {
    g_set = game;
    for (Holder& h : g_holders) h = {};
}

void SetWeaponActor(void* system, u64 handle, u64 space, u64 actor) {
    g_set(system, handle, space, actor);
    const Holder now{reinterpret_cast<u64>(system), static_cast<u32>(handle)};
    std::lock_guard<std::mutex> lock(g_mutex);
    Holder* const last = g_holders + kHolders - 1;
    Holder* const was = std::find(g_holders, last, now);  // `last` when new: the oldest goes
    std::copy_backward(g_holders, was, was + 1);
    g_holders[0] = now;
}

bool OnEvent(u64, u64 event) {
    auto* words = reinterpret_cast<u64*>(event);
    if (words[0] != evr_gun_event::kVentPressed && words[0] != evr_gun_event::kOverheated) return true;
    const u64 symbol = words[0], space = words[1], actor = words[2];
    const Gun gun = OurGun();
    const Verdict v = evr_gun_event::Judge(words, gun.space, gun.actor);
    if (v != Verdict::NotOurs && g_logLeft.load() > 0 && g_logLeft.fetch_sub(1) > 0)
        log::Log("gunvent: %s %s (event: space %016llx, actor %016llx; gun: space %016llx, actor %016llx)",
                 symbol == evr_gun_event::kVentPressed ? "vent" : "overheat", evr_gun_event::Name(v), static_cast<ull>(space),
                 static_cast<ull>(actor), static_cast<ull>(gun.space), static_cast<ull>(gun.actor));
    return true;
}

bool Install(void* lib, u64 bias) {
    void* at = lib != nullptr ? dlsym(lib, kSetName) : nullptr;
    const u32* code = static_cast<const u32*>(at);
    if (at == nullptr || reinterpret_cast<u64>(at) != bias + kSetVaddr || code[0] != kSetCode[0] || code[1] != kSetCode[1]) {
        log::Log("gunvent: off: the game's code differs");
        return false;
    }
    g_set = reinterpret_cast<SetFn>(at);  // until the hook has its own
    void* before = nullptr;
    const hook::Result r = hook::HookImport("libr15.so", kSetName, reinterpret_cast<void*>(&SetWeaponActor), &before);
    if (!r.ok) {
        log::Log("gunvent: off: %s", r.reason.c_str());
        return false;
    }
    g_set = reinterpret_cast<SetFn>(before);
    evr::GateComponentEvents(&OnEvent);
    log::Log("gunvent: on");
    return true;
}

}  // namespace evr::quest::gunvent
