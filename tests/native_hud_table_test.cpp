// The race HUD's textures in every game language (src/native_hud_table.h): each
// translated sheet is known once, with the English one's cells, and the redrawn
// art it is drawn with (native/hud, the folder given as the argument) is there.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
namespace hud {
#include "native_hud_table.h"
}

int main(int argc, char** argv) {
  using namespace hud;
  if (argc < 2) return 1;
  const auto art = [&](uint64_t hash) {
    char name[32];
    std::snprintf(name, sizeof(name), "%016llX.png", static_cast<unsigned long long>(hash));
    return std::filesystem::exists(std::filesystem::path(argv[1]) / name);
  };
  const auto redrawn = [](const Texture& t) {
    for (const Rect& r : t.rects)
      if (r.flags & kRedrawn) return true;
    return false;
  };
  std::unordered_set<uint64_t> seen;
  size_t english = 0, translated = 0;
  for (const Texture& t : kTextures) {
    if (!seen.insert(t.hash).second) return std::cerr << t.name << ": listed twice\n", 2;
    if (!t.english) {
      ++english;
      if (redrawn(t) && !art(t.hash)) return std::cerr << t.name << ": no art\n", 3;
      continue;
    }
    ++translated;
    const Texture* e = nullptr;
    for (const Texture& o : kTextures)
      if (o.hash == t.english && !o.english) e = &o;
    if (!e) return std::cerr << t.name << ": English sheet not listed\n", 4;
    if (t.rects.size() != e->rects.size()) return std::cerr << t.name << ": other cells\n", 5;
    // Words need their own art: the English sheet's would show English.
    if (redrawn(t) && !art(redrawn_words(t.english) ? t.hash : t.english)) return std::cerr << t.name << ": no art\n", 6;
  }
  if (english != 28 || translated != std::size(kTranslated) * std::size(kLanguages)) return 7;
  std::cout << english << " HUD textures, " << translated << " translated\n";
  return 0;
}
