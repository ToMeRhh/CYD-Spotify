#pragma once
// Song titles on Now Playing: split off a " - Remastered 2011" / "(feat. ...)"
// suffix, then pick the largest font that shows every word whole.
#include <lvgl.h>

struct TitleParts {
  char main[128];
  char suffix[128];  // "" when there is none
};

// Splits at the first " - " or the first "(feat.", "(with ", "[feat.", "(ft." (any case),
// whichever comes first. The suffix drops a leading " - " and keeps brackets. If the
// main part would be empty, the title is not split.
void title_split(const char* title, TitleParts* out);

// Index of the first font in `fonts` where every space-separated word is at most `width`
// wide and the text wrapped to `width` is at most `max_h` tall; -1 if none.
int title_pick_font(const char* text, const lv_font_t* const* fonts, int n, int32_t width, int32_t max_h,
                    int32_t line_space);

// Largest first: 28, 24, 20, 17, 14 px Inter SemiBold.
extern const lv_font_t* const TITLE_FONTS[5];
