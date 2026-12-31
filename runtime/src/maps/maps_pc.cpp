// maps/maps_pc.cpp: loads EvrMapLoader.dll from the runtime's own release folder and starts it (maps/maps.h).
#include "maps/maps.h"

#include <windows.h>

#include <string>

#include "evr/core.h"
#include "maps/evr_map_loader_abi.h"
#include "maps/lobby_ask.h"

namespace evr_maps {
namespace {

std::string g_version;

std::wstring ModuleDir(HMODULE module) {
  wchar_t path[MAX_PATH];
  const DWORD n = GetModuleFileNameW(module, path, MAX_PATH);
  if (n == 0 || n >= MAX_PATH) return L"";
  std::wstring dir(path, n);
  const std::size_t slash = dir.find_last_of(L'\\');
  return slash == std::wstring::npos ? L"" : dir.substr(0, slash);
}

HMODULE SelfModule() {
  HMODULE self = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&SelfModule), &self);
  return self;
}

std::string Narrow(const std::wstring& w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<std::size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
  return out;
}

void LoaderLog(int level, const char* line) {
  OnLoaderLine(line);
  evr::Log(level >= 2 ? evr::LogLevel::Warning : evr::LogLevel::Info, "[EVR.MAPS] %s", line ? line : "");
}

int AllowLevel(std::uint64_t level) { return AllowReplacement(level) ? 1 : 0; }

}  // namespace

bool Start(bool server) {
  const std::wstring release = ModuleDir(SelfModule());  // plugins\versions\<ver>
  const std::wstring exe = ModuleDir(nullptr);            // bin\win10
  if (release.empty() || exe.empty()) return false;
  const std::wstring dll = release + L"\\EvrMapLoader.dll";
  if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) {
    evr::Log(evr::LogLevel::Info, "[EVR.MAPS] no EvrMapLoader.dll in this release: stock levels only");
    return false;
  }
  HMODULE loader = LoadLibraryExW(dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (loader == nullptr) {
    evr::Log(evr::LogLevel::Warning, "[EVR.MAPS] EvrMapLoader.dll did not load (Windows error %lu): stock levels only",
             GetLastError());
    return false;
  }
  const auto start = reinterpret_cast<EvrMapLoaderStartFn>(GetProcAddress(loader, "EvrMapLoaderStart"));
  const auto version = reinterpret_cast<EvrMapLoaderVersionFn>(GetProcAddress(loader, "EvrMapLoaderVersion"));
  if (start == nullptr) {
    evr::Log(evr::LogLevel::Warning, "[EVR.MAPS] EvrMapLoader.dll has no EvrMapLoaderStart: stock levels only");
    return false;
  }
  const std::wstring root = exe + L"\\plugins\\echomaps";
  CreateDirectoryW(root.c_str(), nullptr);
  CreateDirectoryW((root + L"\\maps").c_str(), nullptr);
  EvrMapLoaderHost host{};
  host.size = sizeof host;
  host.abi = EVR_MAP_LOADER_ABI;
  host.image_base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
  host.root = root.c_str();
  host.testmap = 0;
  host.log = LoaderLog;
  host.allow = server ? nullptr : AllowLevel;
  const std::string v = version != nullptr && version() != nullptr ? version() : "?";
  evr::Log(evr::LogLevel::Info, "[EVR.MAPS] EvrMapLoader %s starting, maps in %s", v.c_str(),
           Narrow(root + L"\\maps").c_str());
  // The loader stays loaded for the whole process: its hooks never outlive its code.
  if (start(&host) != 1) {
    evr::Log(evr::LogLevel::Warning, "[EVR.MAPS] the map loader did not start (its lines above say why): stock levels");
    return false;
  }
  g_version = v;
  return true;
}

std::string LoaderVersion() { return g_version; }

}  // namespace evr_maps
