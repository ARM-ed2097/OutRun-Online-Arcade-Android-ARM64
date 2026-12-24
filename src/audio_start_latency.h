// XMA start latency default for existing installs (GitHub PR #14).
// The shipped runtime's xma_start_latency_us cvar still defaults to 6000 (a
// 6 ms hold before a new XMA context's first decode). That hold stalls the
// game's audio thread for 30-125 ms when cornering starts several loops at
// once, cutting all sound. New installs get xma_start_latency_us = 0 from
// outrun.toml; an older outrun.toml has no such line, so OnPreSetup sets 0
// unless the file names the key itself (a player's own value wins).
#pragma once
#include <string_view>

namespace outrun::audio {

inline constexpr std::string_view kXmaStartLatencyKey = "xma_start_latency_us";
inline constexpr std::string_view kXmaStartLatencyDefault = "0";

// True when a line of the TOML text sets `key`: after leading spaces/tabs the
// line starts with the key, then optional spaces/tabs and '='. Commented
// lines, longer names and the key inside a value do not count.
inline bool TomlSetsKey(std::string_view text, std::string_view key) {
  if (key.empty()) return false;
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(pos, end - pos);
    size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    if (line.substr(i, key.size()) == key) {
      size_t j = i + key.size();
      while (j < line.size() && (line[j] == ' ' || line[j] == '\t')) ++j;
      if (j < line.size() && line[j] == '=') return true;
    }
    if (end == text.size()) break;
    pos = end + 1;
  }
  return false;
}

}  // namespace outrun::audio
