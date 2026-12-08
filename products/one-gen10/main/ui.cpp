/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ui.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/task.h"

#include "board_config.h"
#include "clock.h"
#include "epaper.h"
#include "faces.h"
#include "frontlight.h"
#include "led_bar.h"
#include "network.h"
#include "ota.h"
#include "readings.h"
#include "sensors.h"
#include "settings.h"
#include "touch.h"
#include "trend.h"
#include "ui_model.h"
#include "wifi_sta.h"

#include "air_quality.h"
#include "services/provisioning_qr.h"

static constexpr const char *TAG = "ui";

namespace {

using ui_model::Item;
using ui_model::Redraw;

constexpr int W = epaper::kWidth;
constexpr int H = epaper::kHeight;
constexpr int M = 4;           // side margin
constexpr int kTitleBase = 16; // title baseline
constexpr int kRuleY = 20;     // rule under the Settings and WiFi setup titles
constexpr uint32_t kTaskStack = 6144;
constexpr uint32_t kLedTaskStack = 3072;
constexpr uint32_t kIdleWaitMs = 1000;
// Shorter wait on the Status page, so its countdown shows every second.
constexpr uint32_t kStatusWaitMs = 250;

const char *const kDegC = "\xc2\xb0"
                          "C";
const char *const kDegF = "\xc2\xb0"
                          "F";
const char *const kUgm3 = "\xc2\xb5g/m\xc2\xb3";

// PM2.5 in the unit chosen in Settings: ug/m3 or US AQI.
bool pm_aqi();
const char *pm_unit() { return pm_aqi() ? "AQI" : kUgm3; }
int pm_shown(float ugm3) {
  return pm_aqi() ? air_quality::pm25_to_us_aqi(ugm3) : static_cast<int>(ugm3 + 0.5f);
}

// A stored plot value in the unit shown: US AQI for PM2.5 when aqi, else
// value * scale + offset.
float to_plot(float v, float scale, float offset, bool aqi) {
  return aqi ? static_cast<float>(air_quality::pm25_to_us_aqi(v)) : v * scale + offset;
}

QueueHandle_t s_pads = nullptr;
ui_model::State s_state;

bool pm_aqi() { return s_state.settings.us_aqi; }
uint32_t s_shown_seq = 0;
PortalState s_portal_shown = PortalState::Off;
bool s_switching_shown = false;
// Connection shown in the Home header.
struct NetShown {
  NetState state = NetState::Starting;
  bool cellular = false;
  bool operator!=(const NetShown &o) const { return state != o.state || cellular != o.cellular; }
};
NetShown s_net_shown;

NetShown net_shown_now() {
  const NetworkStatus net = network_status();
  return {net.state, net.kind == NetworkStatus::Kind::Cellular};
}
ui_model::AlertState s_alert;                   // CO2 / PM2.5 alert grades last drawn
constexpr int64_t kAlertFlashUs = 10 * 1000000; // figure flashing after a rise
constexpr int64_t kAlertBlinkUs = 600 * 1000;   // time per inverted or normal phase

// Area of the CO2 (0) and PM2.5 (1) figure in the frame last drawn; w = 0
// when the view does not show it.
struct Rect {
  int x, y, w, h;
};
Rect s_figure_rect[2];

void set_figure_rect(int index, int x, int y, int w, int h) { s_figure_rect[index] = {x, y, w, h}; }
int64_t s_last_data_us = 0;
char s_serial[13] = "";
int s_iaqs_slot = -1; // Summary slot of the GO IAQS score, kept for ties

// Plot data for every span, fed from new readings by update_trends().
enum Metric { kCo2, kPm25, kTempC, kRh, kMetricCount };
Trend s_trends[kMetricCount][kSpanCount];
int64_t s_bucket_end_us[kSpanCount] = {};
uint32_t s_trend_seq = 0;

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

// Chevrons 2 px thick, h px tall, standing on `base`, kChevronW px wide.
constexpr int kChevronW = 5;

void chevron_right(int x, int base, int h) {
  for (int dx = 0; dx < 2; ++dx) {
    u8g2_DrawLine(g(), x + dx, base - h, x + dx + h / 2, base - h / 2);
    u8g2_DrawLine(g(), x + dx + h / 2, base - h / 2, x + dx, base);
  }
}

void chevron_left(int x, int base, int h) {
  for (int dx = 0; dx < 2; ++dx) {
    u8g2_DrawLine(g(), x + dx + h / 2, base - h, x + dx, base - h / 2);
    u8g2_DrawLine(g(), x + dx, base - h / 2, x + dx + h / 2, base);
  }
}

/* ------------------------------------------------------------------ Home */

// Position of the current Home view, centred at the top: one 8 px outlined
// square per view shown, the current one a filled bar twice as wide.
void view_marks(int top) {
  constexpr int kSize = 8;
  constexpr int kCurrentW = 2 * kSize;
  constexpr int kGap = 4;
  int shown = 0;
  for (int i = 0; i < ui_model::kViewCount; ++i) {
    shown += ui_model::view_shown(static_cast<ui_model::View>(i), s_state.settings) ? 1 : 0;
  }
  const int total_w = (shown - 1) * (kSize + kGap) + kCurrentW;
  int x = (W - total_w) / 2;
  for (int i = 0; i < ui_model::kViewCount; ++i) {
    if (!ui_model::view_shown(static_cast<ui_model::View>(i), s_state.settings)) {
      continue;
    }
    if (i == static_cast<int>(s_state.view)) {
      box(x, top, kCurrentW, kSize);
      x += kCurrentW + kGap;
    } else {
      u8g2_DrawFrame(g(), x, top, kSize, kSize);
      x += kSize + kGap;
    }
  }
}

constexpr int kHomeTop = 15; // first row below the rule

// Connection icons for the Home top row (XBM, 14 px wide).
constexpr int kNetIconW = 14;
// WiFi and server reached, 14x11: three arcs of even weight and a dot.
constexpr uint8_t kWifiBits[] = {
    0xf8, 0x07, 0x0e, 0x1c, 0x03, 0x30, 0xe0, 0x01, 0x38, 0x07, 0x0c,
    0x0c, 0xe0, 0x01, 0x10, 0x02, 0x00, 0x00, 0xc0, 0x00, 0xc0, 0x00,
};
// No WiFi, 14x11: the same arcs cut by an exclamation mark.
constexpr uint8_t kWifiIssueBits[] = {
    0xd8, 0x06, 0xce, 0x1c, 0xc3, 0x30, 0xc0, 0x00, 0xd8, 0x06, 0xcc,
    0x0c, 0xc0, 0x00, 0xd0, 0x02, 0x00, 0x00, 0xc0, 0x00, 0xc0, 0x00,
};
// Cloud reached, 14x11.
constexpr uint8_t kCloudBits[] = {
    0x70, 0x00, 0x88, 0x00, 0x04, 0x01, 0x04, 0x0f, 0x02, 0x10, 0x01,
    0x20, 0x01, 0x20, 0x01, 0x20, 0x02, 0x10, 0xfc, 0x0f, 0x00, 0x00,
};
// Offline mode (aeroplane), 14x10.
constexpr uint8_t kOfflineBits[] = {
    0x10, 0x00, 0x30, 0x00, 0x62, 0x00, 0xe6, 0x00, 0xfe, 0x1f,
    0xfe, 0x1f, 0xe6, 0x00, 0x62, 0x00, 0x30, 0x00, 0x10, 0x00,
};
// Cellular connection working (signal bars), 14x11.
constexpr uint8_t kCellularBits[] = {
    0x00, 0x30, 0x00, 0x30, 0x00, 0x30, 0x00, 0x33, 0x00, 0x33, 0x00,
    0x33, 0x30, 0x33, 0x30, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33,
};

// Text at the right of the Home top row for a state that needs attention;
// nullptr for the others.
const char *net_status_text(NetState state) {
  switch (state) {
  case NetState::NoWifi:
    return "No WiFi";
  case NetState::ServerLost:
    return "Server lost";
  case NetState::NotRegistered:
    return "Not registered";
  case NetState::CloudOff:
    return "Cloud off";
  case NetState::Offline:
    return "Offline";
  default:
    return nullptr;
  }
}

// Top row of a Home view: the link icon (WiFi, cellular or offline) and the
// cloud icon at the left, the view marks, a status text at the right, and a
// full-width rule.
void home_header() {
  view_marks(2);
  box(0, kHomeTop - 2, W, 2);
  const NetState state = s_net_shown.state;
  const bool cellular = s_net_shown.cellular;
  const uint8_t *link = nullptr;
  int link_h = 11;
  if (state == NetState::Offline) {
    link = kOfflineBits;
    link_h = 10;
  } else if (state == NetState::NoWifi) {
    link = kWifiIssueBits; // no WiFi, or no cellular
  } else if (state != NetState::Starting) {
    link = cellular ? kCellularBits : kWifiBits;
  }
  if (link != nullptr) {
    u8g2_DrawXBM(g(), M, 1, kNetIconW, link_h, link);
  }
  if (state == NetState::Ok) {
    u8g2_DrawXBM(g(), M + kNetIconW + 4, 1, kNetIconW, 11, kCloudBits);
  }
  const char *status = net_status_text(state);
  if (status != nullptr) {
    u8g2_SetFont(g(), u8g2_font_helvR08_tr);
    text_right(W - M, 10, status);
  }
}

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

constexpr int kColumnHeaderH = 19; // summary CO2 / PM2.5 header

// Five cells across the full width, split by 2 px gaps: a 14 px header with
// the name and unit, the value centred below. With `moved` 0 (CO2) or 1
// (PM2.5) that reading takes the place of VOC and NOx, in four cells.
void reading_strip(int y, const Readings &r, bool fahrenheit, int moved = -1) {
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
  const int kCells = moved >= 0 ? 4 : 5;
  constexpr int kGap = 2;
  constexpr int kHeaderH = 14;
  const int cell_w = (W - (kCells - 1) * kGap) / kCells;
  char moved_label[24];
  char moved_value[16] = "-";
  if (moved == 0) {
    snprintf(moved_label, sizeof(moved_label), "CO2 ppm");
    if (r.co2_ok) {
      snprintf(moved_value, sizeof(moved_value), "%d", r.co2);
    }
  } else if (moved == 1) {
    snprintf(moved_label, sizeof(moved_label), "PM2.5 %s", pm_unit());
    u8g2_SetFont(g(), u8g2_font_helvB08_tf);
    if (text_w(moved_label) > W - 3 * (cell_w + kGap) - 4) {
      snprintf(moved_label, sizeof(moved_label), "PM2.5");
    }
    if (r.pm_ok) {
      snprintf(moved_value, sizeof(moved_value), "%d", pm_shown(r.pm25));
    }
  }
  if (moved >= 0) {
    labels[3] = moved_label;
    values[3] = moved_value;
    const int mx = 3 * (cell_w + kGap);
    set_figure_rect(moved, mx, y + kHeaderH, W - mx, H - y - kHeaderH);
  }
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

// CO2 or PM2.5 column: header (name in Logisoso left, unit right) and the
// figure centred below.
void figure_column(int x, int y, int w, int h, const char *label, const char *unit, bool present,
                   bool ok, int value) {
  header_bar(x, y, w, kColumnHeaderH);
  u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
  text(x + 4, y + 17, label);
  if (present) {
    u8g2_SetFont(g(), u8g2_font_helvB08_tf);
    text_right(x + w - 4, y + 14, unit);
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
  text_centre(cx, y + h - 3, v);
}

// Summary slot of the GO IAQS score (see goiaqs_summary_slot), -1 unless
// the LED bar shows GO IAQS and there is a score; *score receives it.
int summary_iaqs(const Readings &r, int *score) {
  *score = -1;
  if (s_state.settings.led_mode != kLedModeGoIaqs) {
    s_iaqs_slot = -1;
    return -1;
  }
  const int subs[2] = {r.pm_ok ? ui_model::goiaqs_pm25(r.pm25) : -1,
                       r.co2_ok ? ui_model::goiaqs_co2(r.co2) : -1};
  *score = ui_model::goiaqs_score(subs, 2);
  s_iaqs_slot = *score >= 0 ? ui_model::goiaqs_summary_slot(subs[0], subs[1], s_iaqs_slot) : -1;
  return s_iaqs_slot;
}

// Category of a score in capitals ("MODERATE").
void iaqs_category_text(char *out, size_t n, int score) {
  const char *cat = ui_model::goiaqs_category(score);
  size_t i = 0;
  for (; cat[i] != '\0' && i + 1 < n; ++i) {
    out[i] = (cat[i] >= 'a' && cat[i] <= 'z') ? static_cast<char>(cat[i] - 32) : cat[i];
  }
  out[i] = '\0';
}

// GO IAQS score (38 px) followed by its letter in 24 px, "6(B)", centred on
// cx with the baseline at base.
void iaqs_figure(int cx, int base, int score) {
  char v[12];
  snprintf(v, sizeof(v), "%d", score);
  char letter[4];
  snprintf(letter, sizeof(letter), "(%c)", ui_model::goiaqs_letter(score));
  u8g2_SetFont(g(), u8g2_font_logisoso24_tr);
  const int letter_w = text_w(letter);
  u8g2_SetFont(g(), u8g2_font_logisoso38_tn);
  const int v_w = text_w(v);
  const int x = cx - (v_w + 2 + letter_w) / 2;
  text(x, base, v);
  u8g2_SetFont(g(), u8g2_font_logisoso24_tr);
  text(x + v_w + 2, base, letter);
}

// GO IAQS column on Summary, laid out like figure_column: the category in
// place of the name in the header, the score and letter below.
void iaqs_column(int x, int y, int w, int h, int score) {
  header_bar(x, y, w, kColumnHeaderH);
  char cat[16];
  iaqs_category_text(cat, sizeof(cat), score);
  u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
  text(x + 4, y + 17, cat);
  u8g2_SetDrawColor(g(), 1);
  iaqs_figure(x + w / 2, y + h - 3, score);
}

// Summary: view marks row, CO2 and PM2.5 side by side with equal weight,
// then the five other readings. Levels and advice live on the glance views.
// While the LED bar shows GO IAQS, the score takes the column of the better
// reading, which moves to the strip in place of VOC and NOx.
void draw_summary(const Readings &r) {
  constexpr int kFiguresY = kHomeTop;
  constexpr int kFiguresH = 62;
  home_header();

  int score = -1;
  const int slot = summary_iaqs(r, &score);
  const int half = (W - 2) / 2;
  const int col_x[2] = {0, half + 2};
  const int col_w[2] = {half, W - half - 2};
  for (int i = 0; i < 2; ++i) {
    if (i == slot) {
      iaqs_column(col_x[i], kFiguresY, col_w[i], kFiguresH, score);
      continue;
    }
    set_figure_rect(i, col_x[i], kFiguresY + kColumnHeaderH, col_w[i], kFiguresH - kColumnHeaderH);
    if (i == 0) {
      figure_column(col_x[i], kFiguresY, col_w[i], kFiguresH, "CO2", "ppm", r.co2_present,
                    r.co2_ok, r.co2);
    } else {
      figure_column(col_x[i], kFiguresY, col_w[i], kFiguresH, "PM2.5", pm_unit(), r.pm_present,
                    r.pm_ok, pm_shown(r.pm25));
    }
  }
  box(half, kFiguresY + kColumnHeaderH, 2, kFiguresH - kColumnHeaderH);
  reading_strip(kFiguresY + kFiguresH + 1, r, s_state.settings.fahrenheit, slot);
}

// One reading, large enough to read across the room: name (Logisoso) and unit
// at the left, the figure beside them in the largest size that fits, the
// level name in a foot band, centred under the figure.
// Minimal glance: the level's face on the left in place of the level name;
// on the right the name and unit, and the figure below them at 50 px.
void draw_glance_minimal(const char *label, const char *unit, bool present, bool ok, int value,
                         int face) {
  home_header();
  constexpr int kFaceCy = kHomeTop + (H - kHomeTop) / 2;
  constexpr int kAreaX = M + kFaceSize + 6;
  constexpr int kAreaW = W - M - kAreaX;
  constexpr int kAreaCx = kAreaX + kAreaW / 2;
  constexpr int kNameBase = kHomeTop + 22;
  constexpr int kValueBase = kFaceCy + 34;
  constexpr int kFitMargin = 6; // Logisoso glyphs reach past their advance width

  u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
  const int name_w = text_w(label);
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  const int unit_w = text_w(unit);
  const int name_x = kAreaCx - (name_w + 4 + unit_w) / 2;
  text(name_x + name_w + 4, kNameBase, unit);
  u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
  text(name_x, kNameBase, label);

  if (!present) {
    u8g2_SetFont(g(), u8g2_font_helvB14_tr);
    text_centre(kAreaCx, kFaceCy + 7, "Sensor not found");
    return;
  }
  if (ok && face >= 0) {
    draw_face(g(), M + kFaceSize / 2, kFaceCy, face);
  }
  char v[16] = "-";
  if (ok) {
    snprintf(v, sizeof(v), "%d", value);
  }
  // 50 px for every figure; 38 px when it does not fit (five digits).
  u8g2_SetFont(g(), u8g2_font_logisoso50_tn);
  if (text_w(v) + kFitMargin > kAreaW) {
    u8g2_SetFont(g(), u8g2_font_logisoso38_tn);
  }
  text_centre(kAreaCx, kValueBase, v);
}

void draw_glance(const char *label, const char *unit, bool present, bool ok, int value,
                 const char *band) {
  home_header();

  constexpr int kFootY = 99;
  constexpr int kValueBase = 92;
  constexpr int kLabelBase = 58; // name top level with the top of a 58 px figure
  u8g2_SetFont(g(), u8g2_font_logisoso24_tr);
  const int label_w = text_w(label);
  text(M, kLabelBase, label);
  u8g2_SetFont(g(), u8g2_font_helvB12_tf);
  const int unit_w = text_w(unit);
  text(M, kValueBase, unit);

  const int area_x = M + (label_w > unit_w ? label_w : unit_w) + 8;
  const int area_w = W - M - area_x;
  const int area_cx = area_x + area_w / 2;
  if (!present) {
    u8g2_SetFont(g(), u8g2_font_helvB14_tr);
    text_centre(area_cx, 66, "Sensor not found");
    box(M, kFootY, W - 2 * M, 2);
    return;
  }
  char v[16] = "-";
  if (ok) {
    snprintf(v, sizeof(v), "%d", value);
  }
  const uint8_t *const sizes[] = {u8g2_font_logisoso58_tn, u8g2_font_logisoso50_tn};
  for (const uint8_t *font : sizes) {
    u8g2_SetFont(g(), font);
    if (text_w(v) <= area_w) {
      break;
    }
  }
  text_centre(area_cx, kValueBase, v);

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
    text_centre(area_cx, H - 6, upper);
  }
  u8g2_SetDrawColor(g(), 1);
}

// Writes a plot value in the shown unit: one decimal for temperature,
// otherwise a whole number.
void format_plot_value(char *out, size_t len, float v, bool temperature) {
  if (temperature) {
    ui_model::format_temp(out, len, v);
  } else {
    snprintf(out, len, "%.0f", static_cast<double>(v));
  }
}

// X axis of a plot span before the clock is known: tick count and the label
// under each tick (nullptr for none), oldest first.
struct SpanAxis {
  int ticks;
  const char *labels[8];
};
constexpr SpanAxis kSpanAxes[kSpanCount] = {
    {5, {"-1 h", "-45 min", "-30 min", "-15 min", "now"}},
    {5, {"-24 h", "-18 h", "-12 h", "-6 h", "now"}},
    {8, {"-7 d", nullptr, "-5 d", nullptr, "-3 d", nullptr, "-1 d", "now"}},
};

// Highest and lowest points of a plotted line (x < 0: none).
struct PlotExtremes {
  int max_x = -1, max_y = 0, min_x = -1, min_y = 0;
  float max_v = 0, min_v = 0;
};

// Draws the points of t as a line `thick` px thick (2 or 3), the newest at x1 and the others
// x_step apart to its left; a value v (after to_plot) sits at bottom - (v - axis_lo) * y_scale.
// A point after a gap starts with a square.
PlotExtremes plot_line(const Trend &t, int x1, float x_step, int bottom, float axis_lo,
                       float y_scale, int thick, float scale, float offset, bool aqi) {
  PlotExtremes e;
  const int n = t.size();
  bool have_prev = false;
  int px = 0, py = 0;
  for (int i = 0; i < n; ++i) {
    float v;
    if (!t.at(i, v)) {
      have_prev = false;
      continue;
    }
    v = to_plot(v, scale, offset, aqi);
    const int x = x1 - static_cast<int>((n - 1 - i) * x_step + 0.5f);
    const int y = bottom - static_cast<int>((v - axis_lo) * y_scale + 0.5f);
    if (have_prev) {
      for (int d = -1; d <= thick - 2; ++d) {
        u8g2_DrawLine(g(), px, py + d, x, y + d);
      }
    } else {
      box(x - (thick - 2), y - 1, thick, thick);
    }
    if (e.max_x < 0 || v > e.max_v) {
      e.max_v = v, e.max_x = x, e.max_y = y;
    }
    if (e.min_x < 0 || v < e.min_v) {
      e.min_v = v, e.min_x = x, e.min_y = y;
    }
    have_prev = true;
    px = x;
    py = y;
  }
  return e;
}

// "Collecting data" centred on (cx, cy), for a plot with no points yet.
void collecting_data(int cx, int cy) {
  u8g2_SetFont(g(), u8g2_font_helvB12_tf);
  text_centre(cx, cy + 5, "Collecting data");
}

// One reading over the chosen span. Top row: name, (min max) of the span,
// current value and unit. When the row is too wide the name falls back to
// short_label, then the brackets drop their words, then they are left out.
// Below: the line with the axis limits on the left and time ticks along the
// bottom. scale and offset, or aqi for PM2.5 as US AQI, convert stored
// values to the shown unit.
void draw_trend(const char *label, const char *short_label, const char *unit, const char *current,
                const Trend &t, float step, bool temperature = false, float scale = 1.0f,
                float offset = 0.0f, bool aqi = false) {
  home_header();
  constexpr int kLabelBase = kHomeTop + 18;
  float lo = 0;
  float hi = 0;
  const bool have_data = t.range(lo, hi);
  lo = to_plot(lo, scale, offset, aqi);
  hi = to_plot(hi, scale, offset, aqi);

  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  const int unit_w = text_w(unit);
  text_right(W - M, kLabelBase, unit);
  u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
  const int current_w = text_w(current);
  text_right(W - M - unit_w - 3, kLabelBase, current);
  // Width left for the name, the brackets and the gaps around them.
  const int room = W - 2 * M - unit_w - 3 - current_w - 6 - 4;

  char stats[2][40] = {"", ""};
  if (have_data) {
    char a[12], b[12];
    format_plot_value(a, sizeof(a), lo, temperature);
    format_plot_value(b, sizeof(b), hi, temperature);
    snprintf(stats[0], sizeof(stats[0]), "(min %s max %s)", a, b);
    snprintf(stats[1], sizeof(stats[1]), "(%s-%s)", a, b);
  }
  u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
  const int label_w = text_w(label);
  const int short_w = text_w(short_label);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  const int stats_w[2] = {text_w(stats[0]), text_w(stats[1])};
  const char *name = short_label;
  int name_w = short_w;
  const char *shown = nullptr;
  if (label_w + stats_w[0] <= room) {
    name = label;
    name_w = label_w;
    shown = stats[0];
  } else if (short_w + stats_w[0] <= room) {
    shown = stats[0];
  } else if (short_w + stats_w[1] <= room) {
    shown = stats[1];
  }
  u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
  text(M, kLabelBase, name);
  if (shown != nullptr) {
    u8g2_SetFont(g(), u8g2_font_helvR08_tr);
    text(M + name_w + 4, kLabelBase, shown);
  }

  constexpr int kX0 = 30;
  constexpr int kX1 = W - M - 1;
  constexpr int kY0 = kLabelBase + 6;
  constexpr int kY1 = 109; // axis 2 px above the time labels
  u8g2_DrawVLine(g(), kX0, kY0, kY1 - kY0 + 1);
  u8g2_DrawHLine(g(), kX0, kY1, kX1 - kX0 + 1);
  for (int x = kX0 + 4; x <= kX1; x += 4) {
    u8g2_DrawPixel(g(), x, kY0);
    u8g2_DrawPixel(g(), x, (kY0 + kY1) / 2);
  }
  // Time axis: clock time once SNTP has synced (ticks on clock boundaries,
  // labels that would run off the plot or into "now" are left out),
  // otherwise time before now at fixed fractions of the span.
  auto tick_mark = [&](int x) {
    u8g2_DrawVLine(g(), x, kY1 - 3, 3);
    for (int y = kY0 + 4; y < kY1 - 3; y += 4) {
      u8g2_DrawPixel(g(), x, y);
    }
  };
  const int span = s_state.settings.span_idx % kSpanCount;
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  int64_t now_local = 0;
  if (clock_now_local(now_local)) {
    const int now_w = text_w("now");
    text_right(kX1, H - 2, "now");
    const int step = ui_model::clock_tick_step(span);
    int64_t ticks[8];
    const int n = ui_model::clock_ticks(now_local, static_cast<int>(kSpanSeconds[span]), step,
                                        ticks, 8);
    for (int i = 0; i < n; ++i) {
      const int x = kX1 - static_cast<int>((now_local - ticks[i]) * (kX1 - kX0) /
                                           static_cast<int64_t>(kSpanSeconds[span]));
      if (x <= kX0 || x >= kX1) {
        continue;
      }
      tick_mark(x);
      char tick_label[8];
      ui_model::clock_tick_label(tick_label, sizeof(tick_label), ticks[i], step);
      const int w = text_w(tick_label);
      const int lx = x - w / 2;
      if (lx >= 0 && lx + w <= kX1 - now_w - 4) {
        text(lx, H - 2, tick_label);
      }
    }
  } else {
    const SpanAxis &axis = kSpanAxes[span];
    for (int i = 0; i < axis.ticks; ++i) {
      const int x = kX0 + i * (kX1 - kX0) / (axis.ticks - 1);
      if (i > 0 && i < axis.ticks - 1) {
        tick_mark(x);
      }
      const char *tick_label = axis.labels[i];
      if (tick_label == nullptr) {
        continue;
      }
      if (i == 0) {
        text(x, H - 2, tick_label);
      } else if (i == axis.ticks - 1) {
        text_right(x, H - 2, tick_label);
      } else {
        text_centre(x, H - 2, tick_label);
      }
    }
  }

  if (!have_data) {
    collecting_data((kX0 + kX1) / 2, (kY0 + kY1) / 2);
    return;
  }
  float axis_lo = 0;
  float axis_hi = 0;
  trend_axis(lo, hi, step, axis_lo, axis_hi);
  char lim[16];
  snprintf(lim, sizeof(lim), "%.0f", static_cast<double>(axis_hi));
  text_right(kX0 - 3, kY0 + 7, lim);
  snprintf(lim, sizeof(lim), "%.0f", static_cast<double>(axis_lo));
  text_right(kX0 - 3, kY1, lim);

  const float x_step = static_cast<float>(kX1 - kX0 - 2) / (Trend::kPoints - 1);
  const float y_scale = static_cast<float>(kY1 - 2 - kY0) / (axis_hi - axis_lo);
  plot_line(t, kX1, x_step, kY1 - 2, axis_lo, y_scale, 2, scale, offset, aqi);
}

// Minimal layout of a trend: no frame, grid or axis figures. The name and the
// span at the top left, the current value and unit at the top right, a 3 px
// line with its highest point (and with show_min its lowest) marked and
// labelled, a dashed line at `limit` (the GO IAQS Good limit; NAN for none)
// when it falls inside the plotted range, a dotted line at the span's
// average, and only the span start and "now" under the plot. The limit and
// average figures sit in a gutter at the left, so the plot never runs under
// them. A flat line gets no marks.
void draw_trend_minimal(const char *label, const char *unit, const char *current, const Trend &t,
                        float step, float limit, bool show_min, bool temperature = false,
                        float scale = 1.0f, float offset = 0.0f, bool aqi = false) {
  home_header();
  constexpr int kNameBase = kHomeTop + 18;
  constexpr const char *kSpanNames[kSpanCount] = {"last hour", "last 24 h", "last 7 days"};
  const int span = s_state.settings.span_idx % kSpanCount;
  u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
  text(M, kNameBase, label);
  const int label_w = text_w(label);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text(M + label_w + 5, kNameBase, kSpanNames[span]);
  u8g2_SetFont(g(), u8g2_font_logisoso24_tr);
  const int current_w = text_w(current);
  text_right(W - M, kNameBase + 6, current);
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  text_right(W - M - current_w - 4, kNameBase + 6, unit);

  constexpr int kX1 = W - M - 3;
  constexpr int kY0 = kNameBase + 18;
  constexpr int kY1 = 106;
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text(M + 2, H - 2, kSpanAxes[span].labels[0]);
  text_right(kX1, H - 2, "now");

  float lo = 0;
  float hi = 0;
  if (!t.range(lo, hi)) {
    collecting_data(W / 2, (kY0 + kY1) / 2);
    return;
  }
  lo = to_plot(lo, scale, offset, aqi);
  hi = to_plot(hi, scale, offset, aqi);
  float axis_lo = 0;
  float axis_hi = 0;
  trend_axis(lo, hi, step, axis_lo, axis_hi);
  // The line keeps clear of the top and bottom of the plot area, so the
  // highest point's figure always fits above it and the lowest's below it.
  constexpr int kMaxRoom = 6;
  const int line_top = kY0 + kMaxRoom;
  const int line_bottom = show_min ? kY1 - 7 : kY1;
  const float y_scale = static_cast<float>(line_bottom - line_top) / (axis_hi - axis_lo);
  auto y_of = [&](float v) {
    return line_bottom - static_cast<int>((v - axis_lo) * y_scale + 0.5f);
  };

  // Average and range of the points shown.
  const int n = t.size();
  float sum = 0, v_min = 0, v_max = 0;
  int count = 0;
  for (int i = 0; i < n; ++i) {
    float v;
    if (!t.at(i, v)) {
      continue;
    }
    v = to_plot(v, scale, offset, aqi);
    v_min = count == 0 || v < v_min ? v : v_min;
    v_max = count == 0 || v > v_max ? v : v_max;
    sum += v;
    ++count;
  }
  const bool flat = count == 0 || v_max - v_min < step / 2;
  const bool show_limit = !std::isnan(limit) && limit > axis_lo && limit < axis_hi;
  const float avg = count > 0 ? sum / count : 0;
  char lim_s[12] = "";
  char avg_s[12] = "";
  if (show_limit) {
    format_plot_value(lim_s, sizeof(lim_s), limit, temperature);
  }
  if (count > 0) {
    format_plot_value(avg_s, sizeof(avg_s), avg, temperature);
  }

  // Left gutter as wide as the widest figure in it.
  const int gutter_w = text_w(lim_s) > text_w(avg_s) ? text_w(lim_s) : text_w(avg_s);
  const int x0 = gutter_w > 0 ? M + gutter_w + 6 : M + 2;
  const float x_step = static_cast<float>(kX1 - x0) / (Trend::kPoints - 1);

  // Figures centred on their line; the average moves away from the limit when
  // the two would touch.
  constexpr int kHalfText = 4;
  constexpr int kTextH = 10;
  const int lim_y = show_limit ? y_of(limit) : 0;
  if (show_limit) {
    for (int x = x0; x <= kX1; x += 6) {
      u8g2_DrawHLine(g(), x, lim_y, 3);
    }
    text(M, lim_y + kHalfText, lim_s);
  }
  if (count > 0) {
    const int y = y_of(avg);
    for (int x = x0; x <= kX1; x += 3) {
      u8g2_DrawPixel(g(), x, y);
    }
    int base = y + kHalfText;
    if (show_limit && (y > lim_y ? y - lim_y : lim_y - y) < kTextH) {
      base = y < lim_y ? lim_y + kHalfText - kTextH : lim_y + kHalfText + kTextH;
    }
    text(M, base, avg_s);
  }

  const PlotExtremes e =
      plot_line(t, kX1, x_step, line_bottom, axis_lo, y_scale, 3, scale, offset, aqi);
  if (e.max_x < 0 || flat) {
    return; // flat line: the current value says it all
  }
  // A disc with its figure: above for the highest point, below for the
  // lowest, clear of the line on that side.
  auto mark = [&](int x, int y, float v, bool above) {
    u8g2_DrawDisc(g(), x, y, 3, U8G2_DRAW_ALL);
    char s[12];
    format_plot_value(s, sizeof(s), v, temperature);
    const int w = text_w(s);
    int lx = x - w / 2;
    lx = lx < x0 ? x0 : (lx + w > kX1 ? kX1 - w : lx);
    const int base = above ? y - 6 : y + 13;
    text(lx, base, s);
  };
  mark(e.max_x, e.max_y, e.max_v, true);
  if (show_min) {
    mark(e.min_x, e.min_y, e.min_v, false);
  }
}

void format_uptime(char *out, size_t len) {
  // 32-bit minutes: the printf in ROM has no 64-bit formats.
  const long min = static_cast<long>(esp_timer_get_time() / 60000000);
  const long days = min / (24 * 60);
  const long hours = (min / 60) % 24;
  const long mins = min % 60;
  if (days > 0) {
    snprintf(out, len, "%ld d %ld h", days, hours);
  } else if (hours > 0) {
    snprintf(out, len, "%ld h %02ld min", hours, mins);
  } else {
    snprintf(out, len, "%ld min", mins);
  }
}

const char *reset_reason_name() {
  switch (esp_reset_reason()) {
  case ESP_RST_POWERON:
    return "Power on";
  case ESP_RST_EXT:
    return "Reset pin";
  case ESP_RST_SW:
    return "Restart";
  case ESP_RST_PANIC:
    return "Crash";
  case ESP_RST_INT_WDT:
  case ESP_RST_TASK_WDT:
  case ESP_RST_WDT:
    return "Watchdog";
  case ESP_RST_BROWNOUT:
    return "Brownout";
  case ESP_RST_DEEPSLEEP:
    return "Deep sleep";
  case ESP_RST_USB:
    return "USB";
  default:
    return "Other";
  }
}

// Small water drop, bottom centre at (cx, base), for humidity without a label.
void drop_icon(int cx, int base) {
  u8g2_DrawTriangle(g(), cx, base - 9, cx - 3, base - 4, cx + 4, base - 4);
  u8g2_DrawDisc(g(), cx, base - 3, 3, U8G2_DRAW_ALL);
}

// Minimal summary: no bars or grid. CO2 and PM2.5 as large figures under a
// small name and unit at the left of each half, the figure centred in its half,
// a thin rule, then temperature, humidity and pressure with units only, and
// VOC over NOx in small type (they have no unit), spread evenly across one
// row. While the LED bar shows GO IAQS, the score takes the half of the
// better reading, which moves to the row in place of VOC and NOx.
void draw_summary_minimal(const Readings &r) {
  home_header();
  constexpr int kNameBase = kHomeTop + 13;
  constexpr int kFigureBase = kNameBase + 42;
  constexpr int kRuleY = kFigureBase + 8;
  constexpr int kRowBase = H - 9;
  const int half = W / 2;
  int score = -1;
  const int slot = summary_iaqs(r, &score);

  const struct {
    int cx;
    const char *name;
    const char *unit;
    bool present;
    bool ok;
    int value;
  } figures[] = {
      {half / 2, "CO2", "ppm", r.co2_present, r.co2_ok, r.co2},
      {half + (W - half) / 2, "PM2.5", pm_unit(), r.pm_present, r.pm_ok, pm_shown(r.pm25)},
  };
  for (int i = 0; i < 2; ++i) {
    const auto &f = figures[i];
    const int col_x = i == 0 ? 0 : half;
    const int col_w = i == 0 ? half : W - half;
    if (i == slot) {
      char cat[16];
      iaqs_category_text(cat, sizeof(cat), score);
      u8g2_SetFont(g(), u8g2_font_helvB10_tr);
      text(col_x + M, kNameBase, cat);
      iaqs_figure(f.cx, kFigureBase, score);
      continue;
    }
    set_figure_rect(i, col_x, kNameBase + 2, col_w, kRuleY - kNameBase - 3);
    // Name and unit at the left of the column.
    u8g2_SetFont(g(), u8g2_font_helvB10_tr);
    const int name_w = text_w(f.name);
    const int name_x = col_x + M;
    text(name_x, kNameBase, f.name);
    if (f.present) {
      u8g2_SetFont(g(), u8g2_font_helvB08_tf);
      text(name_x + name_w + 4, kNameBase, f.unit);
    }
    if (!f.present) {
      u8g2_SetFont(g(), u8g2_font_helvR08_tr);
      text_centre(f.cx, kFigureBase - 12, "not found");
      continue;
    }
    char v[16] = "-";
    if (f.ok) {
      snprintf(v, sizeof(v), "%d", f.value);
    }
    u8g2_SetFont(g(), u8g2_font_logisoso38_tn);
    text_centre(f.cx, kFigureBase, v);
  }
  u8g2_DrawHLine(g(), M, kRuleY, W - 2 * M);

  const bool fahrenheit = s_state.settings.fahrenheit;
  char t[16] = "-", rh[16] = "-", hpa[16] = "-", voc[16] = "-", nox[16] = "-";
  if (r.th_ok) {
    ui_model::format_temp(t, sizeof(t), fahrenheit ? r.temp_c * 9.0f / 5.0f + 32.0f : r.temp_c);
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
  // Temperature, humidity (drop icon in front) and pressure: value, then
  // unit; then the reading the score moved here, or VOC over NOx.
  char moved[16] = "-";
  if (slot == 0 && r.co2_ok) {
    snprintf(moved, sizeof(moved), "%d", r.co2);
  } else if (slot == 1 && r.pm_ok) {
    snprintf(moved, sizeof(moved), "%d", pm_shown(r.pm25));
  }
  const int kItems = slot >= 0 ? 4 : 3;
  constexpr int kDropW = 9;
  const struct {
    const char *value;
    const char *unit;
    bool drop;
  } items[4] = {
      {t, fahrenheit ? kDegF : kDegC, false},
      {rh, "%", true},
      {hpa, "hPa", false},
      {moved, slot == 0 ? "ppm" : pm_unit(), false},
  };
  int widths[4];
  int total = 0;
  for (int i = 0; i < kItems; ++i) {
    u8g2_SetFont(g(), u8g2_font_helvB08_tf);
    int w = text_w(items[i].unit) + 1;
    u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
    w += text_w(items[i].value) + (items[i].drop ? kDropW : 0);
    widths[i] = w;
    total += w;
  }

  // VOC over NOx: names left, values right-aligned so the digits line up.
  constexpr int kGasLineH = 10;
  int gas_w = 0;
  if (slot < 0) {
    u8g2_SetFont(g(), u8g2_font_helvR08_tr);
    const int gas_name_w = text_w("VOC") > text_w("NOx") ? text_w("VOC") : text_w("NOx");
    u8g2_SetFont(g(), u8g2_font_helvB08_tf);
    const int gas_value_w = text_w(voc) > text_w(nox) ? text_w(voc) : text_w(nox);
    gas_w = gas_name_w + 4 + gas_value_w;
    total += gas_w;
  }

  // Four groups either way: three gaps.
  const int gap = (W - 2 * M - total) / 3;
  int x = M;
  for (int i = 0; i < kItems; ++i) {
    int cx = x;
    if (items[i].drop) {
      drop_icon(cx + 3, kRowBase);
      cx += kDropW;
    }
    u8g2_SetFont(g(), u8g2_font_logisoso16_tr);
    text(cx, kRowBase, items[i].value);
    cx += text_w(items[i].value) + 1;
    u8g2_SetFont(g(), u8g2_font_helvB08_tf);
    text(cx, kRowBase, items[i].unit);
    if (i == 3) {
      set_figure_rect(slot, x - 2, kRuleY + 2, widths[i] + 4, H - kRuleY - 2);
    }
    x += widths[i] + gap;
  }
  if (slot >= 0) {
    return;
  }
  const int gas_x = W - M - gas_w;
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text(gas_x, kRowBase - kGasLineH, "VOC");
  text(gas_x, kRowBase, "NOx");
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  text_right(W - M, kRowBase - kGasLineH, voc);
  text_right(W - M, kRowBase, nox);
}

// Identity and state for support: one label / value row each, joined by a
// dot leader.
void draw_system(const Readings &r) {
  home_header();

  const NetworkStatus net = network_status();
  const char *net_label = net.kind == NetworkStatus::Kind::Wifi       ? "WiFi"
                          : net.kind == NetworkStatus::Kind::Cellular ? "Cellular"
                                                                      : "Network";
  char uptime[32];
  format_uptime(uptime, sizeof(uptime));
  char sensors[48];
  ui_model::sensor_status(sensors, sizeof(sensors), r);
  constexpr int kRows = 7;
  const char *const rows[kRows][2] = {
      {"S/N", s_serial},
      {"Model", board::kModel},
      {"Firmware", esp_app_get_description()->version},
      {"Uptime", uptime},
      {"Last reset", reset_reason_name()},
      {"Sensors", sensors},
      {net_label, net.connected                       ? net.name
                  : net.state == NetState::Offline ? "Offline"
                                                   : "Not connected"},
  };
  constexpr int kFirstBase = kHomeTop + 12;
  constexpr int kRowH = 15;
  for (int i = 0; i < kRows; ++i) {
    const int base = kFirstBase + i * kRowH;
    u8g2_SetFont(g(), u8g2_font_helvR08_tr);
    const int label_w = text_w(rows[i][0]);
    text(M, base, rows[i][0]);
    u8g2_SetFont(g(), u8g2_font_helvB10_tr);
    if (text_w(rows[i][1]) > W - 2 * M - label_w - 8) {
      u8g2_SetFont(g(), u8g2_font_helvB08_tf);
    }
    const int value_w = text_w(rows[i][1]);
    text_right(W - M, base, rows[i][1]);
    // Dot leader from the label to the value.
    for (int x = M + label_w + 4; x <= W - M - value_w - 4; x += 3) {
      u8g2_DrawPixel(g(), x, base);
    }
  }
}

// GO IAQS Score, Full layout: the score with "/10" at the left; the letter in
// a filled box and the category name at the right. Below, the 0-10 scale (10
// at the left) with the current score filled and the band names under it,
// then the dominant pollutant(s) and the PM2.5 and CO2 sub-scores.
void draw_score_full(const Readings &r) {
  home_header();
  const int subs[2] = {r.pm_ok ? ui_model::goiaqs_pm25(r.pm25) : -1,
                       r.co2_ok ? ui_model::goiaqs_co2(r.co2) : -1};
  const int score = ui_model::goiaqs_score(subs, 2);

  constexpr int kNumBase = 58;
  char v[12] = "-";
  if (score >= 0) {
    snprintf(v, sizeof(v), "%d", score);
  }
  u8g2_SetFont(g(), u8g2_font_logisoso38_tn);
  text(M, kNumBase, v);
  const int num_w = text_w(v);
  u8g2_SetFont(g(), u8g2_font_helvB10_tr);
  text(M + num_w + 4, kNumBase, "/10");

  constexpr int kRightX = 104;
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  text(kRightX, 28, "GO IAQS SCORE");
  if (score >= 0) {
    constexpr int kLetterBox = 22;
    box(kRightX, 34, kLetterBox, kLetterBox);
    u8g2_SetDrawColor(g(), 0);
    u8g2_SetFont(g(), u8g2_font_helvB14_tr);
    const char letter[2] = {ui_model::goiaqs_letter(score), '\0'};
    text_centre(kRightX + kLetterBox / 2, 34 + 18, letter);
    u8g2_SetDrawColor(g(), 1);
    char upper[16];
    const char *cat = ui_model::goiaqs_category(score);
    int i = 0;
    for (; cat[i] != '\0' && i < static_cast<int>(sizeof(upper)) - 1; ++i) {
      upper[i] = (cat[i] >= 'a' && cat[i] <= 'z') ? static_cast<char>(cat[i] - 32) : cat[i];
    }
    upper[i] = '\0';
    text(kRightX + kLetterBox + 6, 52, upper);
  } else {
    u8g2_SetFont(g(), u8g2_font_helvB10_tr);
    text(kRightX, 52, "Waiting for data");
  }

  // Scale: 11 cells, 10 at the left; a wider gap between the bands.
  constexpr int kCellY = 66;
  constexpr int kCellH = 15;
  constexpr int kGap = 2;
  constexpr int kBandGap = 6;
  constexpr int kCellW = (W - 2 * M - 8 * kGap - 2 * kBandGap) / 11;
  constexpr int kScaleW = 11 * kCellW + 8 * kGap + 2 * kBandGap;
  int x = (W - kScaleW) / 2;
  int band_x[3] = {};
  int band_end[3] = {};
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  for (int s = 10; s >= 0; --s) {
    const int band = s >= 8 ? 0 : s >= 4 ? 1 : 2;
    if (s == 10 || s == 7 || s == 3) {
      band_x[band] = x;
    }
    char n[4];
    snprintf(n, sizeof(n), "%d", s);
    if (s == score) {
      box(x, kCellY, kCellW, kCellH);
      u8g2_SetDrawColor(g(), 0);
      text_centre(x + kCellW / 2, kCellY + 11, n);
      u8g2_SetDrawColor(g(), 1);
    } else {
      u8g2_DrawFrame(g(), x, kCellY, kCellW, kCellH);
      text_centre(x + kCellW / 2, kCellY + 11, n);
    }
    x += kCellW;
    band_end[band] = x;
    x += (s == 8 || s == 4) ? kBandGap : kGap;
  }
  const char *band_names[3] = {"GOOD", "MODERATE", "UNHEALTHY"};
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  for (int b = 0; b < 3; ++b) {
    text_centre((band_x[b] + band_end[b]) / 2, kCellY + kCellH + 10, band_names[b]);
  }

  box(M, 101, W - 2 * M, 1);
  char dom[32] = "Dominant: -";
  if (score >= 0) {
    const bool pm_dom = subs[0] >= 0 && (subs[1] < 0 || subs[0] <= subs[1]);
    const bool co2_dom = subs[1] >= 0 && (subs[0] < 0 || subs[1] <= subs[0]);
    snprintf(dom, sizeof(dom), "Dominant: %s%s%s", pm_dom ? "PM2.5" : "",
             pm_dom && co2_dom ? ", " : "", co2_dom ? "CO2" : "");
  }
  char pm[12] = "-", co2[12] = "-";
  if (subs[0] >= 0) {
    snprintf(pm, sizeof(pm), "%d", subs[0]);
  }
  if (subs[1] >= 0) {
    snprintf(co2, sizeof(co2), "%d", subs[1]);
  }
  char parts[40];
  snprintf(parts, sizeof(parts), "PM2.5 %s   CO2 %s", pm, co2);
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  text(M, 116, dom);
  text_right(W - M, 116, parts);
}

// GO IAQS Score, Minimal layout: the score (58 px) with "/10" at the left; at the right the
// title and the category in capitals with its letter, e.g. "MODERATE (B)".
// Below, a bar of the
// three bands (Good outlined, Moderate filled, Unhealthy hatched) with a
// pointer at the score and the band names, then the dominant pollutant(s).
void draw_score_minimal(const Readings &r) {
  home_header();
  const int subs[2] = {r.pm_ok ? ui_model::goiaqs_pm25(r.pm25) : -1,
                       r.co2_ok ? ui_model::goiaqs_co2(r.co2) : -1};
  const int score = ui_model::goiaqs_score(subs, 2);

  constexpr int kNumBase = 76;
  char v[12] = "-";
  if (score >= 0) {
    snprintf(v, sizeof(v), "%d", score);
  }
  u8g2_SetFont(g(), u8g2_font_logisoso58_tn);
  text(M, kNumBase, v);
  const int num_w = text_w(v);
  u8g2_SetFont(g(), u8g2_font_helvB10_tr);
  text(M + num_w + 4, kNumBase, "/10");

  constexpr int kRightX = 100;
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  text(kRightX, 30, "GO IAQS SCORE");
  if (score >= 0) {
    char upper[24];
    const char *cat = ui_model::goiaqs_category(score);
    int i = 0;
    for (; cat[i] != '\0' && i < 16; ++i) {
      upper[i] = (cat[i] >= 'a' && cat[i] <= 'z') ? static_cast<char>(cat[i] - 32) : cat[i];
    }
    snprintf(upper + i, sizeof(upper) - i, " (%c)", ui_model::goiaqs_letter(score));
    u8g2_SetFont(g(), u8g2_font_helvB14_tr);
    text(kRightX, 56, upper);
  } else {
    u8g2_SetFont(g(), u8g2_font_helvB10_tr);
    text(kRightX, 52, "Waiting for data");
  }

  // Band bar: one unit per score value (Good 3, Moderate 4, Unhealthy 4),
  // 10 at the left, 4 px between the bands.
  constexpr int kBarY = 86;
  constexpr int kBarH = 8;
  constexpr int kBandGap = 4;
  constexpr int kBarX = M;
  constexpr int kUnit = (W - 2 * M - 2 * kBandGap) / 11;
  constexpr int kCounts[3] = {3, 4, 4};
  const char *names[3] = {"Good", "Moderate", "Unhealthy"};
  int x = kBarX;
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  for (int b = 0; b < 3; ++b) {
    const int w = kCounts[b] * kUnit;
    if (b == 0) {
      u8g2_DrawFrame(g(), x, kBarY, w, kBarH);
    } else if (b == 1) {
      box(x, kBarY, w, kBarH);
    } else {
      u8g2_DrawFrame(g(), x, kBarY, w, kBarH);
      for (int yy = kBarY + 1; yy < kBarY + kBarH - 1; ++yy) {
        for (int xx = x + 1; xx < x + w - 1; ++xx) {
          if ((xx + yy) % 4 == 0) { // diagonal hatch
            u8g2_DrawPixel(g(), xx, yy);
          }
        }
      }
    }
    text_centre(x + w / 2, kBarY + kBarH + 10, names[b]);
    x += w + kBandGap;
  }
  if (score >= 0) {
    const int pos = 10 - score; // units from the left
    const int band = score >= 8 ? 0 : score >= 4 ? 1 : 2;
    const int px = kBarX + pos * kUnit + band * kBandGap + kUnit / 2;
    u8g2_DrawTriangle(g(), px - 5, kBarY - 7, px + 6, kBarY - 7, px, kBarY - 1);
  }

  char dom[40] = "Main cause: -";
  if (score >= 0) {
    const bool pm_dom = subs[0] >= 0 && (subs[1] < 0 || subs[0] <= subs[1]);
    const bool co2_dom = subs[1] >= 0 && (subs[0] < 0 || subs[1] <= subs[0]);
    snprintf(dom, sizeof(dom), "Main cause: %s%s%s", pm_dom ? "PM2.5" : "",
             pm_dom && co2_dom ? " and " : "", co2_dom ? "CO2" : "");
  }
  u8g2_SetFont(g(), u8g2_font_helvB08_tf);
  text(M, 118, dom);
}

void draw_home(const Readings &r) {
  const int span = s_state.settings.span_idx % kSpanCount;
  const ui_model::View view = ui_model::view_shown(s_state.view, s_state.settings)
                                  ? s_state.view
                                  : ui_model::View::Summary;
  switch (view) {
  case ui_model::View::Score:
    if (s_state.settings.minimal) {
      draw_score_minimal(r);
    } else {
      draw_score_full(r);
    }
    break;
  case ui_model::View::Co2: {
    set_figure_rect(0, 0, kHomeTop, W, H - kHomeTop);
    const int step = r.co2_ok ? ui_model::co2_step(r.co2) : 0;
    if (s_state.settings.minimal) {
      draw_glance_minimal("CO2", "ppm", r.co2_present, r.co2_ok, r.co2, ui_model::co2_face(step));
    } else {
      draw_glance("CO2", "ppm", r.co2_present, r.co2_ok, r.co2, ui_model::co2_band_name(step));
    }
    break;
  }
  case ui_model::View::Pm25: {
    set_figure_rect(1, 0, kHomeTop, W, H - kHomeTop);
    const int step = r.pm_ok ? ui_model::pm25_step(r.pm25) : 0;
    const int pm = pm_shown(r.pm25);
    if (s_state.settings.minimal) {
      draw_glance_minimal("PM2.5", pm_unit(), r.pm_present, r.pm_ok, pm,
                          ui_model::pm25_face(step));
    } else {
      draw_glance("PM2.5", pm_unit(), r.pm_present, r.pm_ok, pm, ui_model::pm25_band_name(step));
    }
    break;
  }
  case ui_model::View::Co2Trend: {
    char cur[16] = "-";
    if (r.co2_ok) {
      snprintf(cur, sizeof(cur), "%d", r.co2);
    }
    if (s_state.settings.minimal) {
      draw_trend_minimal("CO2", "ppm", cur, s_trends[kCo2][span], 100, 800, false);
    } else {
      draw_trend("CO2", "CO2", "ppm", cur, s_trends[kCo2][span], 100);
    }
    break;
  }
  case ui_model::View::Pm25Trend: {
    char cur[16] = "-";
    if (r.pm_ok) {
      snprintf(cur, sizeof(cur), "%d", pm_shown(r.pm25));
    }
    // GO IAQS Good limit: 10 ug/m3.
    const bool aqi = pm_aqi();
    const float step = aqi ? 10.0f : 5.0f;
    if (s_state.settings.minimal) {
      draw_trend_minimal("PM2.5", pm_unit(), cur, s_trends[kPm25][span], step,
                         to_plot(10.0f, 1.0f, 0.0f, aqi), false, false, 1.0f, 0.0f, aqi);
    } else {
      draw_trend("PM2.5", "PM2.5", pm_unit(), cur, s_trends[kPm25][span], step, false, 1.0f, 0.0f,
                 aqi);
    }
    break;
  }
  case ui_model::View::TempTrend: {
    const bool f = s_state.settings.fahrenheit;
    char cur[16] = "-";
    if (r.th_ok) {
      ui_model::format_temp(cur, sizeof(cur), f ? r.temp_c * 9.0f / 5.0f + 32.0f : r.temp_c);
    }
    if (s_state.settings.minimal) {
      draw_trend_minimal("Temp", f ? kDegF : kDegC, cur, s_trends[kTempC][span],
                         f ? 2.0f : 1.0f, NAN, true, true, f ? 1.8f : 1.0f, f ? 32.0f : 0.0f);
    } else {
      draw_trend("Temperature", "Temp", f ? kDegF : kDegC, cur, s_trends[kTempC][span],
                 f ? 2.0f : 1.0f, true, f ? 1.8f : 1.0f, f ? 32.0f : 0.0f);
    }
    break;
  }
  case ui_model::View::RhTrend: {
    char cur[16] = "-";
    if (r.th_ok) {
      snprintf(cur, sizeof(cur), "%d", static_cast<int>(r.rh + 0.5f));
    }
    if (s_state.settings.minimal) {
      draw_trend_minimal("Humidity", "%", cur, s_trends[kRh][span], 5, NAN, true);
    } else {
      draw_trend("Humidity", "RH", "%", cur, s_trends[kRh][span], 5);
    }
    break;
  }
  case ui_model::View::System:
    draw_system(r);
    break;
  default:
    if (s_state.settings.minimal) {
      draw_summary_minimal(r);
    } else {
      draw_summary(r);
    }
    break;
  }
}

/* -------------------------------------------------------------- Settings */

// Item name centred on cx with its baseline at base, in the current font. A
// name wider than max_w breaks at its last space into two lines, centred on
// base.
void slot_name(int cx, int base, int max_w, const char *name) {
  constexpr int kLineH = 10;
  const char *space = std::strrchr(name, ' ');
  if (text_w(name) <= max_w || space == nullptr) {
    text_centre(cx, base, name);
    return;
  }
  char first[24];
  const size_t n = static_cast<size_t>(space - name);
  if (n >= sizeof(first)) {
    text_centre(cx, base, name);
    return;
  }
  std::memcpy(first, name, n);
  first[n] = '\0';
  text_centre(cx, base - kLineH / 2, first);
  text_centre(cx, base + kLineH / 2, space + 1);
}

// Sets the largest font, from `first` down, in which `value` fits `max_w`.
// The _tr font has no degree sign, so a value with one skips it.
void fit_value_font(const char *value, int max_w, int first) {
  static const uint8_t *const kFonts[] = {u8g2_font_helvB12_tf, u8g2_font_helvB10_tr,
                                          u8g2_font_helvB08_tf};
  constexpr int kCount = sizeof(kFonts) / sizeof(kFonts[0]);
  bool ascii = true;
  for (const char *p = value; *p != '\0'; ++p) {
    ascii = ascii && static_cast<unsigned char>(*p) < 0x80;
  }
  for (int i = first; i < kCount; ++i) {
    if (!ascii && kFonts[i] == u8g2_font_helvB10_tr) {
      continue;
    }
    u8g2_SetFont(g(), kFonts[i]);
    if (text_w(value) <= max_w || i == kCount - 1) {
      return;
    }
  }
}

void draw_slot(int x, int w, int item_index, bool centre) {
  constexpr int kTop = 30;
  constexpr int kSlotH = 68;
  const Item item = ui_model::item_at(s_state, item_index);
  if (centre) {
    box(x, kTop, w, kSlotH);
    u8g2_SetDrawColor(g(), 0);
  } else {
    frame2(x, kTop, w, kSlotH);
  }
  const int cx = x + w / 2;
  if (item == ui_model::Item::Back) {
    // Back: a left chevron before the page it returns to, centred.
    u8g2_SetFont(g(), centre ? u8g2_font_helvB10_tr : u8g2_font_helvR08_tr);
    const char *name = ui_model::item_name(item);
    const int base = kTop + kSlotH / 2 + 4;
    const int left = cx - (kChevronW + 4 + text_w(name)) / 2;
    chevron_left(left, base, 8);
    text(left + kChevronW + 4, base, name);
    u8g2_SetDrawColor(g(), 1);
    return;
  }
  if (!centre && s_state.settings.minimal) {
    // Minimal layout: a side slot names its item only, centred.
    u8g2_SetFont(g(), u8g2_font_helvR08_tr);
    slot_name(cx, kTop + kSlotH / 2 + 4, w - 6, ui_model::item_name(item));
    return;
  }
  const char *value = ui_model::item_value(item, s_state.settings);
  if (value[0] == '\0') {
    // No value: the name alone, centred in the slot.
    u8g2_SetFont(g(), centre ? u8g2_font_helvB10_tr : u8g2_font_helvR08_tr);
    slot_name(cx, kTop + kSlotH / 2 + 4, w - 6, ui_model::item_name(item));
    u8g2_SetDrawColor(g(), 1);
    return;
  }
  u8g2_SetFont(g(), centre ? u8g2_font_helvB08_tf : u8g2_font_helvR08_tr);
  slot_name(cx, kTop + 19, w - 6, ui_model::item_name(item));
  fit_value_font(value, w - 6, centre ? 0 : 1);
  text_centre(cx, kTop + (centre ? 52 : 48), value);
  u8g2_SetDrawColor(g(), 1);
}

// Pad legend along the bottom, laid out like the pads: left, middle, right.
// Minimal layout: the symbols only.
void pad_legend(const char *left, const char *middle, const char *right) {
  constexpr int kLegendBase = 116;
  if (s_state.settings.minimal) {
    triangle_left(M, kLegendBase);
    u8g2_DrawDisc(g(), W / 2, kLegendBase - 4, 3, U8G2_DRAW_ALL);
    triangle_right(W - M - 5, kLegendBase);
    return;
  }
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  triangle_left(M, kLegendBase);
  text(M + 9, kLegendBase, left);
  if (middle[0] == '\0') {
    u8g2_DrawDisc(g(), W / 2, kLegendBase - 4, 3, U8G2_DRAW_ALL); // the dot alone
  } else {
    const int middle_x = W / 2 - (10 + text_w(middle)) / 2;
    u8g2_DrawDisc(g(), middle_x + 3, kLegendBase - 4, 3, U8G2_DRAW_ALL);
    text(middle_x + 10, kLegendBase, middle);
  }
  triangle_right(W - M - 5, kLegendBase);
  text_right(W - M - 9, kLegendBase, right);
}

// Title at the top left. Main carousel: "Settings"; a group: the path
// "Settings > Display" (chevron drawn), "Settings" in the title font and the
// group small. Simple layout: the path in the small font, nothing on the main
// carousel.
void settings_title() {
  const bool group = s_state.group != ui_model::Group::Main;
  const bool simple = s_state.settings.minimal;
  if (simple && !group) {
    return;
  }
  const int base = simple ? kTitleBase - 2 : kTitleBase;
  u8g2_SetFont(g(), simple ? u8g2_font_helvR08_tr : u8g2_font_helvB14_tr);
  text(M, base, "Settings");
  if (!group) {
    return;
  }
  const int chevron_x = M + text_w("Settings") + 4;
  chevron_right(chevron_x, base, 8);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text(chevron_x + kChevronW + 5, base, ui_model::group_title(s_state));
}

void draw_settings() {
  settings_title();
  char pos[16];
  const int count = ui_model::item_count(s_state);
  snprintf(pos, sizeof(pos), "%d / %d", s_state.item + 1, count);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_right(W - M, kTitleBase - 2, pos);
  box(M, kRuleY, W - 2 * M, 4);

  draw_slot(M, 64, ui_model::wrap(s_state.item, -1, count), false);
  draw_slot(72, 106, s_state.item, true);
  draw_slot(182, W - M - 182, ui_model::wrap(s_state.item, 1, count), false);

  pad_legend("prev", "", "next");
}

/* ----------------------------------------------------- status and tests */

// Settings title, the item name at the top right and the rule, as on the
// Confirm page.
void settings_header(const char *item) {
  settings_title();
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_right(W - M, kTitleBase - 2, item);
  box(M, kRuleY, W - 2 * M, 4);
}

// Pad legend with only the middle pad, centred.
void middle_legend(const char *label) {
  constexpr int kLegendBase = 116;
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  const int x = W / 2 - (10 + text_w(label)) / 2;
  u8g2_DrawDisc(g(), x + 3, kLegendBase - 4, 3, U8G2_DRAW_ALL);
  text(x + 10, kLegendBase, label);
}

// What the Status page shows; it is redrawn when this changes.
struct StatusShown {
  CalState cal = CalState::Idle;
  UpdateStage update = UpdateStage::Idle;
  int percent_step = 0; // download progress in steps of 10%
  int cal_left = 0;     // calibration seconds left
  bool no_wifi = false;
  bool operator!=(const StatusShown &o) const {
    return cal != o.cal || update != o.update || percent_step != o.percent_step ||
           no_wifi != o.no_wifi || cal_left != o.cal_left;
  }
};
StatusShown s_status_shown;


StatusShown status_now() {
  StatusShown s;
  s.cal = sensors_calibration_state();
  const int left = sensors_calibration_seconds_left();
  s.cal_left = left;
  const UpdateStatus u = ota_status();
  s.update = u.stage;
  s.percent_step = u.percent / 10;
  const NetState net = network_state();
  s.no_wifi = net == NetState::NoWifi || net == NetState::Offline;
  return s;
}

void calibration_text(const StatusShown &s, char *buf, size_t n, const char *&line,
                      const char *&detail) {
  switch (s.cal) {
  case CalState::Waiting:
    snprintf(buf, n, "Starts in %d s", s.cal_left);
    line = buf;
    detail = "Put it outdoors and step away.";
    break;
  case CalState::Running:
    line = "Calibrating...";
    snprintf(buf, n, "Keep it in outdoor air. %d s left.", s.cal_left);
    detail = buf;
    break;
  case CalState::Done:
    line = "Calibration done";
    detail = "The CO2 baseline is now 400 ppm.";
    break;
  case CalState::Failed:
    line = "Calibration failed";
    detail = "The sensor did not confirm. Try again.";
    break;
  case CalState::NoSensor:
    line = "No CO2 sensor";
    detail = "Nothing to calibrate.";
    break;
  default:
    line = "Starting...";
    detail = "";
    break;
  }
}

void update_text(const StatusShown &s, char *pct, size_t n, const char *&line,
                 const char *&detail) {
  detail = "";
  if (s_state.settings.offline) {
    line = "Offline";
    detail = "Go online to check for updates.";
    return;
  }
  switch (s.update) {
  case UpdateStage::Waiting:
    line = s.no_wifi ? "No WiFi" : "Checking...";
    detail = s.no_wifi ? "Connect to WiFi first." : "";
    break;
  case UpdateStage::NoWifi:
    line = "No WiFi";
    detail = "Connect to WiFi first.";
    break;
  case UpdateStage::Downloading:
    snprintf(pct, n, "Downloading %d%%", s.percent_step * 10);
    line = pct;
    detail = "Keep the monitor plugged in.";
    break;
  case UpdateStage::Applying:
    line = "Installing...";
    detail = "Keep the monitor plugged in.";
    break;
  case UpdateStage::Done:
    line = "Update installed";
    detail = "Restarting...";
    break;
  case UpdateStage::UpToDate:
    line = "Up to date";
    detail = esp_app_get_description()->version;
    break;
  case UpdateStage::Failed:
    line = "Update failed";
    detail = "Try again later.";
    break;
  default:
    line = "Checking...";
    detail = "Asking the AirGradient server.";
    break;
  }
}

// Status page of CO2 calibration or Firmware update (ui_model): the state in
// large type, a detail line, a bar while an image downloads; middle returns
// to Settings while the action goes on, or cancels a calibration that has not
// started.
void draw_status() {
  const ui_model::Item item = s_state.status_item;
  settings_header(ui_model::item_name(item));
  s_status_shown = status_now();
  const char *line = "";
  const char *detail = "";
  char pct[48];
  if (item == ui_model::Item::Co2Calibration) {
    calibration_text(s_status_shown, pct, sizeof(pct), line, detail);
  } else {
    update_text(s_status_shown, pct, sizeof(pct), line, detail);
  }
  u8g2_SetFont(g(), u8g2_font_helvB14_tr);
  text_centre(W / 2, 50, line);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_centre(W / 2, 68, detail);
  if (item == ui_model::Item::FirmwareUpdate &&
      s_status_shown.update == UpdateStage::Downloading) {
    constexpr int kBarW = 160;
    const int x = (W - kBarW) / 2;
    u8g2_DrawFrame(g(), x, 80, kBarW, 10);
    box(x + 2, 82, (kBarW - 4) * s_status_shown.percent_step / 10, 6);
  }
  middle_legend(s_status_shown.cal == CalState::Waiting &&
                        item == ui_model::Item::Co2Calibration
                    ? "cancel"
                    : "back");
}

// Touch test (ui_model): the touches of each pad since the page opened.
void draw_touch_test() {
  settings_header("Touch test");
  static const char *const kNames[3] = {"Left", "Middle", "Right"};
  constexpr int kCellW = 76;
  constexpr int kGap = 6;
  const int x0 = (W - 3 * kCellW - 2 * kGap) / 2;
  for (int i = 0; i < 3; ++i) {
    const int x = x0 + i * (kCellW + kGap);
    u8g2_DrawRFrame(g(), x, 30, kCellW, 66, 3);
    u8g2_SetFont(g(), u8g2_font_helvR08_tr);
    text_centre(x + kCellW / 2, 44, kNames[i]);
    char count[12];
    snprintf(count, sizeof(count), "%d", s_state.touch_counts[i]);
    u8g2_SetFont(g(), u8g2_font_logisoso24_tr);
    text_centre(x + kCellW / 2, 84, count);
  }
  middle_legend("hold to leave");
}

// Back button held: the factory reset prompt with the seconds left, as on
// gen 9, until it resets or is released.
int s_reset_left = 0;

void show_reset_prompt(epaper::Refresh mode) {
  u8g2_ClearBuffer(g());
  u8g2_SetDrawColor(g(), 1);
  u8g2_SetFont(g(), u8g2_font_helvB14_tr);
  text_centre(W / 2, 30, "Factory reset");
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_centre(W / 2, 46, "Keep pressing the back button for");
  char left[16];
  snprintf(left, sizeof(left), "%d s", s_reset_left);
  u8g2_SetFont(g(), u8g2_font_logisoso24_tr);
  text_centre(W / 2, 84, left);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_centre(W / 2, 106, "Release it to cancel.");
  epaper::show(mode, s_state.settings.dark);
}

// Erases the saved networks and the settings, then restarts with defaults.
void factory_reset() {
  u8g2_ClearBuffer(g());
  u8g2_SetDrawColor(g(), 1);
  u8g2_SetFont(g(), u8g2_font_helvB14_tr);
  text_centre(W / 2, 62, "Factory reset");
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_centre(W / 2, 82, "WiFi and settings erased. Restarting...");
  ESP_LOGI(TAG, "factory reset");
  wifi_forget_all();
  settings_erase();
  epaper::show(epaper::Refresh::Fast, s_state.settings.dark);
  vTaskDelay(pdMS_TO_TICKS(board::kBootMessageMs));
  esp_restart();
}

/* ------------------------------------------------------------------ loop */

// Setup QR, encoded once per way: the app link for BLE, a WIFI: join code for
// the open hotspot.
AirgradientProvisioning::QrCode s_qr;
int s_qr_way = -1; // 0 app, 1 hotspot, -1 not encoded

const AirgradientProvisioning::QrCode &setup_qr(bool hotspot) {
  const int way = hotspot ? 1 : 0;
  if (s_qr_way != way) {
    s_qr_way = way;
    if (hotspot) {
      AirgradientProvisioning::encode_wifi_qr(wifi_portal_name(), "",
                                              AirgradientProvisioning::WifiAuth::None, &s_qr);
    } else {
      AirgradientProvisioning::encode_go_to_app_qr(&s_qr);
    }
    ESP_LOGI(TAG, "setup QR %s: %d modules", hotspot ? "hotspot" : "app", s_qr.size());
  }
  return s_qr;
}

// Draws `qr` with its top right corner at (right, top), dark modules on a
// light ground in both themes (a phone does not read an inverted code): in
// the dark theme the whole frame is inverted, so the ground is drawn as ink
// and the modules as paper. Returns the width taken, 0 when nothing is drawn.
int draw_qr(const AirgradientProvisioning::QrCode &qr, int right, int top) {
  constexpr int kModulePx = 2;
  constexpr int kQuietModules = 2;
  const int modules = qr.size();
  if (modules <= 0) {
    return 0;
  }
  const int total = (modules + 2 * kQuietModules) * kModulePx;
  const int x0 = right - total;
  const bool dark = s_state.settings.dark;
  if (dark) {
    box(x0, top, total, total);
    u8g2_SetDrawColor(g(), 0);
  }
  const int ox = x0 + kQuietModules * kModulePx;
  const int oy = top + kQuietModules * kModulePx;
  for (int row = 0; row < modules; ++row) {
    for (int col = 0; col < modules; ++col) {
      if (qr.module_on(col, row)) {
        u8g2_DrawBox(g(), ox + col * kModulePx, oy + row * kModulePx, kModulePx, kModulePx);
      }
    }
  }
  u8g2_SetDrawColor(g(), 1);
  return total;
}

// One answer button of the Confirm page; the chosen one is filled.
void confirm_button(int x, int y, int w, int h, const char *label, bool chosen) {
  u8g2_SetFont(g(), u8g2_font_helvB10_tr);
  if (chosen) {
    u8g2_DrawRBox(g(), x, y, w, h, 3);
    u8g2_SetDrawColor(g(), 0);
  } else {
    u8g2_DrawRFrame(g(), x, y, w, h, 3);
  }
  text_centre(x + w / 2, y + h - 5, label);
  u8g2_SetDrawColor(g(), 1);
}

// A two-answer page: Settings title with the item at the top right, the
// question and what it means, two buttons with the chosen one filled, and the
// pad legend (left picks the first answer, right the second, middle applies).
void draw_two_answers(const char *item, const char *question, const char *detail,
                      const char *first, const char *second, bool second_chosen,
                      const char *middle) {
  settings_title();
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_right(W - M, kTitleBase - 2, item);
  box(M, kRuleY, W - 2 * M, 4);

  u8g2_SetFont(g(), u8g2_font_helvB14_tr);
  text_centre(W / 2, 46, question);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_centre(W / 2, 62, detail);

  constexpr int kButtonW = 76;
  constexpr int kButtonH = 22;
  constexpr int kButtonY = 74;
  constexpr int kGap = 20;
  confirm_button(W / 2 - kGap / 2 - kButtonW, kButtonY, kButtonW, kButtonH, first, !second_chosen);
  confirm_button(W / 2 + kGap / 2, kButtonY, kButtonW, kButtonH, second, second_chosen);
  char left[16];
  char right[16];
  snprintf(left, sizeof(left), "%s", first);
  snprintf(right, sizeof(right), "%s", second);
  left[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(left[0])));
  right[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(right[0])));
  pad_legend(left, middle, right);
}

// Confirm page for Offline, Cloud and Layout: No / Yes (ui_model).
void draw_confirm() {
  const ui_model::Item item = s_state.confirm_item;
  draw_two_answers(ui_model::item_name(item), ui_model::confirm_question(item, s_state.settings),
                   ui_model::confirm_detail(item, s_state.settings), "No", "Yes",
                   s_state.confirm_yes, "confirm");
}

// WiFi setup choice: the AirGradient app (BLE) or the hotspot (ui_model).
void draw_setup_choice() {
  draw_two_answers("WiFi setup", "Connect to Wi-Fi by", "The AirGradient app, or a hotspot.",
                   "App", "Hotspot", s_state.setup_hotspot, "open");
}

// Icons for the way WiFi setup is open, 11 px tall, bottom on `base`.
constexpr int kSetupIconW = 7;

// WiFi icon of the Home top row.
void wifi_icon(int x, int base) { u8g2_DrawXBM(g(), x, base - 10, kNetIconW, 11, kWifiBits); }

// Phone: a rounded body with a screen line at the top and a button dot.
void phone_icon(int x, int base) {
  const int top = base - 10;
  u8g2_DrawRFrame(g(), x, top, kSetupIconW, 11, 1);
  u8g2_DrawHLine(g(), x + 2, top + 2, kSetupIconW - 4);
  u8g2_DrawPixel(g(), x + kSetupIconW / 2, base - 2);
}

// WiFi setup page, one way at a time, worded as on GO: a QR at the right (the
// app link for BLE, a join code for the hotspot), what to do and the status
// at the left; then the result. Left / right switch to the other way, middle
// goes back to Settings (ui_model).
void draw_wifi_setup() {
  const PortalState st = wifi_portal_state();
  const bool switching = wifi_portal_switching();
  s_portal_shown = st;
  s_switching_shown = switching;
  const bool hotspot = s_state.setup_hotspot;
  if (!s_state.settings.minimal) {
    u8g2_SetFont(g(), u8g2_font_helvB14_tr);
    text(M, kTitleBase, "WiFi setup");
  }
  // Top right: the way that is open, with its icon; the Minimal layout keeps
  // the icon only.
  const int icon_x = W - M - (hotspot ? kNetIconW : kSetupIconW);
  if (hotspot) {
    wifi_icon(icon_x, kTitleBase - 2);
  } else {
    phone_icon(icon_x, kTitleBase - 2);
  }
  if (!s_state.settings.minimal) {
    u8g2_SetFont(g(), u8g2_font_helvR08_tr);
    text_right(icon_x - 3, kTitleBase - 2, hotspot ? "Hotspot" : "App");
  }
  box(M, kRuleY, W - 2 * M, 4);

  if (switching || st == PortalState::Open || st == PortalState::Failed ||
      st == PortalState::Connecting) {
    constexpr int kTop = kRuleY + 6;
    constexpr int kBottom = 104; // above the pad legend
    const AirgradientProvisioning::QrCode &qr = setup_qr(hotspot);
    const int qr_px = qr.size() > 0 ? (qr.size() + 4) * 2 : 0;
    draw_qr(qr, W - M, kTop + (kBottom - kTop - qr_px) / 2);

    u8g2_SetFont(g(), u8g2_font_helvB10_tr);
    text(M, 40, hotspot ? "Scan to join hotspot" : "Scan to get the app");
    u8g2_SetFont(g(), u8g2_font_helvR08_tr);
    if (hotspot) {
      text(M, 56, wifi_portal_name());
      text(M, 68, "No password");
    } else {
      text(M, 56, "Use AirGradient app");
      text(M, 68, "to continue");
    }
    const char *status = hotspot ? "Waiting for setup..." : "Waiting for app...";
    if (switching) {
      status = hotspot ? "Switching to Wi-Fi..." : "Switching to BLE...";
    } else if (st == PortalState::Connecting) {
      status = "Connecting...";
    } else if (st == PortalState::Failed) {
      status = "Connect failed - try again";
    }
    u8g2_SetFont(g(), u8g2_font_helvB08_tf);
    text(M, 92, status);
  } else {
    char ssid[33] = "";
    const char *line1 = "WiFi is not ready";
    const char *line2 = "Try again in a moment";
    if (st == PortalState::Connected) {
      line1 = "Connected!";
      line2 = wifi_sta_ssid(ssid, sizeof(ssid)) ? ssid : "";
    } else if (st == PortalState::Closed) {
      line1 = "Setup closed";
      line2 = "Open it again from Settings > Network";
    } else if (s_state.settings.offline) {
      line1 = "The monitor is offline";
      line2 = "Set Network > Connection to Online";
    }
    u8g2_SetFont(g(), u8g2_font_helvB14_tr);
    text_centre(W / 2, 62, line1);
    u8g2_SetFont(g(), u8g2_font_helvR08_tr);
    text_centre(W / 2, 82, line2);
  }
  const char *other = hotspot ? "app" : "hotspot";
  pad_legend(other, "back", other);
}

// kAlertCo2 / kAlertPm25 bits for CO2 or PM2.5 in r that rose to Unhealthy or
// a worse level since the last call; 0 when none did.
int alert_rose(const Readings &r) {
  const int co2 = r.co2_ok ? ui_model::alert_grade(ui_model::co2_face(ui_model::co2_step(r.co2)))
                           : -1;
  const int pm25 =
      r.pm_ok ? ui_model::alert_grade(ui_model::pm25_face(ui_model::pm25_step(r.pm25))) : -1;
  return ui_model::alert_update(s_alert, co2, pm25);
}

// Inverts the figures of the metrics in mask on the canvas; the whole Home
// area below the header when the view shows none of them.
void invert_alert_area(int mask) {
  u8g2_SetDrawColor(g(), 2); // XOR
  bool any = false;
  const int bits[2] = {ui_model::kAlertCo2, ui_model::kAlertPm25};
  for (int i = 0; i < 2; ++i) {
    const Rect &rc = s_figure_rect[i];
    if ((mask & bits[i]) != 0 && rc.w > 0) {
      box(rc.x, rc.y, rc.w, rc.h);
      any = true;
    }
  }
  if (!any) {
    box(0, kHomeTop, W, H - kHomeTop);
  }
  u8g2_SetDrawColor(g(), 1);
}

// Blinks the figures in mask, inverted and normal in turn with partial
// refreshes, for kAlertFlashUs. A metric that rises meanwhile joins the
// blinking with its new value, and the kAlertFlashUs start again. With
// `finish`, ends on the normal frame with a full refresh, which clears the
// afterimages the blinking leaves.
void flash_alert(int mask, bool finish) {
  ESP_LOGI(TAG, "air quality alert: blinking%s%s", (mask & ui_model::kAlertCo2) ? " CO2" : "",
           (mask & ui_model::kAlertPm25) ? " PM2.5" : "");
  const bool dark = s_state.settings.dark;
  int64_t end = esp_timer_get_time() + kAlertFlashUs;
  bool inverted = false;
  while (esp_timer_get_time() < end) {
    const int64_t phase_start = esp_timer_get_time();
    const Readings r = readings_get();
    if (r.seq != s_shown_seq) {
      const int joined = alert_rose(r) & ~mask;
      if (joined != 0) {
        ESP_LOGI(TAG, "air quality alert: %s joins", joined == ui_model::kAlertCo2 ? "CO2" : "PM2.5");
        mask |= joined;
        end = phase_start + kAlertFlashUs;
        // Redraw with the new readings, in the current phase.
        s_shown_seq = r.seq;
        s_last_data_us = phase_start;
        u8g2_ClearBuffer(g());
        u8g2_SetDrawColor(g(), 1);
        draw_home(r);
        if (inverted) {
          invert_alert_area(mask);
        }
      }
    }
    invert_alert_area(mask);
    inverted = !inverted;
    if (!epaper::show(epaper::Refresh::Partial, dark)) {
      break;
    }
    const int64_t left_us = kAlertBlinkUs - (esp_timer_get_time() - phase_start);
    if (left_us > 0) {
      vTaskDelay(pdMS_TO_TICKS(static_cast<uint32_t>(left_us / 1000)));
    }
  }
  if (!finish) {
    return;
  }
  if (inverted) {
    invert_alert_area(mask);
  }
  epaper::show(epaper::Refresh::Full, dark);
}

// Draws the current screen. On Home, an alert (Settings > Display > Unhealthy alert On) switches
// to the Summary view for the blinking, then returns to the view that was
// shown with a full refresh.
void render(Redraw redraw) {
  epaper::Refresh mode = epaper::Refresh::Partial;
  if (redraw == Redraw::Full) {
    mode = epaper::Refresh::Full;
  } else if (redraw == Redraw::Fast) {
    mode = epaper::Refresh::Fast;
  }
  u8g2_ClearBuffer(g());
  u8g2_SetDrawColor(g(), 1);
  int flash = 0;
  bool view_back = false;
  const ui_model::View view = s_state.view;
  s_figure_rect[0].w = 0;
  s_figure_rect[1].w = 0;
  if (s_state.screen == ui_model::Screen::Home) {
    const Readings r = readings_get();
    s_shown_seq = r.seq;
    s_last_data_us = esp_timer_get_time();
    s_net_shown = net_shown_now();
    flash = alert_rose(r);
    if (!s_state.settings.alert) {
      flash = 0;
    }
    if (flash != 0 && view != ui_model::View::Summary) {
      s_state.view = ui_model::View::Summary;
      view_back = true;
      if (mode == epaper::Refresh::Partial) {
        mode = epaper::Refresh::Fast;
      }
    }
    draw_home(r);
  } else if (s_state.screen == ui_model::Screen::WifiSetup) {
    draw_wifi_setup();
  } else if (s_state.screen == ui_model::Screen::Confirm) {
    draw_confirm();
  } else if (s_state.screen == ui_model::Screen::SetupChoice) {
    draw_setup_choice();
  } else if (s_state.screen == ui_model::Screen::Status) {
    draw_status();
  } else if (s_state.screen == ui_model::Screen::TouchTest) {
    draw_touch_test();
  } else {
    draw_settings();
  }
  epaper::show(mode, s_state.settings.dark);
  if (flash != 0) {
    flash_alert(flash, !view_back);
  }
  if (view_back) {
    s_state.view = view;
    render(Redraw::Full);
  }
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
  case Pad::Hold:
    return ui_model::Input::Hold;
  default:
    return ui_model::Input::Middle;
  }
}

