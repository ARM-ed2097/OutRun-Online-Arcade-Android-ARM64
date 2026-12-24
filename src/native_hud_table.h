// Settings > HUD: the race HUD's textures (included inside native_gpu.cpp's
// namespace hud). Found with gpu_native_log_hud in background races; cells in
// the texture's own texels as stored (the HUD samples them upside down).
//   kRedrawn: replaced by resources\hud\<hash>.png in HD (at the enlarged size)
//   kRace:    drawn only in races: cleared when the HUD is Off
//   kLogo:    a light emblem on a dark disc, left enlarged in HD but re-cut crisp
// Nine of them hold words, and the game has a copy of each for every language
// (kTranslated below).
#pragma once

enum : uint8_t { kRedrawn = 1, kRace = 2, kLogo = 4 };
struct Rect { uint32_t x, y, w, h; uint8_t flags; };
struct Texture {
  uint64_t hash;
  std::string name;
  std::vector<Rect> rects;
  uint64_t english = 0;  // a translated sheet: the English one it stands for
};

#include "native_hud_cells.h"

std::vector<Rect> cells_of(uint64_t hash) {
  for (const auto& [h, rects] : kCells)
    if (h == hash) return rects;
  return {};
}

// The sheets with words, per language (Sprite\spr_SPRANI_ETC_CVT_?xst.sz and
// spr_SPRANI_GAME_CVT_?xst.sz, ? = E, G, S, F, I). Every language has the same
// cells in the same places (the files' sprite tables are identical) and the same
// digits; only the words differ. So a translated sheet takes the English one's
// cells, and its redrawn art, except where a redrawn cell holds a word: those have
// their own (resources\hud\<own hash>.png).
// Hashes from tools/hud-art/sprite_sheets.py.
constexpr bool redrawn_words(uint64_t english) {
  return english == 0xFBB0D9D26BAA003Aull     // the label sheet: Time, Total Time, Score
         || english == 0xED74516E980E98A6ull;  // the REV lamp's name (DRZ, REV, T/M, Giri)
}
constexpr const char* kLanguages[] = {"German", "Spanish", "French", "Italian"};
struct Translated {
  uint64_t english;
  uint64_t hash[4];  // in kLanguages' order
};
constexpr Translated kTranslated[] = {
    // spr_SPRANI_ETC_CVT
    {0x4D23944303D91F91ull, {0x5F0B2E520DC50A3Full, 0x1C2F242648CFEEF7ull, 0xCD09EA68D47C6EA0ull, 0xAA8B56895FBFA64Aull}},
    {0xED74516E980E98A6ull, {0x95B31C36FB676523ull, 0x3F51225BCF2783CEull, 0x480CD1E0C3D9BCD1ull, 0xF34B6316293DA6F0ull}},
    {0x92F50FBE36F99AC3ull, {0xF15F33F36156D0FBull, 0xEC7846CDADA81EFEull, 0x07AA947F881D8923ull, 0x1C0D2E2100338DFAull}},
    {0x21D36C6DC75459ACull, {0x57E91EC59DE35588ull, 0x45E20C50C77AD88Cull, 0x5B9C6102F1B6C93Dull, 0x4DD02B2E4ED26A69ull}},
    {0x317EE6F69584CF9Eull, {0xF2EA9A10A06E0D6Bull, 0xF8857416410A0917ull, 0xDCFBBBEB006CC8BDull, 0x47525242DF625B3Eull}},
    {0xFBB0D9D26BAA003Aull, {0xE31B344EF9C5A4DAull, 0x49D9808B3F4A9F6Full, 0x2BF85DE5D975ABF1ull, 0x90174EF0D32F4827ull}},
    // spr_SPRANI_GAME_CVT
    {0x3597BE2E914C3A66ull, {0x99EE2319E63D1E40ull, 0x7CB12CDABFB501BCull, 0xFA9EEFA767913BE9ull, 0x58917AE617E9F391ull}},
    {0x24F1DD45F35912CDull, {0x777B9552E9A92E7Cull, 0xAB09C575A2064304ull, 0x424497D9D2F66546ull, 0x10E73E9462F5A5AAull}},
    {0xD9BED32D7F70BE13ull, {0xEEED4577F1400DDCull, 0xC02365EAD07C3CB2ull, 0x704D0BC9AC77D619ull, 0x779821814223E834ull}},
};

std::vector<Texture> with_translations(std::vector<Texture> english) {
  std::vector<Texture> all = english;
  for (const Translated& t : kTranslated)
    for (const Texture& e : english)
      if (e.hash == t.english)
        for (size_t i = 0; i < std::size(kLanguages); ++i)
          all.push_back({t.hash[i], e.name + " (" + kLanguages[i] + ")", e.rects, e.hash});
  return all;
}

