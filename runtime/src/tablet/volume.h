// tablet/volume.h: how loud each other player is, for this player only. Pure logic, PC and Quest.
//
// The tablet's page of another player (LOBBY or PARTY, then the player) has eight option tiles. The game never uses the
// last two of the bottom row (6 and 7): they become VOLUME - and VOLUME +. Your own page is told by option 3 (GHOST
// ALL), which only it has.
#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace evr_volume {

inline constexpr int kStock = 100, kMost = 200, kStep = 10;
inline constexpr std::size_t kMaxPlayers = 1000;

/// A player's name as a number, whatever its capitals: the file holds no names. 0: no name.
constexpr std::uint64_t KeyOf(std::string_view name) {
  while (!name.empty() && name.front() == ' ') name.remove_prefix(1);
  while (!name.empty() && name.back() == ' ') name.remove_suffix(1);
  if (name.empty()) return 0;
  std::uint64_t h = 0xcbf29ce484222325ULL;
  for (char c : name) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    h = (h ^ static_cast<unsigned char>(c)) * 0x100000001b3ULL;
  }
  return h == 0 ? 1 : h;
}

/// The levels that are not 100%, the last changed one last.
class Levels {
 public:
  int Of(std::uint64_t player) const {
    for (const One& one : all_)
      if (one.player == player) return one.percent;
    return kStock;
  }
  /// One step up or down. The new level.
  int Step(std::uint64_t player, bool up) {
    const int now = std::clamp(Of(player) + (up ? kStep : -kStep), 0, kMost);
    Set(player, now);
    return now;
  }
  void Set(std::uint64_t player, int percent) {
    if (player == 0) return;
    all_.erase(std::remove_if(all_.begin(), all_.end(), [&](const One& one) { return one.player == player; }), all_.end());
    if (percent == kStock) return;
    if (all_.size() >= kMaxPlayers) all_.erase(all_.begin());
    all_.push_back({player, percent});
  }
  std::size_t size() const { return all_.size(); }

  /// A line for each player: its number and the level. Anything else in the file is left out.
  std::string Text() const {
    std::string out;
    for (const One& one : all_) {
      char line[32];
      std::snprintf(line, sizeof(line), "%016llx %d\n", static_cast<unsigned long long>(one.player), one.percent);
      out += line;
    }
    return out;
  }
  void Read(std::string_view text) {
    all_.clear();
    while (!text.empty()) {
      const std::size_t end = std::min(text.find('\n'), text.size());
      const std::string_view line = text.substr(0, end);
      text.remove_prefix(std::min(end + 1, text.size()));
      One one{};
      const char* const last = line.data() + line.size();
      const auto id = std::from_chars(line.data(), last, one.player, 16);
      if (id.ec != std::errc() || id.ptr != line.data() + 16 || id.ptr == last || *id.ptr != ' ') continue;
      const auto level = std::from_chars(id.ptr + 1, last, one.percent);
      if (level.ec != std::errc() || (level.ptr != last && *level.ptr != '\r')) continue;
      if (one.percent < 0 || one.percent > kMost) continue;
      Set(one.player, one.percent);
    }
  }

 private:
  struct One {
    std::uint64_t player;
    int percent;
  };
  std::vector<One> all_;
};

/// Makes `n` samples `percent` as loud. Above 100% the peaks are bent, not cut.
inline void Scale(std::int16_t* samples, std::size_t n, int percent) {
  if (percent == kStock) return;
  constexpr float kKnee = 22000.0f, kRest = 32767.0f - kKnee;
  const float gain = static_cast<float>(std::clamp(percent, 0, kMost)) / 100.0f;
  for (std::size_t i = 0; i < n; ++i) {
    float v = static_cast<float>(samples[i]) * gain;
    if (gain > 1.0f) {
      const float over = (v < 0 ? -v : v) - kKnee;
      if (over > 0) v = (v < 0 ? -1.0f : 1.0f) * (kKnee + kRest * over / (over + kRest));
    }
    samples[i] = static_cast<std::int16_t>(v);
  }
}

// ---- the page ----

inline constexpr unsigned kStats = 0, kGhostAll = 3, kDown = 6, kUp = 7;  // options
inline constexpr unsigned kOptions = 8;

/// The page's touch boxes: a bit for each option.
struct Boxes {
  unsigned live = 0;  // can be pressed
  unsigned off = 0;   // switched off by the page's script, which does so for all when it sets the page up
};

struct Todo {
  bool take = false;   // switch our two boxes on
  bool draw = false;   // write the tiles' texts and pictures, and show them
  bool leave = false;  // hide the tiles, switch the boxes off, give the tiles back to the page's script
};

/// What to do at each update of the page. `player`: whose page it is (0: not known), `percent` that player's level.
class Page {
 public:
  Todo Step(const Boxes& boxes, std::uint64_t player, int percent, std::uint64_t nowMs) {
    constexpr unsigned kOurs = 1u << kDown | 1u << kUp;
    Todo todo;
    const bool up = (boxes.live & 1u << kStats) != 0, own = (boxes.live & 1u << kGhostAll) != 0;
    if (!up) {  // closed or sliding out: the tiles go with it, and are given back once it is out of sight
      if (shown_) down_ = nowMs;
      shown_ = false;
      todo.leave = taken_ && nowMs - down_ >= kSlideMs;
      if (todo.leave) taken_ = false;
      return todo;
    }
    if (own || player == 0) {
      todo.leave = taken_;
      shown_ = taken_ = false;
      return todo;
    }
    const bool anew = !shown_ || (boxes.off & kOurs) != 0;
    todo.take = anew;
    if (anew || player != player_ || percent != percent_) {
      again_ = 3;
      next_ = nowMs;
    }
    // More than once: the script may still be hiding what it does not use.
    if (again_ > 0 && nowMs >= next_) {
      todo.draw = true;
      --again_;
      next_ = nowMs + 150;
    }
    shown_ = taken_ = true;
    player_ = player;
    percent_ = percent;
    return todo;
  }
  /// The player whose tiles can be pressed now, 0: none.
  std::uint64_t Pressable() const { return shown_ ? player_ : 0; }
  /// The two tiles are ours, also while the page slides out.
  bool Taken() const { return taken_; }
  static constexpr std::uint64_t kSlideMs = 700;

 private:
  bool shown_ = false, taken_ = false;
  std::uint64_t player_ = 0, next_ = 0, down_ = 0;
  int percent_ = kStock, again_ = 0;
};

/// Puts option 7's touch box over its tile: the game left it, unused, across two others. The table is
/// CR15ButtonInteractCR's: 56 bytes of head, then rows of 296. False: not the table we know, nothing changed.
inline constexpr std::size_t kTableHead = 56, kRow = 296, kRowName = 0, kRowActor = 8, kRowPlace = 128, kRowSize = 156;
inline constexpr std::uint64_t kBox = 0x2755735736742790ULL;  // + option
inline constexpr std::uint64_t kPageActor = 0xbedd89349a5c23f1ULL;
bool PlaceBox(unsigned char* table, std::size_t size);
/// Whether a row stands where its tile is, for option 6 or 7.
bool BoxInPlace(const unsigned char* row, unsigned option);

}  // namespace evr_volume