// Offline mode starts or stops WiFi only at start-up: say so and restart.
void show_restart() {
  u8g2_ClearBuffer(g());
  u8g2_SetDrawColor(g(), 1);
  u8g2_SetFont(g(), u8g2_font_helvB14_tr);
  text_centre(W / 2, 62, "Restarting...");
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_centre(W / 2, 82, s_state.settings.offline ? "WiFi off" : "WiFi on");
  epaper::show(epaper::Refresh::Fast, s_state.settings.dark);
  ESP_LOGI(TAG, "offline mode %s, restarting", s_state.settings.offline ? "on" : "off");
  esp_restart();
}

// Applies one press plus any that queued up meanwhile, so quick presses
// during a refresh end in one repaint.
Redraw apply_presses(Pad first) {
  Redraw redraw = Redraw::None;
  bool changed = false;
  bool restart = false;
  const bool cloud_before = s_state.settings.cloud;
  Pad pad = first;
  do {
    if (pad == Pad::ButtonArmed) {
      s_reset_left = static_cast<int>((board::kButtonResetMs - board::kButtonArmMs) / 1000);
      show_reset_prompt(epaper::Refresh::Fast);
      continue;
    }
    if (pad == Pad::ButtonTick) {
      if (s_reset_left > 1) {
        --s_reset_left;
        show_reset_prompt(epaper::Refresh::Partial);
      }
      continue;
    }
    if (pad == Pad::ButtonCancel) {
      redraw = stronger(redraw, Redraw::Fast);
      continue;
    }
    if (pad == Pad::ButtonReset) {
      factory_reset();
    }
    const ui_model::Result r = ui_model::handle(s_state, to_input(pad));
    if (r.start_calibration) {
      sensors_calibrate_co2();
    }
    if (r.leave_calibration) {
      sensors_cancel_co2_calibration();
    }
    if (r.start_update && !s_state.settings.offline) {
      ota_request();
    }
    if (r.factory_reset) {
      factory_reset();
    }
    redraw = stronger(redraw, r.redraw);
    changed = changed || r.settings_changed;
    restart = restart || r.restart;
    const SetupMode mode = s_state.setup_hotspot ? SetupMode::Hotspot : SetupMode::App;
    if (r.open_portal) {
      wifi_portal_open(mode);
    }
    if (r.switch_portal) {
      wifi_portal_switch(mode);
    }
    if (r.close_portal) {
      wifi_portal_close();
    }
  } while (xQueueReceive(s_pads, &pad, 0) == pdTRUE);
  if (changed) {
    frontlight_set(s_state.settings.frontlight);
    touch_set_led_timeout(kPadLedSeconds[s_state.settings.pad_led_idx % kPadLedCount]);
    sensors_set_abc_days(kAbcDays[s_state.settings.abc_idx % kAbcCount]);
    settings_save(s_state.settings);
  }
  if (s_state.settings.cloud != cloud_before) {
    network_set_cloud(s_state.settings.cloud);
  }
  if (restart) {
    show_restart();
  }
  return redraw;
}

