// OutRun - the player car drawer, which marks a race for Button Mapping
// (input_bindings.cpp), and vehicle model research logging (docs/VEHICLE-DETAIL.md).
#include "generated/default/outrun_init.h"
#include "input_bindings.h"
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <map>
#include <mutex>
#include <utility>

REXCVAR_DEFINE_BOOL(outrun_test_vehicle_log, false, "OutRun/Diagnostics",
                    "Test: log the traffic and car drawers' per-car model choices when they change");

namespace {
std::mutex g_log_mutex;
std::map<uint32_t, uint32_t> g_traffic;              // instance index -> type | flags << 16
std::map<uint32_t, uint32_t> g_cars;                 // car address -> slot | mode << 8 | model set << 16
std::map<uint32_t, uint32_t> g_traffic_models;       // type -> model table entry
}  // namespace

// Traffic drawer (r4 = draw record: +0 instance index, +4 flags, +8 type; model = table[type] at 0x828939B8).
REX_HOOK_RAW(sub_821F47D8) {
  if (REXCVAR_GET(outrun_test_vehicle_log)) {
    const uint32_t rec = ctx.r4.u32;
    const uint32_t index = REX_LOAD_U32(rec), flags = REX_LOAD_U32(rec + 4), type = REX_LOAD_U32(rec + 8);
    const uint32_t model = type < 64 ? REX_LOAD_U32(0x828939B8 + type * 4) : 0;
    std::lock_guard lock(g_log_mutex);
    const uint32_t key = (type & 0xFFFF) | (flags & 0xFFFF0000u);
    auto [it, fresh] = g_traffic.try_emplace(index, key);
    if (fresh || it->second != key)
      REXLOG_INFO("vehicle-log traffic index={} type={} flags={:08X} model={:08X}{}", index, type, flags, model,
                  fresh ? " (new)" : "");
    it->second = key;
    auto [mt, mfresh] = g_traffic_models.try_emplace(type, model);
    if (!mfresh && mt->second != model) REXLOG_INFO("vehicle-log traffic model of type {} now {:08X}", type, model);
    mt->second = model;
  }
  __imp__sub_821F47D8(ctx, base);
}

// Car drawer (r3 = car, r4 = its slot; model set = table[slot] at 0x82072B30; car+4 low two bits = mode).
REX_HOOK_RAW(sub_821CFF20) {
  outrun::bindings::NoteCarDrawn();
  if (REXCVAR_GET(outrun_test_vehicle_log) && ctx.r3.u32) {
    const uint32_t car = ctx.r3.u32, slot = ctx.r4.u32 & 0xFF;
    const uint32_t mode = REX_LOAD_U16(car + 4) & 3;
    const uint32_t set = slot < 16 ? REX_LOAD_U32(0x82072B30 + slot * 4) : 0;
    std::lock_guard lock(g_log_mutex);
    const uint32_t key = slot | mode << 8 | (set & 0xFFFF) << 16;
    auto [it, fresh] = g_cars.try_emplace(car, key);
    if ((fresh || it->second != key) && set >= 0x82000000u)
      REXLOG_INFO("vehicle-log car={:08X} slot={} mode={} set={:08X} models 4:{} 24:{} 96:{} 100:{}", car, slot, mode,
                  set, REX_LOAD_U32(set + 4), REX_LOAD_U32(set + 24), int32_t(REX_LOAD_U32(set + 96)),
                  int32_t(REX_LOAD_U32(set + 100)));
    it->second = key;
  }
  __imp__sub_821CFF20(ctx, base);
}
