// Tests for src/ui/title_fit.*: splitting off " - Remastered"-style suffixes
// and choosing the largest title font that shows every word whole.
#include <stdio.h>
#include <string.h>

#include "sim.h"
#include "ui/theme.h"
#include "ui/title_fit.h"

static int fails = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c), ++fails; \
  } while (0)

static void split_is(const char* in, const char* main, const char* suffix) {
  TitleParts p;
  title_split(in, &p);
  if (strcmp(p.main, main) || strcmp(p.suffix, suffix)) {
    printf("split(\"%s\") = \"%s\" | \"%s\", want \"%s\" | \"%s\"\n", in, p.main, p.suffix, main, suffix);
    ++fails;
  }
}

static int pick(const char* t) { return title_pick_font(t, TITLE_FONTS, 5, 132, 110, 0); }

int main() {
  lv_init();

  // split
  split_is("Don't Stop Me Now - Remastered 2011", "Don't Stop Me Now", "Remastered 2011");
  split_is("Señorita (feat. Camila Cabello)", "Señorita", "(feat. Camila Cabello)");
  split_is("Stay (with Justin Bieber)", "Stay", "(with Justin Bieber)");
  split_is("Hello (FEAT. Someone)", "Hello", "(FEAT. Someone)");
  split_is("Track [feat. X] - Live", "Track", "[feat. X] - Live");
  split_is("Yellow", "Yellow", "");
  split_is(" - Intro", " - Intro", "");
  split_is("A - B - C", "A", "B - C");

  // font ladder order
  CHECK(TITLE_FONTS[0] == &font_text_28b);
  CHECK(TITLE_FONTS[1] == &font_text_24b);
  CHECK(TITLE_FONTS[2] == &font_text_20b);
  CHECK(TITLE_FONTS[3] == &font_text_17b);
  CHECK(TITLE_FONTS[4] == &font_text_14b);

  // fit: 132 px wide, 110 px tall
  CHECK(pick("Yellow") == 0);
  CHECK(pick("Otherside") == 1);
  CHECK(pick("Californication") == 3);
  CHECK(pick("Smells Like Teen Spirit") >= 0 && pick("Smells Like Teen Spirit") <= 1);
  CHECK(pick("Supercalifragilisticexpialidocious") == -1);  // 224 px even at 14 px
  {
    char longt[200] = "";
    for (int i = 0; i < 10; ++i) strcat(longt, "Wonderwalled ");  // ten 12-letter words
    CHECK(pick(longt) > 2 || pick(longt) == -1);
  }
  {
    // fit_hebrew: multi-byte words must be measured whole, and the chosen font must really fit.
    const char* he = "שיר ארוך מאוד עם הרבה מילים";
    int i = pick(he);
    CHECK(i >= 0);
    if (i >= 0) {
      lv_point_t sz;
      lv_text_get_size(&sz, he, TITLE_FONTS[i], 0, 0, 132, LV_TEXT_FLAG_NONE);
      CHECK(sz.x <= 132 && sz.y <= 110);
    }
    CHECK(pick("מילהארוכהמאודמאודמאודשלאנכנסת") == -1 || pick("מילהארוכהמאודמאודמאודשלאנכנסת") == 4);
  }

  printf(fails ? "title_fit_test: %d check(s) failed\n" : "title_fit_test: all checks passed\n", fails);
  return fails ? 1 : 0;
}