// Adds new readings to the plot data of every span. Each span closes a bucket
// every kSpanSeconds / Trend::kPoints; a bucket with no readings becomes a gap.
void update_trends() {
  const int64_t now = esp_timer_get_time();
  for (int s = 0; s < kSpanCount; ++s) {
    const int64_t bucket_us = static_cast<int64_t>(kSpanSeconds[s] / Trend::kPoints) * 1000000;
    if (s_bucket_end_us[s] == 0) {
      s_bucket_end_us[s] = now + bucket_us;
    }
    while (now >= s_bucket_end_us[s]) {
      for (auto &metric : s_trends) {
        metric[s].close_bucket();
      }
      s_bucket_end_us[s] += bucket_us;
    }
  }
  const Readings r = readings_get();
  if (r.seq == s_trend_seq) {
    return;
  }
  s_trend_seq = r.seq;
  for (int s = 0; s < kSpanCount; ++s) {
    if (r.co2_ok) {
      s_trends[kCo2][s].add(static_cast<float>(r.co2));
    }
    if (r.pm_ok) {
      s_trends[kPm25][s].add(r.pm25);
    }
    if (r.th_ok) {
      s_trends[kTempC][s].add(r.temp_c);
      s_trends[kRh][s].add(r.rh);
    }
  }
}

