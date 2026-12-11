/**
 * AirGradient OneOpenAir — Settings screen
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ooa_settings_screen.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <variant>

#include "ooa_screen_draw.h"

namespace {

using namespace screen_draw;

constexpr int TITLE_BASE = 15;
constexpr int RULE_Y = 21;
constexpr int SLOT_TOP = 30;
constexpr int SLOT_H = 68;
constexpr int SIDE_SLOT_W = 64;
constexpr int SLOT_GAP = 4;
constexpr int LEGEND_BASE = 116;
constexpr int NAME_LINE_H = 10; // at least; taller fonts add their ascent

void frame2(u8g2_t &r, int x, int y, int w, int h) {
  u8g2_DrawFrame(&r, x, y, w, h);
  u8g2_DrawFrame(&r, x + 1, y + 1, w - 2, h - 2);
}

void triangle_left(u8g2_t &r, int x, int base) {
  u8g2_DrawTriangle(&r, x + 5, base - 8, x, base - 4, x + 5, base);
}

void triangle_right(u8g2_t &r, int x, int base) {
  u8g2_DrawTriangle(&r, x, base - 8, x + 5, base - 4, x, base);
}

constexpr int CHEVRON_W = 5;

// Chevrons 2 px thick and h px tall, standing on base, CHEVRON_W px wide.
void chevron_left(u8g2_t &r, int x, int base, int h) {
  for (int dx = 0; dx < 2; ++dx) {
    u8g2_DrawLine(&r, x + dx + h / 2, base - h, x + dx, base - h / 2);
    u8g2_DrawLine(&r, x + dx, base - h / 2, x + dx + h / 2, base);
  }
}

void chevron_right(u8g2_t &r, int x, int base, int h) {
  for (int dx = 0; dx < 2; ++dx) {
    u8g2_DrawLine(&r, x + dx, base - h, x + dx + h / 2, base - h / 2);
    u8g2_DrawLine(&r, x + dx + h / 2, base - h / 2, x + dx, base);
  }
}

// "Settings" at the top left; inside a group, followed by a chevron and the
// group name in the small font.
void title(u8g2_t &r, const char *group) {
  u8g2_SetFont(&r, u8g2_font_helvB14_tf);
  text(r, MARGIN, TITLE_BASE, "Settings");
  if (group[0] == '\0') {
    return;
  }
  const int chevron_x = MARGIN + text_width(r, "Settings") + 4;
  chevron_right(r, chevron_x, TITLE_BASE, 8);
  u8g2_SetFont(&r, u8g2_font_helvR08_tr);
  text(r, chevron_x + CHEVRON_W + 5, TITLE_BASE, group);
}

// The name centred on cx; split at its last space onto two lines when it is
// wider than max_w.
void slot_name(u8g2_t &r, int cx, int base, int max_w, const char *name) {
  const char *space = std::strrchr(name, ' ');
  char first[24];
  const size_t n = space != nullptr ? static_cast<size_t>(space - name) : 0;
  if (text_width(r, name) <= max_w || space == nullptr || n >= sizeof(first)) {
    text_centre(r, cx, base, name);
    return;
  }
  std::memcpy(first, name, n);
  first[n] = '\0';
  const int line_h = std::max(NAME_LINE_H, u8g2_GetAscent(&r) + 2);
  text_centre(r, cx, base - line_h / 2, first);
  text_centre(r, cx, base + line_h / 2, space + 1);
}

// One carousel slot: the centre one filled with paper text, the side ones
// outlined. A slot shows its name and value, the name alone, or for Back a
// left chevron before the name.
void draw_slot(u8g2_t &r, int x, int w, const char *name, const char *value, bool back,
               bool centre) {
  if (centre) {
    u8g2_DrawBox(&r, x, SLOT_TOP, w, SLOT_H);
    u8g2_SetDrawColor(&r, PAPER);
  } else {
    frame2(r, x, SLOT_TOP, w, SLOT_H);
  }
  const int cx = x + w / 2;
  const int max_w = w - 10;
  if (back) {
    u8g2_SetFont(&r, centre ? u8g2_font_helvB10_tr : u8g2_font_helvR08_tr);
    const int base = SLOT_TOP + SLOT_H / 2 + 4;
    const int left = cx - (CHEVRON_W + 4 + text_width(r, name)) / 2;
    chevron_left(r, left, base, 8);
    text(r, left + CHEVRON_W + 4, base, name);
  } else if (value[0] == '\0') {
    u8g2_SetFont(&r, centre ? u8g2_font_helvB10_tr : u8g2_font_helvR08_tr);
    slot_name(r, cx, SLOT_TOP + SLOT_H / 2 + 4, max_w, name);
  } else {
    u8g2_SetFont(&r, centre ? u8g2_font_helvB08_tf : u8g2_font_helvR08_tr);
    slot_name(r, cx, SLOT_TOP + 19, max_w, name);
    u8g2_SetFont(&r, u8g2_font_helvB12_tf);
    if (text_width(r, value) > max_w) {
      u8g2_SetFont(&r, u8g2_font_helvB08_tf);
    }
    text_centre(r, cx, SLOT_TOP + (centre ? 52 : 48), value);
  }
  u8g2_SetDrawColor(&r, INK);
}

// Pad legend along the bottom, laid out like the pads: left, middle, right.
// An empty middle label leaves the dot alone.
void pad_legend(u8g2_t &r, const char *left, const char *middle, const char *right) {
  const int w = width(r);
  u8g2_SetFont(&r, u8g2_font_helvR08_tr);
  triangle_left(r, MARGIN, LEGEND_BASE);
  text(r, MARGIN + 9, LEGEND_BASE, left);
  if (middle[0] == '\0') {
    u8g2_DrawDisc(&r, w / 2, LEGEND_BASE - 4, 3, U8G2_DRAW_ALL);
  } else {
    const int middle_x = w / 2 - (10 + text_width(r, middle)) / 2;
    u8g2_DrawDisc(&r, middle_x + 3, LEGEND_BASE - 4, 3, U8G2_DRAW_ALL);
    text(r, middle_x + 10, LEGEND_BASE, middle);
  }
  triangle_right(r, w - MARGIN - 5, LEGEND_BASE);
  text_right(r, w - MARGIN - 9, LEGEND_BASE, right);
}

// Pad legend with only the middle pad, centred.
void middle_legend(u8g2_t &r, const char *label) {
  u8g2_SetFont(&r, u8g2_font_helvR08_tr);
  const int x = width(r) / 2 - (10 + text_width(r, label)) / 2;
  u8g2_DrawDisc(&r, x + 3, LEGEND_BASE - 4, 3, U8G2_DRAW_ALL);
  text(r, x + 10, LEGEND_BASE, label);
}

// The Settings title, the item name at the top right and the rule below.
void header(u8g2_t &r, const char *group, const char *item) {
  title(r, group);
  u8g2_SetFont(&r, u8g2_font_helvR08_tr);
  text_right(r, width(r) - MARGIN, TITLE_BASE - 2, item);
  u8g2_DrawBox(&r, MARGIN, RULE_Y, width(r) - 2 * MARGIN, 4);
}

// A No / Yes button, filled when chosen.
void answer_button(u8g2_t &r, int x, int y, int w, int h, const char *label, bool chosen) {
  u8g2_SetFont(&r, u8g2_font_helvB10_tr);
  if (chosen) {
    u8g2_DrawRBox(&r, x, y, w, h, 3);
    u8g2_SetDrawColor(&r, PAPER);
  } else {
    u8g2_DrawRFrame(&r, x, y, w, h, 3);
  }
  text_centre(r, x + w / 2, y + h - 5, label);
  u8g2_SetDrawColor(&r, INK);
}

} // namespace

void draw_settings_screen(u8g2_t &renderer, const DisplayValues &values) {
  const auto *settings = std::get_if<SettingsCarousel>(&values.data);
  const SettingsCarousel empty_carousel;
  const SettingsCarousel &carousel = settings != nullptr ? *settings : empty_carousel;
  begin(renderer);
  const int w = width(renderer);
  title(renderer, carousel.group);
  char position[16];
  std::snprintf(position, sizeof(position), "%d / %d", carousel.position + 1, carousel.count);
  u8g2_SetFont(&renderer, u8g2_font_helvR08_tr);
  text_right(renderer, w - MARGIN, TITLE_BASE - 2, position);
  u8g2_DrawBox(&renderer, MARGIN, RULE_Y, w - 2 * MARGIN, 4);

  const int centre_x = MARGIN + SIDE_SLOT_W + SLOT_GAP;
  const int right_x = w - MARGIN - SIDE_SLOT_W;
  draw_slot(renderer, MARGIN, SIDE_SLOT_W, carousel.names[0], carousel.values[0], carousel.back[0],
            false);
  draw_slot(renderer, centre_x, right_x - SLOT_GAP - centre_x, carousel.names[1],
            carousel.values[1], carousel.back[1], true);
  draw_slot(renderer, right_x, SIDE_SLOT_W, carousel.names[2], carousel.values[2], carousel.back[2],
            false);
  pad_legend(renderer, "prev", "", "next");
}

void draw_touch_test_screen(u8g2_t &renderer, const DisplayValues &values) {
  const auto *data = std::get_if<TouchTestData>(&values.data);
  const TouchTestData empty;
  const TouchTestData &touch_test = data != nullptr ? *data : empty;
  begin(renderer);
  header(renderer, "Maintenance", "Touch test");
  static constexpr const char *PAD_NAMES[TouchTestData::PADS] = {"Left", "Middle", "Right"};
  constexpr int CELL_W = 76;
  constexpr int CELL_GAP = 6;
  const int x0 = (width(renderer) - TouchTestData::PADS * CELL_W - 2 * CELL_GAP) / 2;
  for (int i = 0; i < TouchTestData::PADS; ++i) {
    const int x = x0 + i * (CELL_W + CELL_GAP);
    u8g2_DrawRFrame(&renderer, x, 30, CELL_W, 66, 3);
    u8g2_SetFont(&renderer, u8g2_font_helvR08_tr);
    text_centre(renderer, x + CELL_W / 2, 44, PAD_NAMES[i]);
    char count[12];
    std::snprintf(count, sizeof(count), "%d", touch_test.counts[i]);
    u8g2_SetFont(&renderer, u8g2_font_logisoso24_tr);
    text_centre(renderer, x + CELL_W / 2, 84, count);
  }
  middle_legend(renderer, "hold to leave");
}

void draw_confirm_screen(u8g2_t &renderer, const DisplayValues &values) {
  const auto *data = std::get_if<ConfirmData>(&values.data);
  const ConfirmData empty;
  const ConfirmData &confirm = data != nullptr ? *data : empty;
  begin(renderer);
  const int w = width(renderer);
  header(renderer, confirm.group, confirm.item);
  u8g2_SetFont(&renderer, u8g2_font_helvB14_tf);
  text_centre(renderer, w / 2, 46, confirm.question);
  u8g2_SetFont(&renderer, u8g2_font_helvR08_tr);
  text_centre(renderer, w / 2, 62, confirm.detail);
  constexpr int BUTTON_W = 76;
  constexpr int BUTTON_H = 22;
  constexpr int BUTTON_Y = 74;
  constexpr int BUTTON_GAP = 20;
  answer_button(renderer, w / 2 - BUTTON_GAP / 2 - BUTTON_W, BUTTON_Y, BUTTON_W, BUTTON_H, "No",
                !confirm.yes);
  answer_button(renderer, w / 2 + BUTTON_GAP / 2, BUTTON_Y, BUTTON_W, BUTTON_H, "Yes", confirm.yes);
  pad_legend(renderer, "no", "confirm", "yes");
}