const std::vector<Texture> kTextures = with_translations({
    // The dial: one per car (Sprite\spr_sprani_meter_<car>_xst.sz), each with its own
    // art: they differ in where the ring turns red, and the 365's goes to 80.
    {0xD7FE7762B5CC649Bull, "speedometer dial 128x128 (Dino 246 GTS)", cells_of(0xD7FE7762B5CC649Bull)},
    {0x62BEEDCD980ABD56ull, "speedometer dial 128x128 (250 GTO)", cells_of(0x62BEEDCD980ABD56ull)},
    {0x723DA8527F027E0Full, "speedometer dial 128x128 (288 GTO)", cells_of(0x723DA8527F027E0Full)},
    {0x1BC004066663BAB5ull, "speedometer dial 128x128 (360 Spider)", cells_of(0x1BC004066663BAB5ull)},
    {0xC383FBCFB48CA786ull, "speedometer dial 128x128 (365 GTS/4 Daytona)", cells_of(0xC383FBCFB48CA786ull)},
    {0x79F57795CF5077A9ull, "speedometer dial 128x128 (512 BB)", cells_of(0x79F57795CF5077A9ull)},
    {0xA643C552A043DC19ull, "speedometer dial 128x128 (F40)", cells_of(0xA643C552A043DC19ull)},
    {0x1EF05844465FA269ull, "speedometer dial 128x128 (F50)", cells_of(0x1EF05844465FA269ull)},
    {0x3BDEF23D3AD5F100ull, "speedometer dial 128x128 (Enzo Ferrari)", cells_of(0x3BDEF23D3AD5F100ull)},
    {0xD93EC6BC04097AB7ull, "speedometer dial 128x128 (Testarossa)", cells_of(0xD93EC6BC04097AB7ull)},
    {0x97FFAFBB9F525669ull, "speedometer needle 16x128 (all cars)", cells_of(0x97FFAFBB9F525669ull)},
    {0xF3A3C4ACE9420978ull, "REV lamp lit 128x64 (manual gears)", cells_of(0xF3A3C4ACE9420978ull)},
    {0x92F50FBE36F99AC3ull, "HUD sheet 512x512: time and speed digits, km/h, rivals, cars, REV lamp off", cells_of(0x92F50FBE36F99AC3ull)},
    {0x4D23944303D91F91ull, "font sheet 512x512: total time and score digits, 5-speed gear strip, 6th gear", cells_of(0x4D23944303D91F91ull)},
    {0xFBB0D9D26BAA003Aull, "label sheet 1024x512: Time, Total Time, Score, gear strip, stage words", cells_of(0xFBB0D9D26BAA003Aull)},
    {0x21D36C6DC75459ACull, "timer bars 512x512", cells_of(0x21D36C6DC75459ACull)},
    {0x24F1DD45F35912CDull, "race 1024x1024 (F7504000)", cells_of(0x24F1DD45F35912CDull)},
    {0x3597BE2E914C3A66ull, "race 1024x1024 (F7404000)", cells_of(0x3597BE2E914C3A66ull)},
    {0x317EE6F69584CF9Eull, "race 1024x512 (F7146000)", cells_of(0x317EE6F69584CF9Eull)},
    {0xD9BED32D7F70BE13ull, "race 1024x512 (F7604000)", cells_of(0xD9BED32D7F70BE13ull)},
    {0xED74516E980E98A6ull, "race 512x512: the REV lamp's name, stage names, faces", cells_of(0xED74516E980E98A6ull)},
    {0xF5E5A93D51D1E913ull, "race 512x512 (F6DF5000)", cells_of(0xF5E5A93D51D1E913ull)},
    {0xA3BF5397FEC8789Aull, "results 512x256 (F6DD5000)", cells_of(0xA3BF5397FEC8789Aull)},
    {0x9828A949A96ED9B1ull, "results 512x512 (F7294000)", cells_of(0x9828A949A96ED9B1ull)},
    {0xB3A70A6657D50B46ull, "results 256x256 (F72B4000)", cells_of(0xB3A70A6657D50B46ull)},
    {0x27C9CF40AB32DBA9ull, "results 128x64 (F72C8000)", cells_of(0x27C9CF40AB32DBA9ull)},
    {0xE4816E8000B7E709ull, "results 128x128 (F72C4000)", cells_of(0xE4816E8000B7E709ull)},
    {0xDD6650DD378A8E2Full, "results 128x32 (F6EA3000)", cells_of(0xDD6650DD378A8E2Full)},
});