bool data_due() {
  if (s_state.screen != ui_model::Screen::Home || readings_get().seq == s_shown_seq) {
    return false;
  }
  const int64_t interval_us =
      static_cast<int64_t>(kRefreshSeconds[s_state.settings.refresh_idx]) * 1000000;
  return esp_timer_get_time() - s_last_data_us >= interval_us;
}

// Start-up page: the product name and firmware version at the top, the step
// in progress in the middle, the serial number at the bottom.
void draw_boot(const char *line1, const char *line2) {
  u8g2_ClearBuffer(g());
  u8g2_SetDrawColor(g(), 1);
  u8g2_SetFont(g(), u8g2_font_helvB14_tr);
  text(M, kTitleBase, "AirGradient ONE");
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_right(W - M, kTitleBase - 2, esp_app_get_description()->version);
  box(M, kRuleY, W - 2 * M, 4);
  u8g2_SetFont(g(), u8g2_font_helvB14_tr);
  text_centre(W / 2, 62, line1);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  text_centre(W / 2, 82, line2);
  u8g2_SetFont(g(), u8g2_font_helvR08_tr);
  char sn[24];
  snprintf(sn, sizeof(sn), "S/N %s", s_serial);
  text(M, 116, sn);
}

void show_boot(const char *line1, const char *line2, epaper::Refresh mode) {
  draw_boot(line1, line2);
  epaper::show(mode, s_state.settings.dark);
  ESP_LOGI(TAG, "start-up: %s %s", line1, line2);
}

