#pragma once
// GPU hang diagnostics for Direct3D 12 (issue #12: Intel Iris Xe, old driver, the GPU hangs
// in races and Windows resets it, "DEVICE_HUNG"). Diagnostics only: nothing here changes what
// is drawn. gpu_native_dred (default on; markers off) turns on:
//   - D3D12 DRED (Device Removed Extended Data): auto-breadcrumbs (the GPU's progress through
//     every command list), page-fault data and breadcrumb context (marker strings). Set before
//     any D3D12 device exists (OnPreSetup), so it covers the SDK presenter's device, the backup
//     renderer's and Plume's.
//   - A watcher per device (a fence whose completion event fires when the device is removed),
//     so the report is written the moment the device is lost, before the SDK ends the game
//     (rex::FatalError -> std::abort, which leaves no crash dump; a SIGABRT handler waits for
//     the report or writes it).
//   - The report: the removed reason, DRED's breadcrumb nodes (lists, queues, the ops around
//     the last one done, their marker strings), page-fault address and allocations, into the
//     log and logs\gpu-hang-<date>-<time>.txt with Plume's recorded op list (native_gpu.cpp), mapped
//     to DRED's ops by counting them (gpu_native_dred_markers: exact markers instead, at a GPU cost).
// Direct3D 12 gives one device per GPU, so the SDK presenter, the backup renderer and Plume share one
// device: one watcher, one set of DRED nodes holding all their lists.
// Test: gpu_native_test_remove_device = <seconds into a race> removes the watched devices.
#include <cstdint>
#include <string>
#include <vector>

struct ID3D12Device;

namespace outrun::gpu_hang {

// One DRED breadcrumb node (a command list in flight on a removed device).
struct Node {
  std::wstring list, queue;  // debug names (SetName), may be empty
  uint32_t done = 0;         // ops completed (DRED's last breadcrumb value)
  uint32_t count = 0;        // ops recorded
  std::vector<int> ops;      // D3D12_AUTO_BREADCRUMB_OP per op
  std::vector<std::pair<uint32_t, std::wstring>> context;  // op index -> marker string
};

// OnPreSetup, before any D3D12 device is made. Logs one line either way.
void EnableDred();
// gpu_native_dred on and the DRED settings taken.
bool Enabled();
// Plume's command-list markers wanted (gpu_native_dred and gpu_native_dred_markers).
bool MarkersWanted();
// Watch a device (once per device; label: "Plume", "SDK"). Also logs its adapter once.
void Watch(ID3D12Device* device, const char* label);
// Looks for a removed device now (each frame, or after a failed call); reports it once.
void CheckNow(const char* where);
// Watches the SDK's Direct3D 12 device when it exists (OnPostSetup; retried in the background).
void WatchSdkDevice();
// Native renderer: logs the recorded ops near where the GPU stopped and returns the full list
// for the gpu-hang file. Called once, inside the report, with the removed devices' nodes.
using OpsHook = std::string (*)(const std::vector<Node>& nodes);
void SetOpsHook(OpsHook hook);
// Test (gpu_native_test_remove_device): Plume removes the device itself, right after it submits a
// frame (so its list is on the GPU); otherwise the watch thread removes it.
void ClaimNativeTestRemoval();
bool TakeNativeTestRemoval();
// D3D12_AUTO_BREADCRUMB_OP name ("DRAWINDEXEDINSTANCED").
const char* OpName(int op);

}  // namespace outrun::gpu_hang
