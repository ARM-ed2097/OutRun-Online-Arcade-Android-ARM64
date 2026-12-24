// ai_tool: images through the AI textures' steps (upscale, grain, block compression), written as the game would
// draw their level 0. Used for the offline review pack (tools/make_texture_review.py).
//   ai_tool <scale 1|2|4> <in.png|dds> <out.png> [cpu]
//   ai_tool --batch <list.txt> [cpu]       (lines: scale<TAB>in<TAB>out)
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include "ai_upscale.h"
#include "texture_packs.h"
namespace tp = outrun::texture_packs;

static bool One(uint32_t scale, const std::string& in_path, const std::string& out_path) {
  tp::Image in, out;
  if (!tp::ReadImage(in_path, in)) return false;
  auto px = tp::DecodeRgba(in.format, in.levels[0].px.data(), in.levels[0].pitch, in.width, in.height);
  if (px.empty()) return false;
  if (scale == 1) {  // the original as the game draws it, as PNG (review pack, DDS dumps)
    out.width = in.width, out.height = in.height;
    out.levels.push_back({std::move(px), in.width * 4});
    return tp::WritePng(out_path, out);
  }
  if (!tp::MakeAiImage(px, in.width, in.height, scale, out)) return false;
  out.levels.resize(1);
  return tp::WritePng(out_path, out);
}

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  const bool batch = std::strcmp(argv[1], "--batch") == 0;
  const int cpu_arg = batch ? 3 : 4;
  if (argc > cpu_arg && std::strcmp(argv[cpu_arg], "cpu") == 0) outrun::ai_upscale::ForceCpu(true);
  if (!batch) return argc < 4 ? 2 : One(uint32_t(std::stoul(argv[1])), argv[2], argv[3]) ? 0 : 1;
  std::ifstream list(argv[2]);
  int failed = 0, done = 0;
  const auto t0 = std::chrono::steady_clock::now();
  for (std::string line; std::getline(list, line);) {
    const size_t a = line.find('\t'), b = line.find('\t', a + 1);
    if (a == std::string::npos || b == std::string::npos) continue;
    if (!One(uint32_t(std::stoul(line.substr(0, a))), line.substr(a + 1, b - a - 1), line.substr(b + 1))) {
      std::fprintf(stderr, "failed: %s\n", line.c_str());
      ++failed;
    }
    if (++done % 50 == 0) std::fprintf(stderr, "%d done\n", done);
  }
  std::fprintf(stderr, "%d images, %d failed, %.1f s on %s\n", done, failed,
               std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), outrun::ai_upscale::Device());
  return failed ? 1 : 0;
}