// True once every CO2, PM and temperature / humidity sensor that was found
// gives a reading.
bool readings_ready(const Readings &r) {
  return r.seq > 0 && (!r.co2_present || r.co2_ok) && (!r.pm_present || r.pm_ok) &&
         (!r.th_present || r.th_ok);
}

// Waits up to timeout_ms for done(), checking every 200 ms.
template <typename Done> bool wait_for(uint32_t timeout_ms, Done done) {
  const int64_t end = esp_timer_get_time() + static_cast<int64_t>(timeout_ms) * 1000;
  while (!done()) {
    if (esp_timer_get_time() >= end) {
      return false;
    }
    vTaskDelay(pdMS_TO_TICKS(200));
  }
  return true;
}

// Start-up steps, as on gen 9: each step is on screen while it runs, and Home
// opens once the sensors give readings. Pads pressed meanwhile are dropped.
void boot_sequence() {
  show_boot("Starting sensors...", "", epaper::Refresh::Full);
  wait_for(board::kBootSensorsMs, [] { return readings_get().seq > 0; });
  char sensors[48];
  ui_model::sensor_status(sensors, sizeof(sensors), readings_get());
  if (std::strcmp(sensors, "All OK") != 0) {
    show_boot("Sensors", sensors, epaper::Refresh::Partial);
    vTaskDelay(pdMS_TO_TICKS(board::kBootMessageMs));
  }

  if (s_state.settings.offline) {
    show_boot("Offline", "WiFi is off", epaper::Refresh::Partial);
    vTaskDelay(pdMS_TO_TICKS(board::kBootMessageMs));
  } else {
    show_boot("Connecting to WiFi...", "", epaper::Refresh::Partial);
    wait_for(board::kWifiConnectTimeoutMs + 2000,
             [] { return network_status().state != NetState::Starting; });
    char ssid[33] = "";
    if (wifi_sta_ssid(ssid, sizeof(ssid))) {
      show_boot("WiFi connected", ssid, epaper::Refresh::Partial);
    } else {
      show_boot("No WiFi", "Set it up in Settings > Network > WiFi setup", epaper::Refresh::Partial);
    }
    vTaskDelay(pdMS_TO_TICKS(board::kBootMessageMs));
  }

  show_boot("Warming up...", "", epaper::Refresh::Partial);
  const int64_t warm_start = esp_timer_get_time();
  wait_for(board::kBootWarmUpMs, [] { return readings_ready(readings_get()); });
  const int64_t shown_ms = (esp_timer_get_time() - warm_start) / 1000;
  if (shown_ms < board::kBootMessageMs) {
    vTaskDelay(pdMS_TO_TICKS(board::kBootMessageMs - shown_ms));
  }

  Pad pad;
  while (s_pads != nullptr && xQueueReceive(s_pads, &pad, 0) == pdTRUE) {
  }
}

