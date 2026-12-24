// outrun patch (j, 2026-12-17): Textures > Upscale the game's textures' upscaler (ai_upscale.h). From the Breakdown
// port's sdk/runtime/gpu/ai_upscale.cpp; here large textures go through the model in overlapping tiles, so a
// 1024 x 1024 texture needs no more GPU memory than a 256 x 256 one.
#include "ai_upscale.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include "ai_model.h"
#include "texture_log.h"
#include "gpu.h"  // ncnn
#include "net.h"  // ncnn

namespace outrun::ai_upscale {

namespace {

#ifndef OUTRUN_AI_TILE
#define OUTRUN_AI_TILE 256
#endif
constexpr uint32_t kTile = OUTRUN_AI_TILE;   // input texels a side through the model at once
constexpr uint32_t kOverlap = 16;  // texels of context each side of a tile, cut off again after

std::mutex g_lock;  // one upscale at a time, and the exit's clean up
bool g_tried = false;
bool g_ready = false;
bool g_vulkan = false;
bool g_force_cpu = false;
std::string g_device;
ncnn::Net* g_net = nullptr;

// at exit: a Vulkan instance left alive can crash some drivers' own clean up; skipped while an upscale still runs
void Shutdown() {
  std::unique_lock l(g_lock, std::try_to_lock);
  if (!l.owns_lock()) return;
  delete g_net;
  g_net = nullptr;
  if (g_vulkan) ncnn::destroy_gpu_instance();
  g_ready = false;
}

// ncnn's Vulkan instance is its own (its own loader, simplevk), beside Plume's when Plume runs on Vulkan: two
// instances in one process are allowed, and they share nothing.
bool Start() {
  if (g_tried) return g_ready;
  g_tried = true;
  int gpus = 0;
  if (!g_force_cpu) {
    ncnn::create_gpu_instance();
    gpus = ncnn::get_gpu_count();
  }
  g_vulkan = gpus > 0;
  g_net = new ncnn::Net;
  ncnn::Option& o = g_net->opt;
  o.use_vulkan_compute = g_vulkan;
  o.num_threads = int(std::max(1u, std::thread::hardware_concurrency() / 2));  // the game keeps the rest
  o.use_fp16_packed = true;
  o.use_fp16_storage = true;
  o.use_fp16_arithmetic = false;  // fp16 sums drift on some GPUs
  if (g_vulkan) {
    const int index = ncnn::get_default_gpu_index();
    g_net->set_vulkan_device(index);
    g_device = std::string(ncnn::get_gpu_info(index).device_name()) + " (Vulkan)";
  } else {
    if (!g_force_cpu) ncnn::destroy_gpu_instance();
    g_device = "CPU";
  }
  bool ok = g_net->load_param_mem(kAiModelParam) == 0;
  // the weights stay in the executable's array: ncnn reads them in place
  ok = ok && g_net->load_model(kAiModelBin) == int(sizeof(kAiModelBin));
  if (!ok) {
    TEXLOG_ERROR("AI textures: the upscaler's model did not load; textures stay the console's");
    delete g_net;
    g_net = nullptr;
    if (g_vulkan) ncnn::destroy_gpu_instance();
    g_vulkan = false;
    return false;
  }
  TEXLOG_INFO("AI textures: PBRify SPAN 4x on {}", g_device);
  std::atexit(Shutdown);
  g_ready = true;
  return true;
}

// one tile (x0, y0, w x h of the source) through the model into the RGB of out (W wide)
bool RunTile(const uint8_t* rgba, uint32_t sw, uint32_t x0, uint32_t y0, uint32_t w, uint32_t h, uint32_t keep_x,
             uint32_t keep_y, uint32_t keep_w, uint32_t keep_h, std::vector<uint8_t>& out, uint32_t W) {
  ncnn::Mat in(int(w), int(h), 3);
  for (int c = 0; c < 3; c++) {
    float* p = in.channel(c);
    for (uint32_t y = 0; y < h; y++)
      for (uint32_t x = 0; x < w; x++) p[size_t(y) * w + x] = rgba[((size_t(y0) + y) * sw + x0 + x) * 4 + c] * (1.0f / 255);
  }
  ncnn::Mat up;
  {
    ncnn::Extractor ex = g_net->create_extractor();
    if (ex.input("in0", in) != 0 || ex.extract("out0", up) != 0) return false;
  }
  if (uint32_t(up.w) != w * 4 || uint32_t(up.h) != h * 4 || up.c != 3) return false;
  // keep_*: the part of this tile that is not overlap, in source texels from the tile's corner
  for (int c = 0; c < 3; c++) {
    const float* p = up.channel(c);
    for (uint32_t y = keep_y * 4; y < (keep_y + keep_h) * 4; y++)
      for (uint32_t x = keep_x * 4; x < (keep_x + keep_w) * 4; x++) {
        float v = p[size_t(y) * up.w + x] * 255.0f + 0.5f;
        out[((size_t(y0) * 4 + y) * W + size_t(x0) * 4 + x) * 4 + c] = uint8_t(v <= 0 ? 0 : v >= 255 ? 255 : v);
      }
  }
  return true;
}

}  // namespace

void ForceCpu(bool cpu) {
  std::lock_guard l(g_lock);
  if (!g_tried) g_force_cpu = cpu;
}

bool Upscale4x(const uint8_t* rgba, uint32_t w, uint32_t h, std::vector<uint8_t>& out) {
  std::lock_guard l(g_lock);
  if (!w || !h || !Start() || !g_net) return false;
  const uint32_t W = w * 4, H = h * 4;
  out.assign(size_t(W) * H * 4, 255);
  for (uint32_t ty = 0; ty < h; ty += kTile)
    for (uint32_t tx = 0; tx < w; tx += kTile) {
      const uint32_t kw = std::min(kTile, w - tx), kh = std::min(kTile, h - ty);
      const uint32_t x0 = tx > kOverlap ? tx - kOverlap : 0, y0 = ty > kOverlap ? ty - kOverlap : 0;
      const uint32_t x1 = std::min(w, tx + kw + kOverlap), y1 = std::min(h, ty + kh + kOverlap);
      if (!RunTile(rgba, w, x0, y0, x1 - x0, y1 - y0, tx - x0, ty - y0, kw, kh, out, W)) return false;
    }
  // alpha: stretched (bilinear, texel centres), the model only knows colour
  bool opaque = true;
  for (size_t i = 0, n = size_t(w) * h; i < n && opaque; i++) opaque = rgba[i * 4 + 3] == 255;
  if (!opaque) {
    for (uint32_t y = 0; y < H; y++) {
      const float fy = std::clamp((y + 0.5f) / 4 - 0.5f, 0.0f, float(h - 1));
      const uint32_t y0 = uint32_t(fy), y1 = std::min(y0 + 1, h - 1);
      const float ty = fy - y0;
      for (uint32_t x = 0; x < W; x++) {
        const float fx = std::clamp((x + 0.5f) / 4 - 0.5f, 0.0f, float(w - 1));
        const uint32_t x0 = uint32_t(fx), x1 = std::min(x0 + 1, w - 1);
        const float tx = fx - x0;
        auto a = [&](uint32_t xx, uint32_t yy) { return float(rgba[(size_t(yy) * w + xx) * 4 + 3]); };
        const float v =
            (a(x0, y0) * (1 - tx) + a(x1, y0) * tx) * (1 - ty) + (a(x0, y1) * (1 - tx) + a(x1, y1) * tx) * ty;
        out[(size_t(y) * W + x) * 4 + 3] = uint8_t(v + 0.5f);
      }
    }
  }
  return true;
}

const char* Device() { return g_device.c_str(); }

}  // namespace outrun::ai_upscale
