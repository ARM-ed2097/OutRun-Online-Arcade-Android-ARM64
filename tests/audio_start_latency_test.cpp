// Existing-install default for xma_start_latency_us (src/audio_start_latency.h).
#include "audio_start_latency.h"
using namespace outrun::audio;
int main() {
  const auto k = kXmaStartLatencyKey;
  if (TomlSetsKey("", k)) return 1;
  if (!TomlSetsKey("xma_start_latency_us = 6000\n", k)) return 2;
  if (!TomlSetsKey("a = 1\n  xma_start_latency_us=0", k)) return 3;
  if (!TomlSetsKey("a = 1\r\n\txma_start_latency_us\t= 0\r\nb = 2\r\n", k)) return 4;
  if (TomlSetsKey("# xma_start_latency_us = 6000\n", k)) return 5;
  if (TomlSetsKey("xma_start_latency_us_extra = 1\n", k)) return 6;
  if (TomlSetsKey("note = \"xma_start_latency_us = 6000\"\n", k)) return 7;
  if (TomlSetsKey("outrun_audio_initial_volume = true\n", k)) return 8;
  if (TomlSetsKey("xma_start_latency_us\n", k)) return 9;  // no '='
  if (kXmaStartLatencyDefault != "0") return 10;
  return 0;
}
