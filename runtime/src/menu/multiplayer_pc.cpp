// "Begin multiplayer" once at a time (PC). See multiplayer.h.
#include "menu/multiplayer.h"

namespace evr_multiplayer {
namespace {

// CR15Game::BeginMultiplayer as the menu's script node calls it (R15NetBeginMultiplayerNode, 0x140f53380). The nodes that
// restart a session end the running one first and do not come through here (0x1400fe0a0, 0x1400fe0e0, 0x1400fe180).
using BeginFn = void (*)(std::uintptr_t game);
BeginFn g_begin = nullptr;
bool g_hooked = false;

void BeginHook(std::uintptr_t game) {
  if (RunningIn(game)) {
    evr::Log(evr::LogLevel::Info, "[EVR.MENU] multiplayer already runs: the menu's second start ignored");
    return;
  }
  g_begin(game);
}

}  // namespace

void Install() {
  g_hooked = evr::HookVA(kBeginVA, kBeginPrologue, reinterpret_cast<void*>(&BeginHook),
                         reinterpret_cast<void**>(&g_begin), "begin multiplayer");
}

bool Hooked() { return g_hooked; }

}  // namespace evr_multiplayer
