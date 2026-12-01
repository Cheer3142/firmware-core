/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ui.h"

#include <cstdio>

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/task.h"

#include "epaper.h"
#include "frontlight.h"
#include "network.h"
#include "readings.h"
#include "settings.h"
#include "touch.h"
#include "ui_model.h"

static constexpr const char *TAG = "ui";

namespace {

using ui_model::Item;
using ui_model::Redraw;

constexpr int W = epaper::kWidth;
constexpr int H = epaper::kHeight;
constexpr int M = 4;           // side margin
constexpr int kTitleBase = 16; // title baseline
constexpr int kRuleY = 20;     // rule under the title (glance, System, Settings)
constexpr uint32_t kTaskStack = 6144;
constexpr uint32_t kIdleWaitMs = 1000;

const char *const kDegC = "\xc2\xb0"
                          "C";
const char *const kDegF = "\xc2\xb0"
                          "F";
const char *const kUgm3 = "\xc2\xb5g/m\xc2\xb3";

QueueHandle_t s_pads = nullptr;
ui_model::State s_state;
uint32_t s_shown_seq = 0;
int64_t s_last_data_us = 0;

u8g2_t *g() { return epaper::canvas(); }

int text_w(const char *s) { return u8g2_GetUTF8Width(g(), s); }

void text(int x, int base, const char *s) { u8g2_DrawUTF8(g(), x, base, s); }

void text_right(int right, int base, const char *s) { text(right - text_w(s), base, s); }

void text_centre(int cx, int base, const char *s) { text(cx - text_w(s) / 2, base, s); }

void box(int x, int y, int w, int h) { u8g2_DrawBox(g(), x, y, w, h); }

void frame2(int x, int y, int w, int h) {
  u8g2_DrawFrame(g(), x, y, w, h);
  u8g2_DrawFrame(g(), x + 1, y + 1, w - 2, h - 2);
}

void triangle_left(int x, int base) {
  u8g2_DrawTriangle(g(), x + 5, base - 8, x, base - 4, x + 5, base);
}

void triangle_right(int x, int base) {
  u8g2_DrawTriangle(g(), x, base - 8, x + 5, base - 4, x, base);
}

/* ------------------------------------------------------------------ Home */

// Position of the current Home view, centred at the top: one 8 px outlined
// square per view, the current one a filled bar twice as wide.
void view_marks(int top) {
  constexpr int kSize = 8;
  constexpr int kCurrentW = 2 * kSize;
  constexpr int kGap = 4;
  constexpr int kTotalW = (ui_model::kViewCount - 1) * (kSize + kGap) + kCurrentW;
  int x = (W - kTotalW) / 2;
  for (int i = 0; i < ui_model::kViewCount; ++i) {
    if (i == static_cast<int>(s_state.view)) {
      box(x, top, kCurrentW, kSize);
      x += kCurrentW + kGap;
    } else {
      u8g2_DrawFrame(g(), x, top, kSize, kSize);
      x += kSize + kGap;
    }
  }
}

constexpr int kMarksTop = 6; // view marks beside a 14 pt title

// Header behind a label. Light theme: a filled bar with the text in paper
// colour. Dark theme: only a 1 px rule along the bottom, so the inverted frame
// shows no white bar. The caller sets the draw colour back to 1.
void header_bar(int x, int y, int w, int h) {
  if (s_state.settings.dark) {
    box(x, y + h - 1, w, 1);
    return;
  }
  box(x, y, w, h);
  u8g2_SetDrawColor(g(), 0);
}

// Five cells across the full width, split by 2 px gaps: a 14 px header with
// the name and unit, the value centred below.
void reading_strip(int y, const Readings &r, bool fahrenheit) {
  char t[24] = "-", rh[16] = "-", hpa[16] = "-", voc[16] = "-", nox[16] = "-";
  if (r.th_ok) {
    const float temp = fahrenheit ? r.temp_c * 9.0f / 5.0f + 32.0f : r.temp_c;
    ui_model::format_temp(t, sizeof(t), temp);
    snprintf(rh, sizeof(rh), "%d", static_cast<int>(r.rh + 0.5f));
  }
  if (r.hpa_ok) {
    snprintf(hpa, sizeof(hpa), "%d", static_cast<int>(r.hpa + 0.5f));
  }
  if (r.voc_ok) {
    snprintf(voc, sizeof(voc), "%d", r.voc);
  }
  if (r.nox_ok) {
    snprintf(nox, sizeof(nox), "%d", r.nox);
  }
  char temp_label[16];
  snprintf(temp_label, sizeof(temp_label), "TEMP %s", fahrenheit ? kDegF : kDegC);
  const char *labels[5] = {temp_label, "RH %", "hPa", "VOC", "NOx"};
  const char *values[5] = {t, rh, hpa, voc, nox};
  constexpr int kCells = 5;
  constexpr int kGap = 2;
  constexpr int kHeaderH = 14;
  const int cell_w = (W - (kCells - 1) * kGap) / kCells;
  if (s_state.settings.dark) {
    box(0, y, W, 2); // top edge of the strip; light theme has the header bars
  }
  for (int i = 0; i < kCells; ++i) {
    const int x = i * (cell_w + kGap);
    const int w = i == kCells - 1 ? W - x : cell_w;
    const int cx = x + w / 2;
    header_bar(x, y, w, kHeaderH);
    u8g2_SetFont(g(), u8g2_font_helvB08_tf);
    text_centre(cx, y + 11, labels[i]);
    u8g2_SetDrawColor(g(), 1);
    if (i > 0) {
      box(x - kGap, y + kHeaderH, kGap, H - y - kHeaderH);
    }
    u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
    text_centre(cx, H - 5, values[i]);
  }
}

// CO2 or PM2.5 column: header (name left, unit right) and the figure centred
// below.
void figure_column(int x, int y, int w, int h, const char *label, const char *unit, bool present,
                   bool ok, int value) {
  constexpr int kHeaderH = 16;
  header_bar(x, y, w, kHeaderH);
  u8g2_SetFont(g(), u8g2_font_helvB12_tf);
  text(x + 4, y + 13, label);
  if (present) {
    u8g2_SetFont(g(), u8g2_font_helvB08_tf);
    text_right(x + w - 4, y + 12, unit);
  }
  u8g2_SetDrawColor(g(), 1);
  const int cx = x + w / 2;
  if (!present) {
    u8g2_SetFont(g(), u8g2_font_helvB12_tf);
    text_centre(cx, y + 42, "not found");
    return;
  }
  char v[16] = "-";
  if (ok) {
    snprintf(v, sizeof(v), "%d", value);
  }
  u8g2_SetFont(g(), u8g2_font_logisoso38_tn);
  text_centre(cx, y + h - 5, v);
}

// Summary: small title row, CO2 and PM2.5 side by side with equal weight,
// then the five other readings. Levels and advice live on the glance views.
void draw_summary(const Readings &r) {
  constexpr int kTitleRowH = 13;
  constexpr int kFiguresY = kTitleRowH + 2;
  constexpr int kFiguresH = 62;
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  text(M, 10, "ONE Gen 10");
  view_marks(2);
  box(0, kTitleRowH, W, 2);

  const int half = (W - 2) / 2;
  figure_column(0, kFiguresY, half, kFiguresH, "CO2", "ppm", r.co2_present, r.co2_ok, r.co2);
  figure_column(half + 2, kFiguresY, W - half - 2, kFiguresH, "PM2.5", kUgm3, r.pm_present, r.pm_ok,
                static_cast<int>(r.pm25 + 0.5f));
  box(half, kFiguresY + 16, 2, kFiguresH - 16);
  reading_strip(kFiguresY + kFiguresH + 1, r, s_state.settings.fahrenheit);
}

// One reading, centred, large enough to read across the room, with its level
// name in a foot band.
void draw_glance(const char *label, const char *unit, bool present, bool ok, int value,
                 const char *band) {
  u8g2_SetFont(g(), u8g2_font_helvB14_tf);
  text(M, kTitleBase, label);
  view_marks(kMarksTop);
  box(M, kRuleY, W - 2 * M, 4);

  constexpr int kFootY = 99;
  constexpr int kValueBase = 86;
  const int cx = W / 2;
  if (!present) {
    u8g2_SetFont(g(), u8g2_font_helvB14_tf);
    text_centre(cx, 66, "Sensor not found");
    box(M, kFootY, W - 2 * M, 2);
    return;
  }
  char v[16] = "-";
  if (ok) {
    snprintf(v, sizeof(v), "%d", value);
  }
  constexpr int kUnitGap = 5;
  u8g2_SetFont(g(), u8g2_font_helvB14_tf);
  const int unit_w = text_w(unit);
  u8g2_SetFont(g(), u8g2_font_logisoso50_tn);
  const int value_w = text_w(v);
  const int x = cx - (value_w + kUnitGap + unit_w) / 2;
  text(x, kValueBase, v);
  u8g2_SetFont(g(), u8g2_font_helvB14_tf);
  text(x + value_w + kUnitGap, kValueBase, unit);

  if (!ok) {
    box(M, kFootY, W - 2 * M, 2);
  } else {
    // Light theme: filled foot band, level name in paper colour. Dark theme:
    // a rule above the level name, no band.
    if (s_state.settings.dark) {
      box(M, kFootY, W - 2 * M, 2);
    } else {
      box(0, kFootY, W, H - kFootY);
      u8g2_SetDrawColor(g(), 0);
    }
    char upper[16];
    int i = 0;
    for (; band[i] != '\0' && i < static_cast<int>(sizeof(upper)) - 1; ++i) {
      upper[i] = (band[i] >= 'a' && band[i] <= 'z') ? static_cast<char>(band[i] - 32) : band[i];
    }
    upper[i] = '\0';
    u8g2_SetFont(g(), u8g2_font_helvB12_tf);
    text_centre(cx, H - 6, upper);
  }
  u8g2_SetDrawColor(g(), 1);
}

void format_uptime(char *out, size_t len) {
  const int64_t min = esp_timer_get_time() / 60000000;
  const long long days = min / (24 * 60);
  const long long hours = (min / 60) % 24;
  const long long mins = min % 60;
  if (days > 0) {
    snprintf(out, len, "%lld d %lld h", days, hours);
  } else if (hours > 0) {
    snprintf(out, len, "%lld h %02lld min", hours, mins);
  } else {
    snprintf(out, len, "%lld min", mins);
  }
}

// Connection and uptime, each as a small centred label over a centred value.
void draw_system() {
  u8g2_SetFont(g(), u8g2_font_helvB14_tf);
  text(M, kTitleBase, "System");
  view_marks(kMarksTop);
  box(M, kRuleY, W - 2 * M, 4);

  const NetworkStatus net = network_status();
  const char *net_label = net.kind == NetworkStatus::Kind::Wifi       ? "WIFI"
                          : net.kind == NetworkStatus::Kind::Cellular ? "CELLULAR"
                                                                      : "NETWORK";
  const char *net_value = net.connected ? net.name : "Not connected";
  char uptime[32];
  format_uptime(uptime, sizeof(uptime));

  const int cx = W / 2;
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  text_centre(cx, 39, net_label);
  text_centre(cx, 77, "UPTIME");
  u8g2_SetFont(g(), u8g2_font_helvB14_tf);
  text_centre(cx, 57, net_value);
  text_centre(cx, 95, uptime);
  box(cx - 60, 64, 120, 2);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_centre(cx, H - 6, esp_app_get_description()->version);
}

void draw_home(const Readings &r) {
  switch (s_state.view) {
  case ui_model::View::Co2: {
    const int step = r.co2_ok ? ui_model::co2_step(r.co2) : 0;
    draw_glance("CO2", "ppm", r.co2_present, r.co2_ok, r.co2, ui_model::co2_band_name(step));
    break;
  }
  case ui_model::View::Pm25: {
    const int step = r.pm_ok ? ui_model::pm25_step(r.pm25) : 0;
    draw_glance("PM2.5", kUgm3, r.pm_present, r.pm_ok, static_cast<int>(r.pm25 + 0.5f),
                ui_model::pm25_band_name(step));
    break;
  }
  case ui_model::View::System:
    draw_system();
    break;
  default:
    draw_summary(r);
    break;
  }
}

/* -------------------------------------------------------------- Settings */

void draw_slot(int x, int w, int item_index, bool centre) {
  constexpr int kTop = 30;
  constexpr int kSlotH = 68;
  const Item item = static_cast<Item>(item_index);
  if (centre) {
    box(x, kTop, w, kSlotH);
    u8g2_SetDrawColor(g(), 0);
  } else {
    frame2(x, kTop, w, kSlotH);
  }
  const int cx = x + w / 2;
  u8g2_SetFont(g(), centre ? u8g2_font_helvB08_tf : u8g2_font_helvR08_tr);
  text_centre(cx, kTop + 19, ui_model::item_name(item));
  u8g2_SetFont(g(), centre ? u8g2_font_helvB14_tf : u8g2_font_helvB12_tf);
  text_centre(cx, kTop + (centre ? 52 : 48), ui_model::item_value(item, s_state.settings));
  u8g2_SetDrawColor(g(), 1);
}

void draw_settings() {
  u8g2_SetFont(g(), u8g2_font_helvB14_tf);
  text(M, kTitleBase, "Settings");
  char pos[24];
  snprintf(pos, sizeof(pos), "%d / %d", s_state.item + 1, ui_model::kItemCount);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_right(W - M, kTitleBase - 2, pos);
  box(M, kRuleY, W - 2 * M, 4);

  draw_slot(M, 64, ui_model::wrap(s_state.item, -1), false);
  draw_slot(72, 106, s_state.item, true);
  draw_slot(182, W - M - 182, ui_model::wrap(s_state.item, 1), false);

  constexpr int kLegendBase = 116;
  triangle_left(M, kLegendBase);
  triangle_right(M + 9, kLegendBase);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text(M + 19, kLegendBase, "scroll");
  u8g2_DrawDisc(g(), W / 2 + 18, kLegendBase - 4, 3, U8G2_DRAW_ALL);
  text(W / 2 + 26, kLegendBase, s_state.item == 0 ? "go home" : "change");
}

/* ------------------------------------------------------------------ loop */

void render(Redraw redraw) {
  epaper::Refresh mode = epaper::Refresh::Partial;
  if (redraw == Redraw::Full) {
    mode = epaper::Refresh::Full;
  } else if (redraw == Redraw::Fast) {
    mode = epaper::Refresh::Fast;
  }
  u8g2_ClearBuffer(g());
  u8g2_SetDrawColor(g(), 1);
  if (s_state.screen == ui_model::Screen::Home) {
    const Readings r = readings_get();
    s_shown_seq = r.seq;
    s_last_data_us = esp_timer_get_time();
    draw_home(r);
  } else {
    draw_settings();
  }
  epaper::show(mode, s_state.settings.dark);
}

Redraw stronger(Redraw a, Redraw b) {
  return static_cast<uint8_t>(a) > static_cast<uint8_t>(b) ? a : b;
}

ui_model::Input to_input(Pad pad) {
  switch (pad) {
  case Pad::Left:
    return ui_model::Input::Left;
  case Pad::Right:
    return ui_model::Input::Right;
  default:
    return ui_model::Input::Middle;
  }
}

// Applies one press plus any that queued up meanwhile, so quick presses
// during a refresh end in one repaint.
Redraw apply_presses(Pad first) {
  Redraw redraw = Redraw::None;
  bool changed = false;
  Pad pad = first;
  do {
    const ui_model::Result r = ui_model::handle(s_state, to_input(pad));
    redraw = stronger(redraw, r.redraw);
    changed = changed || r.settings_changed;
  } while (xQueueReceive(s_pads, &pad, 0) == pdTRUE);
  if (changed) {
    frontlight_set(s_state.settings.frontlight);
    settings_save(s_state.settings);
  }
  return redraw;
}

bool data_due() {
  if (s_state.screen != ui_model::Screen::Home || readings_get().seq == s_shown_seq) {
    return false;
  }
  const int64_t interval_us =
      static_cast<int64_t>(kRefreshSeconds[s_state.settings.refresh_idx]) * 1000000;
  return esp_timer_get_time() - s_last_data_us >= interval_us;
}

void ui_task(void *) {
  render(Redraw::Full);
  while (true) {
    Pad pad;
    if (s_pads != nullptr && xQueueReceive(s_pads, &pad, pdMS_TO_TICKS(kIdleWaitMs)) == pdTRUE) {
      const Redraw redraw = apply_presses(pad);
      if (redraw != Redraw::None) {
        render(redraw);
      }
      continue;
    }
    if (s_pads == nullptr) {
      vTaskDelay(pdMS_TO_TICKS(kIdleWaitMs));
    }
    if (data_due()) {
      render(Redraw::Partial);
    }
  }
}

} // namespace

void ui_start(QueueHandle_t pads) {
  s_pads = pads;
  s_state.settings = settings_load();
  frontlight_set(s_state.settings.frontlight);
  if (!epaper::init()) {
    ESP_LOGE(TAG, "e-paper init failed, UI not started");
    return;
  }
  xTaskCreate(ui_task, "ui", kTaskStack, nullptr, 5, nullptr);
}