ui_model::LedNet to_led_net(NetState state) {
  using ui_model::LedNet;
  switch (state) {
  case NetState::Starting:
    return LedNet::Starting;
  case NetState::Offline:
    return LedNet::Offline;
  case NetState::NoWifi:
    return LedNet::NoWifi;
  case NetState::CloudOff:
    return LedNet::CloudOff;
  case NetState::Connecting:
    return LedNet::Connecting;
  case NetState::NotRegistered:
    return LedNet::NotRegistered;
  case NetState::ServerLost:
    return LedNet::ServerLost;
  default:
    return LedNet::Ok;
  }
}

// LED bar status from the WiFi setup and the network state.
ui_model::LedStatus led_status(ui_model::LedSequence &seq) {
  using ui_model::LedStatus;
  const LedStatus net = ui_model::led_sequence_status(
      seq, to_led_net(network_state()), static_cast<uint32_t>(esp_timer_get_time() / 1000));
  if (wifi_portal_is_open()) {
    switch (wifi_portal_state()) {
    case PortalState::Open:
      return LedStatus::SetupOpen;
    case PortalState::Connecting:
      return LedStatus::SetupJoining;
    case PortalState::Connected:
      return LedStatus::SetupJoined;
    case PortalState::Failed:
      return LedStatus::SetupFailed;
    default:
      break;
    }
  }
  return net;
}

