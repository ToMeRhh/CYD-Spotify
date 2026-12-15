#include "title_fit.h"

#include <ctype.h>
#include <string.h>

#include "../model.h"
#include "theme.h"

const lv_font_t* const TITLE_FONTS[5] = {&font_text_28b, &font_text_24b, &font_text_20b, &font_text_17b,
                                         &font_text_14b};

namespace {

// Case-insensitive search for an ASCII needle; returns the offset or -1.
int find_ci(const char* hay, const char* needle) {
  size_t n = strlen(needle);
  for (const char* p = hay; *p; ++p) {
    size_t i = 0;
    while (i < n && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) ++i;
    if (i == n) return (int)(p - hay);
  }
  return -1;
}

}  // namespace

void title_split(const char* title, TitleParts* out) {
  SCOPY(out->main, title);
  out->suffix[0] = 0;
  int at = -1;
  bool dash = false;
  int d = find_ci(title, " - ");
  if (d >= 0) at = d, dash = true;
  static const char* const brackets[] = {"(feat.", "(with ", "[feat.", "(ft."};
  for (const char* b : brackets) {
    int p = find_ci(title, b);
    if (p >= 0 && (at < 0 || p < at)) at = p, dash = false;
  }
  if (at < 0) return;
  int end = at;
  while (end > 0 && title[end - 1] == ' ') --end;
  if (end == 0) return;  // nothing before the split: keep the title whole
  out->main[end < (int)sizeof out->main ? end : (int)sizeof out->main - 1] = 0;
  SCOPY(out->suffix, title + at + (dash ? 3 : 0));
}

int title_pick_font(const char* text, const lv_font_t* const* fonts, int n, int32_t width, int32_t max_h,
                    int32_t line_space) {
  char word[128];
  for (int i = 0; i < n; ++i) {
    bool ok = true;
    for (const char* p = text; *p && ok;) {
      while (*p == ' ') ++p;
      const char* e = p;
      while (*e && *e != ' ') ++e;
      size_t len = (size_t)(e - p);
      if (len) {
        if (len >= sizeof word) len = sizeof word - 1;
        memcpy(word, p, len);
        word[len] = 0;
        lv_point_t sz;
        lv_text_get_size(&sz, word, fonts[i], 0, line_space, LV_COORD_MAX, LV_TEXT_FLAG_EXPAND);
        if (sz.x > width) ok = false;
      }
      p = e;
    }
    if (!ok) continue;
    lv_point_t sz;
    lv_text_get_size(&sz, text, fonts[i], 0, line_space, width, LV_TEXT_FLAG_NONE);
    if (sz.y <= max_h) return i;
  }
  return -1;
}
