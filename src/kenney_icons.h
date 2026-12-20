#pragma once
// Kenney's Input Prompts 1.5A (www.kenney.nl, CC0: res/prompts/kenney/License.txt): the icon fonts the
// controller prompts are drawn with (pad_icons.cpp), for keys and the mouse, Xbox Series, PlayStation,
// Nintendo Switch and Steam Deck controllers, built into the executable (CMakeLists.txt writes them out as
// kenney_icons_data.cpp). Each icon is a glyph in a private use code point; its name is the pack's file name
// (xbox_button_a, playstation_button_cross_outline), as the font's map lists it. Ported from the Breakdown
// port (src/game/kenney_icons.h there).
#include <cstddef>
#include <cstdint>

namespace outrun::kenney {

enum Set : int { kKeys, kXbox, kPlayStation, kSwitch, kDeck, kSets };

struct Font {
  const unsigned char* ttf = nullptr;
  size_t size = 0;
};
const Font& FontOf(Set set);

// The icon's code point in its set's font; 0 when the font has none of that name.
uint32_t Code(Set set, const char* name);

}  // namespace outrun::kenney