// LED bar task: one frame every kLedPeriodMs (the speed of the running LED),
// from the start-up pages on, independent of the e-paper refreshes.
void led_task(void *) {
  constexpr uint32_t kLedPeriodMs = 100;
  ui_model::LedSequence seq;
  int tick = 0;
  while (true) {
    const Readings r = readings_get();
    ui_model::LedInput in;
    in.mode = s_state.settings.led_mode;
    in.co2_ok = r.co2_ok;
    in.co2 = r.co2;
    in.pm_ok = r.pm_ok;
    in.pm25 = r.pm25;
    in.status = led_status(seq);
    in.tick = tick++;
    ui_model::Rgb colours[ui_model::kLedCount];
    ui_model::led_bar_frame(in, colours);
    led_bar_show(colours, kLedBrightness[s_state.settings.led_level % kLedLevelCount]);
    vTaskDelay(pdMS_TO_TICKS(kLedPeriodMs));
  }
}

void ui_task(void *) {
  boot_sequence();
  render(Redraw::Full);
  ESP_LOGI(TAG, "plot data %u B, free heap %u B, largest block %u B",
           static_cast<unsigned>(sizeof(s_trends)), static_cast<unsigned>(esp_get_free_heap_size()),
           static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
  while (true) {
    update_trends();
    wifi_portal_poll();
    bool cloud = false;
    if (network_take_cloud_change(cloud) && cloud != s_state.settings.cloud) {
      s_state.settings.cloud = cloud;
      settings_save(s_state.settings);
    }
    const uint32_t wait_ms =
        s_state.screen == ui_model::Screen::Status ? kStatusWaitMs : kIdleWaitMs;
    Pad pad;
    if (s_pads != nullptr && xQueueReceive(s_pads, &pad, pdMS_TO_TICKS(wait_ms)) == pdTRUE) {
      const Redraw redraw = apply_presses(pad);
      if (redraw != Redraw::None) {
        render(redraw);
      }
      continue;
    }
    if (s_pads == nullptr) {
      vTaskDelay(pdMS_TO_TICKS(wait_ms));
    }
    const bool icon_changed = s_state.screen == ui_model::Screen::Home &&
                              net_shown_now() != s_net_shown;
    if (data_due() || icon_changed ||
        (s_state.screen == ui_model::Screen::WifiSetup &&
         (wifi_portal_state() != s_portal_shown ||
          wifi_portal_switching() != s_switching_shown)) ||
        (s_state.screen == ui_model::Screen::Status && status_now() != s_status_shown)) {
      render(Redraw::Partial);
    }
  }
}

} // namespace

void ui_start(QueueHandle_t pads) {
  s_pads = pads;
  s_state.settings = settings_load();
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(s_serial, sizeof(s_serial), "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3],
           mac[4], mac[5]);
  frontlight_set(s_state.settings.frontlight);
  touch_set_led_timeout(kPadLedSeconds[s_state.settings.pad_led_idx % kPadLedCount]);
  sensors_set_abc_days(kAbcDays[s_state.settings.abc_idx % kAbcCount]);
  if (!epaper::init()) {
    ESP_LOGE(TAG, "e-paper init failed, UI not started");
    return;
  }
  xTaskCreate(ui_task, "ui", kTaskStack, nullptr, 5, nullptr);
  xTaskCreate(led_task, "led", kLedTaskStack, nullptr, 4, nullptr);
}
