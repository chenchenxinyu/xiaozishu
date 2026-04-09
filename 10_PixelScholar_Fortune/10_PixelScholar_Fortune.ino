/**
 * 10 — 主页保留（111动作+点击音效+blessing），
 * 左滑进入小紫薯图集（多页连续检查），右滑进入抽签页；
 * 五行改为主页面内圆形进度展示。
 */
#include <Wire.h>
#include <Arduino.h>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include "pin_config.h"
#include "lv_conf.h"
#include <lvgl.h>
#include "mascot_111_lvgl.h"
#include "xzs_pages_lvgl.h"

#include "Arduino_GFX_Library.h"
#include "Arduino_DriveBus_Library.h"
#include "XPowersLib.h"
#include "SensorQMI8658.hpp"

#if defined(ESP32)
#include <esp_heap_caps.h>
#endif

#include "HWCDC.h"
HWCDC USBSerial;

/* 复用 09 的音频实现（mu 音效 + ES8311） */
#include "../09_AI_XuanXue_Tamagotchi/es8311.c"
#include "../09_AI_XuanXue_Tamagotchi/touch_audio.cpp"

#define UI_FONT     (&lv_font_simsun_16_cjk)
#define UI_FONT_LG  (&lv_font_montserrat_32)

static uint32_t screenWidth;
static uint32_t screenHeight;
static uint32_t bufSize;
static lv_display_t *disp;
static lv_color_t *disp_draw_buf;
static lv_color_t *disp_rot_buf;   // SW rotation target buffer

static const uint32_t kDispBufLines = 52;
static const int kStarsPerPage = 14;
static lv_obj_t *g_star_objs[420];
static uint16_t g_star_n = 0;

static Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);

static Arduino_CO5300 *gfx = new Arduino_CO5300(bus, LCD_RESET, 0, LCD_WIDTH, LCD_HEIGHT,
                                                22, 0, 0, 0);

static std::shared_ptr<Arduino_IIC_DriveBus> IIC_Bus =
    std::make_shared<Arduino_HWIIC>(IIC_SDA, IIC_SCL, &Wire);

static void Arduino_IIC_Touch_Interrupt(void);

static std::unique_ptr<Arduino_IIC> FT3168(new Arduino_FT3x68(IIC_Bus, FT3168_DEVICE_ADDRESS,
                                                              DRIVEBUS_DEFAULT_VALUE, TP_INT,
                                                              Arduino_IIC_Touch_Interrupt));

static void Arduino_IIC_Touch_Interrupt(void) {
  FT3168->IIC_Interrupt_Flag = true;
}

static lv_obj_t *tv;
static lv_obj_t *page_life;
static lv_obj_t *page_home;
static lv_obj_t *page_draw;
static lv_obj_t *draw_result;
static lv_obj_t *g_jar;
static lv_obj_t *g_home_img;
static lv_obj_t *g_home_touch_layer;
static lv_obj_t *g_fortune_bar;
static lv_obj_t *g_fortune_label;
static lv_obj_t *g_life_img;
static lv_obj_t *g_life_energy_arc;
static lv_obj_t *g_life_energy_label;
static lv_obj_t *g_life_fort_bar;
static lv_obj_t *g_life_fort_label;
static lv_obj_t *g_life_xuan_label;
static lv_obj_t *g_sleep_prog_arc;
static lv_obj_t *g_sleep_prog_label;
static lv_obj_t *g_eat_prog_arc;
static lv_obj_t *g_eat_prog_label;
static lv_timer_t *g_eat_hold_timer = NULL;
static lv_obj_t *g_wuxing_arcs[5];
static lv_obj_t *g_wuxing_val_labels[5];
static lv_obj_t *g_draw_popup;
static lv_obj_t *g_draw_popup_label;
static uint8_t g_home_frame_idx = 0;
static uint32_t g_food_clicks = 0;
static int32_t g_life_points = 0;
static int32_t g_energy = 100;
static int32_t g_wuxing_vals[5] = {72, 55, 68, 48, 61};
static bool g_eat_armed = false;
static uint32_t g_eat_press_start_ms = 0;
static bool g_sleep_mode = false;
static uint8_t g_sleep_taps = 0;

static const lv_image_dsc_t *const kHomeMascotFrames[MASCOT_111_FRAME_COUNT] = {
    &mascot_111_frame_0,
    &mascot_111_frame_1,
    &mascot_111_frame_2,
    &mascot_111_frame_3,
};

static bool g_draw_busy = false;
static XPowersPMU s_pmu_axp2101;
static SensorQMI8658 qmi;
static IMUdata acc;
static bool qmi_ready = false;
static float last_ax = 0.0f, last_ay = 0.0f, last_az = 0.0f;
static uint8_t shake_hits = 0;
static uint32_t last_shake_ms = 0;
static bool g_life_first_entered = false;

static bool board_axp_enable_audio_power(void) {
  if (!s_pmu_axp2101.begin(Wire, AXP2101_SLAVE_ADDRESS, IIC_SDA, IIC_SCL)) {
    USBSerial.println("[PMU] AXP2101 not found");
    return false;
  }
  s_pmu_axp2101.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
  s_pmu_axp2101.clearIrqStatus();
  if (!s_pmu_axp2101.setBLDO1Voltage(3300) || !s_pmu_axp2101.enableBLDO1()) {
    USBSerial.println("[PMU] BLDO1 enable failed");
    return false;
  }
  delay(50);
  return true;
}

static void pass_for_slide(lv_obj_t *obj) {
  if (!obj) return;
  lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_add_flag(obj, LV_OBJ_FLAG_GESTURE_BUBBLE);
}

static uint32_t rand_u32(uint32_t n) {
  if (n == 0) return 0;
  return (uint32_t)(random((long)n));
}

static uint32_t millis_cb(void) {
  return millis();
}

static void my_disp_flush(lv_display_t *disp_drv, const lv_area_t *area, uint8_t *px_map) {
  // LVGL operates in logical landscape space (502x410).
  // flush area coordinates are in logical landscape space.
  // Pixel data is also in logical landscape row-major order.
  // We rotate 90° CW into disp_rot_buf then write to physical portrait screen.
  //
  // Rotation mapping (ROTATION_90):
  //   landscape (lx, ly)  →  portrait (physX = ly, physY = LCD_HEIGHT-1-lx)
  //
  // For dst in portrait row-major order:
  //   dst[ (lw-1-col) * lh + row ] = src[ row * lw + col ]
  //   where lw = logical width, lh = logical height of the flushed area
  //   portrait dest origin: physX1 = area->y1, physY1 = LCD_HEIGHT-1-area->x2

  const int32_t lw = lv_area_get_width(area);
  const int32_t lh = lv_area_get_height(area);
  const uint16_t *src = (const uint16_t *)px_map;

  if (disp_rot_buf) {
    uint16_t *dst = (uint16_t *)disp_rot_buf;
    for (int32_t prow = 0; prow < lw; prow++) {
      // prow in portrait = lw-1-col → col = lw-1-prow
      const int32_t col = lw - 1 - prow;
      for (int32_t pcol = 0; pcol < lh; pcol++) {
        // pcol in portrait = row
        dst[prow * lh + pcol] = src[pcol * lw + col];
      }
    }
    const int32_t physX1 = area->y1;
    const int32_t physY1 = (int32_t)(LCD_HEIGHT - 1) - area->x2;
    gfx->draw16bitRGBBitmap(physX1, physY1, dst, lh, lw);
  } else {
    // fallback (no rotation buffer): write portrait as-is
    gfx->draw16bitRGBBitmap(area->x1, area->y1, src, lw, lh);
  }
  lv_disp_flush_ready(disp_drv);
}

static void my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data) {
  LV_UNUSED(indev);
  int32_t touchX = FT3168->IIC_Read_Device_Value(FT3168->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_X);
  int32_t touchY = FT3168->IIC_Read_Device_Value(FT3168->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_Y);

  if (FT3168->IIC_Interrupt_Flag == true) {
    FT3168->IIC_Interrupt_Flag = false;
    // Pass PHYSICAL portrait coordinates directly.
    // LVGL's indev_pointer_proc() automatically applies ROTATION_90 transform:
    //   lx = ver_res - physY - 1 = LCD_HEIGHT-1-touchY
    //   ly = physX = touchX
    // So we must NOT pre-rotate here.
    data->state = LV_INDEV_STATE_PR;
    data->point.x = touchX;
    data->point.y = touchY;
  } else {
    data->state = LV_INDEV_STATE_REL;
  }
}

static void rounder_event_cb(lv_event_t *e) {
  lv_area_t *area = (lv_area_t *)lv_event_get_param(e);
  int32_t x1 = area->x1;
  int32_t x2 = area->x2;
  int32_t y1 = area->y1;
  int32_t y2 = area->y2;
  area->x1 = (x1 >> 1) << 1;
  area->y1 = (y1 >> 1) << 1;
  area->x2 = ((x2 >> 1) << 1) + 1;
  area->y2 = ((y2 >> 1) << 1) + 1;
}

static void star_twinkle_cb(lv_timer_t *t) {
  LV_UNUSED(t);
  for (uint16_t i = 0; i < g_star_n; i++) {
    lv_obj_t *s = g_star_objs[i];
    if (!s) continue;
    lv_obj_set_style_opa(s, (lv_opa_t)(45 + rand_u32(190)), 0);
  }
}

static void home_mascot_frame_cb(lv_timer_t *t) {
  LV_UNUSED(t);
  if (!g_home_img) return;
  g_home_frame_idx = (uint8_t)((g_home_frame_idx + 1U) % (uint8_t)MASCOT_111_FRAME_COUNT);
  lv_image_set_src(g_home_img, kHomeMascotFrames[g_home_frame_idx]);
}

static lv_obj_t *px_block(lv_obj_t *parent, int32_t w, int32_t h, uint32_t hex_fill,
                         int32_t x, int32_t y) {
  lv_obj_t *b = lv_obj_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(hex_fill), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(b, 0, 0);
  lv_obj_set_pos(b, x, y);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  pass_for_slide(b);
  return b;
}

static void add_starfield(lv_obj_t *page, int stars) {
  const int32_t sw = (int32_t)(screenWidth ? screenWidth : LCD_WIDTH);
  const int32_t sh = (int32_t)(screenHeight ? screenHeight : LCD_HEIGHT);
  for (int i = 0; i < stars; i++) {
    lv_obj_t *s = lv_obj_create(page);
    lv_obj_remove_style_all(s);
    uint32_t sz = 1 + rand_u32(2);
    lv_obj_set_size(s, sz, sz);
    lv_obj_set_style_radius(s, 0, 0);
    uint32_t w = rand_u32(2);
    lv_obj_set_style_bg_color(s, lv_color_hex(w ? 0xFFFFFF : 0xDDE6FF), 0);
    lv_obj_set_style_bg_opa(s, (lv_opa_t)(70 + rand_u32(130)), 0);
    int32_t sx = (int32_t)rand_u32((uint32_t)(sw - sz > 1 ? sw - sz : 1));
    int32_t sy = (int32_t)rand_u32((uint32_t)(sh - sz > 1 ? sh - sz : 1));
    lv_obj_set_pos(s, sx, sy);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    pass_for_slide(s);
    if (g_star_n < sizeof(g_star_objs) / sizeof(g_star_objs[0])) {
      g_star_objs[g_star_n++] = s;
    }
    lv_obj_move_background(s);
  }
}

static void style_page_base(lv_obj_t *page) {
  lv_obj_set_style_bg_color(page, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(page, 0, 0);
  pass_for_slide(page);
}

static void label_no_click(lv_obj_t *lb) {
  if (lb) lv_obj_remove_flag(lb, LV_OBJ_FLAG_CLICKABLE);
}

// xzs_frames is generated from filenames sorted lexicographically.
static const uint32_t IDX_DINNER1 = 4;
static const uint32_t IDX_DINNER2 = 5;
static const uint32_t IDX_FIX_NETWORK = 8;
static const uint32_t IDX_AWARD1 = 0;
static const uint32_t IDX_AWARD2 = 1;
static const uint32_t IDX_TENT = 10;

static int32_t clamp_energy(int32_t v) {
  if (v < 0) return 0;
  if (v > 100) return 100;
  return v;
}

static void refresh_energy_ui(void) {
  if (g_life_energy_arc) lv_bar_set_value(g_life_energy_arc, g_energy, LV_ANIM_ON);
  if (g_life_energy_label) {
    char buf[24];
    snprintf(buf, sizeof(buf), "energy %d", (int)g_energy);
    lv_label_set_text(g_life_energy_label, buf);
  }
}

static void refresh_life_fortune_ui(void) {
  if (g_life_points < 0) g_life_points = 0;
  if (g_life_points > 100) g_life_points = 100;
  if (g_life_fort_bar) lv_bar_set_value(g_life_fort_bar, g_life_points, LV_ANIM_ON);
  if (g_life_fort_label) {
    char buf[24];
    snprintf(buf, sizeof(buf), "point %d", (int)g_life_points);
    lv_label_set_text(g_life_fort_label, buf);
  }
  if (g_life_xuan_label) {
    int32_t total = 0;
    for (int i = 0; i < 5; i++) total += g_wuxing_vals[i];
    char buf[32];
    snprintf(buf, sizeof(buf), "china buff %d", (int)total);
    lv_label_set_text(g_life_xuan_label, buf);
  }
}

static void refresh_wuxing_ui(void) {
  for (int i = 0; i < 5; i++) {
    if (g_wuxing_vals[i] < 0) g_wuxing_vals[i] = 0;
    if (g_wuxing_vals[i] > 100) g_wuxing_vals[i] = 100;
    if (g_wuxing_arcs[i]) lv_arc_set_value(g_wuxing_arcs[i], g_wuxing_vals[i]);
    if (g_wuxing_val_labels[i]) {
      char vb[8];
      snprintf(vb, sizeof(vb), "%d", (int)g_wuxing_vals[i]);
      lv_label_set_text(g_wuxing_val_labels[i], vb);
    }
  }
}

static void wuxing_add_from_merit(void) {
  const uint32_t idx = rand_u32(5);
  g_wuxing_vals[idx] += 1;
  refresh_wuxing_ui();
}

static void wuxing_reduce_low_energy(void) {
  for (int i = 0; i < 5; i++) g_wuxing_vals[i] -= 3;
  refresh_wuxing_ui();
}

static uint32_t pick_life_random_frame(void) {
  // 玄学越高，断网概率越低：fix_prob = 50 - avg/2，最低5%
  int32_t avg = 0;
  for (int i = 0; i < 5; i++) avg += g_wuxing_vals[i];
  avg /= 5;
  int32_t fix_prob = 50 - avg / 2;
  if (fix_prob < 5) fix_prob = 5;
  if (fix_prob > 50) fix_prob = 50;
  if ((int32_t)rand_u32(100) < fix_prob) return IDX_FIX_NETWORK;

  // 其他情况：award1 只作为积分达标奖励，不参与日常随机
  uint32_t pool[32];
  uint32_t n = 0;
  for (uint32_t i = 0; i < XZS_PAGE_COUNT; i++) {
    if (i == IDX_FIX_NETWORK || i == IDX_AWARD1) continue;
    const uint32_t w = (i == IDX_AWARD1 || i == IDX_AWARD2) ? 1U : 2U;
    for (uint32_t k = 0; k < w && n < 32; k++) pool[n++] = i;
  }
  if (n == 0) return IDX_TENT;
  return pool[rand_u32(n)];
}

static void set_life_image_by_index(uint32_t idx) {
  if (!g_life_img || idx >= XZS_PAGE_COUNT) return;
  lv_image_set_src(g_life_img, xzs_frames[idx]);
}

static void life_gain_energy(int32_t add) {
  g_energy = clamp_energy(g_energy + add);
  refresh_energy_ui();
}

static void life_add_points(int32_t add) {
  g_life_points += add;
  if (g_life_points > 100) g_life_points = 100;
  if (g_life_points < 0) g_life_points = 0;
  refresh_life_fortune_ui();
  if (g_life_points >= 100) {
    set_life_image_by_index(IDX_AWARD1);
  }
}

static void sleep_progress_update(void) {
  if (!g_sleep_prog_arc || !g_sleep_prog_label) return;
  const int32_t pct = (int32_t)g_sleep_taps * 20;
  lv_arc_set_value(g_sleep_prog_arc, pct);
  char b[24];
  snprintf(b, sizeof(b), "%u/5", (unsigned)g_sleep_taps);
  lv_label_set_text(g_sleep_prog_label, b);
}

static void sleep_progress_show(bool show) {
  if (!g_sleep_prog_arc || !g_sleep_prog_label) return;
  if (show) {
    lv_obj_clear_flag(g_sleep_prog_arc, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(g_sleep_prog_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_sleep_prog_arc);
    lv_obj_move_foreground(g_sleep_prog_label);
    sleep_progress_update();
  } else {
    lv_obj_add_flag(g_sleep_prog_arc, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g_sleep_prog_label, LV_OBJ_FLAG_HIDDEN);
  }
}

static void eat_progress_show(bool show) {
  if (!g_eat_prog_arc || !g_eat_prog_label) return;
  if (show) {
    lv_arc_set_value(g_eat_prog_arc, 0);
    lv_label_set_text(g_eat_prog_label, "0s");
    lv_obj_clear_flag(g_eat_prog_arc, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(g_eat_prog_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_eat_prog_arc);
    lv_obj_move_foreground(g_eat_prog_label);
  } else {
    lv_obj_add_flag(g_eat_prog_arc, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g_eat_prog_label, LV_OBJ_FLAG_HIDDEN);
  }
}

static void eat_hold_tick_cb(lv_timer_t *t) {
  LV_UNUSED(t);
  if (!g_eat_armed || g_eat_press_start_ms == 0) {
    eat_progress_show(false);
    if (g_eat_hold_timer) { lv_timer_delete(g_eat_hold_timer); g_eat_hold_timer = NULL; }
    return;
  }
  const uint32_t held = millis() - g_eat_press_start_ms;
  const int32_t pct = (int32_t)(held * 100 / 3000);
  const int32_t clamped = pct > 100 ? 100 : pct;
  if (g_eat_prog_arc) lv_arc_set_value(g_eat_prog_arc, clamped);
  if (g_eat_prog_label) {
    char b[8];
    snprintf(b, sizeof(b), "%us", (unsigned)(held / 1000));
    lv_label_set_text(g_eat_prog_label, b);
  }
  if (held >= 3000) {
    g_eat_armed = false;
    g_eat_press_start_ms = 0;
    lv_arc_set_value(g_eat_prog_arc, 100);
    if (g_eat_hold_timer) { lv_timer_delete(g_eat_hold_timer); g_eat_hold_timer = NULL; }
    lv_timer_t *done = lv_timer_create([](lv_timer_t *tt) {
      eat_progress_show(false);
      lv_timer_delete(tt);
    }, 600, NULL);
    LV_UNUSED(done);
    life_gain_energy(10);
    life_add_points(10);
  }
}

static void on_life_eat_click(lv_event_t *e) {
  LV_UNUSED(e);
  const uint32_t idx = (rand_u32(2) == 0) ? IDX_DINNER1 : IDX_DINNER2;
  set_life_image_by_index(idx);
  g_eat_armed = true;
  g_eat_press_start_ms = 0;
  eat_progress_show(true);
}

static void on_life_eat_pressed(lv_event_t *e) {
  LV_UNUSED(e);
  if (!g_eat_armed) return;
  g_eat_press_start_ms = millis();
  if (g_eat_hold_timer) lv_timer_delete(g_eat_hold_timer);
  g_eat_hold_timer = lv_timer_create(eat_hold_tick_cb, 80, NULL);
}

static void on_life_eat_released(lv_event_t *e) {
  LV_UNUSED(e);
  if (g_eat_hold_timer) { lv_timer_delete(g_eat_hold_timer); g_eat_hold_timer = NULL; }
  g_eat_press_start_ms = 0;
  // 松手但未满3秒：圆圈归零、保持可再次长按
  if (g_eat_armed && g_eat_prog_arc) lv_arc_set_value(g_eat_prog_arc, 0);
  if (g_eat_armed && g_eat_prog_label) lv_label_set_text(g_eat_prog_label, "0s");
}

static void on_life_sleep_click(lv_event_t *e) {
  LV_UNUSED(e);
  set_life_image_by_index(IDX_TENT);
  // 进入睡觉状态：需要连续点击5次页面
  g_sleep_mode = true;
  g_sleep_taps = 0;
  sleep_progress_show(true);
}

static void on_life_page_tap(lv_event_t *e) {
  LV_UNUSED(e);
  if (!g_sleep_mode) return;
  if (g_sleep_taps < 5) g_sleep_taps++;
  sleep_progress_update();
  if (g_sleep_taps >= 5) {
    g_sleep_mode = false;
    sleep_progress_show(false);
    life_gain_energy(10);
    life_add_points(10);
  }
}

static void life_enter_random_refresh(void) {
  const uint32_t idx = pick_life_random_frame();
  set_life_image_by_index(idx);
  if (idx == IDX_FIX_NETWORK) {
    g_energy = clamp_energy(g_energy - 20);
    refresh_energy_ui();
    if (g_energy < 30) wuxing_reduce_low_energy();
  } else {
    // 非断网页：额外 +5 能量
    life_gain_energy(5);
  }
}

static void on_tile_changed(lv_event_t *e) {
  LV_UNUSED(e);
  if (!tv || !page_life) return;
  lv_obj_t *active = lv_tileview_get_tile_active(tv);
  if (active == page_life) {
    if (!g_life_first_entered) {
      g_life_first_entered = true;
      life_enter_random_refresh();
    } else {
      life_enter_random_refresh();
    }
    refresh_life_fortune_ui();
  }
}

static void spawn_plus10_hint(lv_obj_t *parent) {
  lv_obj_t *lb = lv_label_create(parent);
  lv_label_set_text(lb, "+10");
  lv_obj_set_style_text_font(lb, &lv_font_montserrat_48, 0);
  lv_obj_set_style_text_color(lb, lv_color_hex(0xFFD54F), 0);
  lv_obj_set_style_text_opa(lb, LV_OPA_COVER, 0);
  lv_obj_align(lb, LV_ALIGN_TOP_MID, (int32_t)rand_u32(61) - 30, 20);
  lv_obj_move_foreground(lb);

  lv_anim_t a1;
  lv_anim_init(&a1);
  lv_anim_set_var(&a1, lb);
  lv_anim_set_time(&a1, 2000);
  lv_anim_set_values(&a1, lv_obj_get_y(lb), lv_obj_get_y(lb) - 18);
  lv_anim_set_path_cb(&a1, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a1, (lv_anim_exec_xcb_t)lv_obj_set_y);
  lv_anim_start(&a1);

  lv_anim_t a2;
  lv_anim_init(&a2);
  lv_anim_set_var(&a2, lb);
  lv_anim_set_time(&a2, 2000);
  lv_anim_set_values(&a2, (int32_t)LV_OPA_COVER, 0);
  lv_anim_set_exec_cb(&a2, (lv_anim_exec_xcb_t)lv_obj_set_style_text_opa);
  lv_anim_set_ready_cb(&a2, [](lv_anim_t *a) {
    lv_obj_t *o = (lv_obj_t *)a->var;
    if (o) lv_obj_delete(o);
  });
  lv_anim_start(&a2);
}

static void on_food_click(lv_event_t *e) {
  LV_UNUSED(e);
  g_food_clicks++;
  uint32_t step = g_food_clicks % 10;
  uint32_t pct = (step == 0) ? 100 : (step * 10);
  if (g_fortune_bar) lv_bar_set_value(g_fortune_bar, (int32_t)pct, LV_ANIM_ON);
  if (g_fortune_label) {
    char buf[24];
    snprintf(buf, sizeof(buf), "blessing %u%%", (unsigned)pct);
    lv_label_set_text(g_fortune_label, buf);
  }
  wuxing_add_from_merit();
  refresh_life_fortune_ui();
  spawn_plus10_hint(page_home);
  touch_audio_play_mu();
}

static void build_wuxing_circles(lv_obj_t *page) {
  const char *names[] = { "金", "木", "水", "火", "土" };
  const uint32_t cols[] = { 0xFFD54F, 0x66BB6A, 0x42A5F5, 0xEF5350, 0xBCAAA4 };

  lv_obj_t *panel = lv_obj_create(page);
  lv_obj_set_size(panel, 230, 106);
  lv_obj_align(panel, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_obj_set_style_bg_color(panel, lv_color_hex(0x0F0F0F), 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_70, 0);
  lv_obj_set_style_border_width(panel, 1, 0);
  lv_obj_set_style_border_color(panel, lv_color_hex(0x2D2D2D), 0);
  lv_obj_set_style_radius(panel, 6, 0);
  lv_obj_set_style_pad_all(panel, 8, 0);
  lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  pass_for_slide(panel);

  for (int i = 0; i < 5; i++) {
    lv_obj_t *cell = lv_obj_create(panel);
    lv_obj_remove_style_all(cell);
    lv_obj_set_size(cell, 40, 86);
    lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
    pass_for_slide(cell);

    lv_obj_t *arc = lv_arc_create(cell);
    lv_obj_set_size(arc, 36, 36);
    lv_obj_align(arc, LV_ALIGN_TOP_MID, 0, 0);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, g_wuxing_vals[i]);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_set_style_arc_width(arc, 4, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 4, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(0x262626), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(cols[i]), LV_PART_INDICATOR);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_SCROLLABLE);
    pass_for_slide(arc);
    g_wuxing_arcs[i] = arc;

    lv_obj_t *nm = lv_label_create(cell);
    lv_label_set_text(nm, names[i]);
    lv_obj_set_style_text_font(nm, UI_FONT, 0);
    lv_obj_set_style_text_color(nm, lv_color_hex(cols[i]), 0);
    lv_obj_align(nm, LV_ALIGN_TOP_MID, 0, 40);
    label_no_click(nm);

    char vb[8];
    snprintf(vb, sizeof(vb), "%u", (unsigned)g_wuxing_vals[i]);
    lv_obj_t *vl = lv_label_create(cell);
    lv_label_set_text(vl, vb);
    lv_obj_set_style_text_font(vl, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(vl, lv_color_hex(0xE0E0E0), 0);
    lv_obj_align(vl, LV_ALIGN_TOP_MID, 0, 58);
    label_no_click(vl);
    g_wuxing_val_labels[i] = vl;
  }
}

static void build_pixel_home(lv_obj_t *page) {
  const int32_t mw = (int32_t)mascot_111_frame_0.header.w;
  const int32_t mh = (int32_t)mascot_111_frame_0.header.h;
  lv_obj_t *holder = lv_obj_create(page);
  lv_obj_remove_style_all(holder);
  lv_obj_set_size(holder, (int32_t)(mw * 1.2f), (int32_t)(mh * 1.2f));
  lv_obj_set_style_bg_opa(holder, LV_OPA_0, 0);
  lv_obj_align(holder, LV_ALIGN_CENTER, 0, -30);
  lv_obj_remove_flag(holder, LV_OBJ_FLAG_SCROLLABLE);
  pass_for_slide(holder);

  g_home_img = lv_image_create(holder);
  g_home_frame_idx = 0;
  lv_image_set_src(g_home_img, kHomeMascotFrames[0]);
  lv_obj_center(g_home_img);
  lv_obj_remove_flag(g_home_img, LV_OBJ_FLAG_CLICKABLE);

  g_fortune_label = lv_label_create(page);
  lv_label_set_text(g_fortune_label, "blessing 0%");
  lv_obj_set_style_text_font(g_fortune_label, &lv_font_montserrat_40, 0);
  lv_obj_set_style_text_color(g_fortune_label, lv_color_hex(0xE8E8E8), 0);
  lv_obj_align(g_fortune_label, LV_ALIGN_BOTTOM_MID, 0, -132);
  label_no_click(g_fortune_label);

  g_fortune_bar = lv_bar_create(page);
  lv_obj_set_size(g_fortune_bar, 220, 16);
  lv_obj_align(g_fortune_bar, LV_ALIGN_BOTTOM_MID, 0, -110);
  lv_bar_set_range(g_fortune_bar, 0, 100);
  lv_bar_set_value(g_fortune_bar, 0, LV_ANIM_OFF);
  lv_obj_set_style_radius(g_fortune_bar, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(g_fortune_bar, 0, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(g_fortune_bar, lv_color_hex(0x1A1A1A), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(g_fortune_bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(g_fortune_bar, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(g_fortune_bar, lv_color_hex(0x666666), LV_PART_MAIN);
  lv_obj_set_style_bg_color(g_fortune_bar, lv_color_hex(0xFFD54F), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(g_fortune_bar, LV_OPA_COVER, LV_PART_INDICATOR);
  pass_for_slide(g_fortune_bar);

  build_wuxing_circles(page);
}

static lv_obj_t *make_life_btn(lv_obj_t *page, const char *txt, uint32_t bg_col, uint32_t border_col,
                               int32_t y_ofs, lv_event_cb_t cb) {
  lv_obj_t *btn = lv_button_create(page);
  lv_obj_set_size(btn, 80, 48);
  lv_obj_align(btn, LV_ALIGN_LEFT_MID, 8, y_ofs);
  lv_obj_set_style_radius(btn, 6, 0);
  lv_obj_set_style_bg_color(btn, lv_color_hex(bg_col), 0);
  lv_obj_set_style_shadow_width(btn, 0, 0);
  lv_obj_set_style_border_width(btn, 2, 0);
  lv_obj_set_style_border_color(btn, lv_color_hex(border_col), 0);
  lv_obj_add_flag(btn, LV_OBJ_FLAG_PRESS_LOCK);
  lv_obj_add_flag(btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_move_foreground(btn);
  lv_obj_t *lb = lv_label_create(btn);
  lv_label_set_text(lb, txt);
  lv_obj_set_style_text_font(lb, UI_FONT_LG, 0);
  lv_obj_center(lb);
  label_no_click(lb);
  return btn;
}

static void build_life_page(lv_obj_t *page) {
  // ── top bar (full width, 52px tall) ─────────────────────────────────────
  lv_obj_t *topbar = lv_obj_create(page);
  lv_obj_remove_style_all(topbar);
  lv_obj_set_size(topbar, LV_PCT(92), 52);
  lv_obj_align(topbar, LV_ALIGN_TOP_MID, 0, 8);
  lv_obj_set_style_bg_color(topbar, lv_color_hex(0x111111), 0);
  lv_obj_set_style_bg_opa(topbar, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(topbar, 6, 0);
  lv_obj_remove_flag(topbar, LV_OBJ_FLAG_SCROLLABLE);
  pass_for_slide(topbar);

  g_life_fort_label = lv_label_create(topbar);
  lv_label_set_text(g_life_fort_label, "point 0");
  lv_obj_set_style_text_font(g_life_fort_label, UI_FONT_LG, 0);
  lv_obj_set_style_text_color(g_life_fort_label, lv_color_hex(0xFFD54F), 0);
  lv_obj_align(g_life_fort_label, LV_ALIGN_LEFT_MID, 12, 3);
  label_no_click(g_life_fort_label);

  g_life_fort_bar = lv_bar_create(topbar);
  lv_obj_set_size(g_life_fort_bar, 170, 10);
  lv_obj_align(g_life_fort_bar, LV_ALIGN_LEFT_MID, 12, 18);
  lv_bar_set_range(g_life_fort_bar, 0, 100);
  lv_bar_set_value(g_life_fort_bar, 0, LV_ANIM_OFF);
  lv_obj_set_style_radius(g_life_fort_bar, 2, LV_PART_MAIN);
  lv_obj_set_style_radius(g_life_fort_bar, 2, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(g_life_fort_bar, lv_color_hex(0x2A2A2A), LV_PART_MAIN);
  lv_obj_set_style_border_width(g_life_fort_bar, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(g_life_fort_bar, lv_color_hex(0x555555), LV_PART_MAIN);
  lv_obj_set_style_bg_color(g_life_fort_bar, lv_color_hex(0xFFD54F), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(g_life_fort_bar, LV_OPA_COVER, LV_PART_INDICATOR);
  pass_for_slide(g_life_fort_bar);

  g_life_xuan_label = lv_label_create(topbar);
  lv_label_set_text(g_life_xuan_label, "china buff 0");
  lv_obj_set_style_text_font(g_life_xuan_label, UI_FONT_LG, 0);
  lv_obj_set_style_text_color(g_life_xuan_label, lv_color_hex(0xCE93D8), 0);
  lv_obj_align(g_life_xuan_label, LV_ALIGN_RIGHT_MID, -12, 10);
  label_no_click(g_life_xuan_label);

  // ── left column: eat + sleep buttons (below top bar) ────────────────────
  lv_obj_t *eat_btn = make_life_btn(page, "eat",   0x3FA34D, 0x9BE564, -44, on_life_eat_click);
  lv_obj_t *sleep_btn = make_life_btn(page, "sleep", 0x4C6FFF, 0xA7B8FF,  44, on_life_sleep_click);
  lv_obj_add_event_cb(eat_btn, on_life_eat_pressed, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(eat_btn, on_life_eat_released, LV_EVENT_RELEASED, NULL);

  // ── status image (center of content area) ───────────────────────────────
  g_life_img = lv_image_create(page);
  lv_obj_align(g_life_img, LV_ALIGN_CENTER, 40, 20);
  set_life_image_by_index(IDX_TENT);
  pass_for_slide(g_life_img);

  // ── energy long progress bar (bottom) ───────────────────────────────────
  g_life_energy_arc = lv_bar_create(page);
  lv_obj_set_size(g_life_energy_arc, 250, 14);
  lv_obj_align(g_life_energy_arc, LV_ALIGN_BOTTOM_MID, 14, -16);
  lv_bar_set_range(g_life_energy_arc, 0, 100);
  lv_bar_set_value(g_life_energy_arc, 100, LV_ANIM_OFF);
  lv_obj_set_style_radius(g_life_energy_arc, 3, LV_PART_MAIN);
  lv_obj_set_style_radius(g_life_energy_arc, 3, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(g_life_energy_arc, lv_color_hex(0x222222), LV_PART_MAIN);
  lv_obj_set_style_border_width(g_life_energy_arc, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(g_life_energy_arc, lv_color_hex(0x555555), LV_PART_MAIN);
  lv_obj_set_style_bg_color(g_life_energy_arc, lv_color_hex(0x7CFC00), LV_PART_INDICATOR);
  lv_obj_clear_flag(g_life_energy_arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(g_life_energy_arc, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_remove_flag(g_life_energy_arc, LV_OBJ_FLAG_SCROLLABLE);

  g_life_energy_label = lv_label_create(page);
  lv_label_set_text(g_life_energy_label, "energy 100");
  lv_obj_set_style_text_font(g_life_energy_label, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(g_life_energy_label, lv_color_hex(0x7CFC00), 0);
  lv_obj_align_to(g_life_energy_label, g_life_energy_arc, LV_ALIGN_OUT_TOP_LEFT, 0, -4);
  label_no_click(g_life_energy_label);

  // 吃饭长按进度圈（隐藏，eat click 后出现）
  g_eat_prog_arc = lv_arc_create(page);
  lv_obj_set_size(g_eat_prog_arc, 82, 82);
  lv_obj_align(g_eat_prog_arc, LV_ALIGN_CENTER, 110, 50);
  lv_arc_set_range(g_eat_prog_arc, 0, 100);
  lv_arc_set_value(g_eat_prog_arc, 0);
  lv_arc_set_bg_angles(g_eat_prog_arc, 0, 360);
  lv_obj_remove_style(g_eat_prog_arc, NULL, LV_PART_KNOB);
  lv_obj_set_style_arc_width(g_eat_prog_arc, 8, LV_PART_MAIN);
  lv_obj_set_style_arc_width(g_eat_prog_arc, 8, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(g_eat_prog_arc, lv_color_hex(0x2A2A2A), LV_PART_MAIN);
  lv_obj_set_style_arc_color(g_eat_prog_arc, lv_color_hex(0x3FA34D), LV_PART_INDICATOR);
  lv_obj_add_flag(g_eat_prog_arc, LV_OBJ_FLAG_HIDDEN);
  pass_for_slide(g_eat_prog_arc);

  g_eat_prog_label = lv_label_create(page);
  lv_label_set_text(g_eat_prog_label, "0s");
  lv_obj_set_style_text_font(g_eat_prog_label, &lv_font_montserrat_32, 0);
  lv_obj_set_style_text_color(g_eat_prog_label, lv_color_hex(0x9BE564), 0);
  lv_obj_align_to(g_eat_prog_label, g_eat_prog_arc, LV_ALIGN_CENTER, 0, 0);
  lv_obj_add_flag(g_eat_prog_label, LV_OBJ_FLAG_HIDDEN);
  label_no_click(g_eat_prog_label);

  // 睡觉任务进度圈（弹出）
  g_sleep_prog_arc = lv_arc_create(page);
  lv_obj_set_size(g_sleep_prog_arc, 82, 82);
  lv_obj_align(g_sleep_prog_arc, LV_ALIGN_CENTER, 110, -20);
  lv_arc_set_range(g_sleep_prog_arc, 0, 100);
  lv_arc_set_value(g_sleep_prog_arc, 0);
  lv_arc_set_bg_angles(g_sleep_prog_arc, 0, 360);
  lv_obj_remove_style(g_sleep_prog_arc, NULL, LV_PART_KNOB);
  lv_obj_set_style_arc_width(g_sleep_prog_arc, 8, LV_PART_MAIN);
  lv_obj_set_style_arc_width(g_sleep_prog_arc, 8, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(g_sleep_prog_arc, lv_color_hex(0x2A2A2A), LV_PART_MAIN);
  lv_obj_set_style_arc_color(g_sleep_prog_arc, lv_color_hex(0x4C6FFF), LV_PART_INDICATOR);
  lv_obj_add_flag(g_sleep_prog_arc, LV_OBJ_FLAG_HIDDEN);
  pass_for_slide(g_sleep_prog_arc);

  g_sleep_prog_label = lv_label_create(page);
  lv_label_set_text(g_sleep_prog_label, "0/5");
  lv_obj_set_style_text_font(g_sleep_prog_label, &lv_font_montserrat_32, 0);
  lv_obj_set_style_text_color(g_sleep_prog_label, lv_color_hex(0xDDE3FF), 0);
  lv_obj_align_to(g_sleep_prog_label, g_sleep_prog_arc, LV_ALIGN_CENTER, 0, 0);
  lv_obj_add_flag(g_sleep_prog_label, LV_OBJ_FLAG_HIDDEN);
  label_no_click(g_sleep_prog_label);

  // 右侧竖版大字
  lv_obj_t *hack_title = lv_label_create(page);
  lv_label_set_text(hack_title, "H\nA\nC\nK\nA\nT\nH\nO\nN");
  lv_obj_set_style_text_font(hack_title, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_color(hack_title, lv_color_hex(0x39FF14), 0);
  lv_obj_set_style_text_align(hack_title, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(hack_title, LV_ALIGN_RIGHT_MID, -26, -8);
  label_no_click(hack_title);

  // 页面点击用于 sleep 的5连点任务
  lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(page, on_life_page_tap, LV_EVENT_CLICKED, NULL);
  lv_obj_move_foreground(eat_btn);
  lv_obj_move_foreground(sleep_btn);
  LV_UNUSED(sleep_btn);
}

static const char *kLots[] = {
    "今天好心情，事事都可成。",
    "多静一会，明天更好。",
    "朋友多，笑口开。",
    "勤学自有功。",
    "云开见月，一步一步来。",
    "百事小心，平安就好。",
};

static void hide_draw_popup_cb(lv_timer_t *t) {
  if (g_draw_popup) lv_obj_add_flag(g_draw_popup, LV_OBJ_FLAG_HIDDEN);
  lv_timer_delete(t);
}

static void show_draw_popup(const char *txt) {
  if (!g_draw_popup || !g_draw_popup_label) return;
  lv_label_set_text(g_draw_popup_label, txt);
  lv_obj_clear_flag(g_draw_popup, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(g_draw_popup);
  lv_timer_create(hide_draw_popup_cb, 10000, NULL);
}

static void draw_shake_finished_cb(lv_anim_t *a) {
  LV_UNUSED(a);
  g_draw_busy = false;
  if (g_jar) lv_obj_set_style_translate_x(g_jar, 0, 0);
  const size_t n = sizeof(kLots) / sizeof(kLots[0]);
  const uint32_t i = rand_u32((uint32_t)n);
  show_draw_popup(kLots[i]);
}

static void trigger_draw_lots(void) {
  if (g_draw_busy || !g_jar) return;
  g_draw_busy = true;

  lv_obj_set_style_transform_pivot_x(g_jar, lv_obj_get_width(g_jar) / 2, 0);
  lv_obj_set_style_transform_pivot_y(g_jar, lv_obj_get_height(g_jar) / 2, 0);

  lv_anim_t an;
  lv_anim_init(&an);
  lv_anim_set_var(&an, g_jar);
  lv_anim_set_values(&an, 0, 14);
  lv_anim_set_time(&an, 55);
  lv_anim_set_playback_time(&an, 55);
  lv_anim_set_repeat_count(&an, 5);
  lv_anim_set_path_cb(&an, lv_anim_path_linear);
  lv_anim_set_exec_cb(&an, (lv_anim_exec_xcb_t)lv_obj_set_style_translate_x);
  lv_anim_set_ready_cb(&an, draw_shake_finished_cb);
  lv_anim_start(&an);
}

static void process_shake_draw(void) {
  if (!qmi_ready) return;
  if (lv_tileview_get_tile_active(tv) != page_draw) return;
  if (!qmi.getAccelerometer(acc.x, acc.y, acc.z)) return;

  const float jerk = fabsf(acc.x - last_ax) + fabsf(acc.y - last_ay) + fabsf(acc.z - last_az);
  last_ax = acc.x;
  last_ay = acc.y;
  last_az = acc.z;

  const uint32_t now = millis();
  if (now - last_shake_ms < 900) return;

  if (jerk > 1.7f) {
    if (shake_hits < 3) shake_hits++;
  } else if (shake_hits > 0) {
    shake_hits--;
  }

  if (shake_hits >= 1) {
    shake_hits = 0;
    last_shake_ms = now;
    trigger_draw_lots();
  }
}

static void build_ui(void) {
  lv_obj_t *root = lv_scr_act();
  lv_obj_set_style_bg_color(root, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(root, 0, 0);

  tv = lv_tileview_create(root);
  lv_obj_set_size(tv, LV_PCT(100), LV_PCT(100));
  lv_obj_set_scroll_dir(tv, LV_DIR_HOR);
  const int32_t life_col = 0;
  const int32_t home_col = 1;
  const int32_t draw_col = 2;

  page_life = lv_tileview_add_tile(tv, life_col, 0, LV_DIR_HOR);
  page_home = lv_tileview_add_tile(tv, home_col, 0, LV_DIR_HOR);
  page_draw = lv_tileview_add_tile(tv, draw_col, 0, LV_DIR_HOR);

  style_page_base(page_life);
  style_page_base(page_home);
  style_page_base(page_draw);

  add_starfield(page_life, kStarsPerPage + 8);
  add_starfield(page_home, kStarsPerPage + 8);
  add_starfield(page_draw, kStarsPerPage + 8);

  build_life_page(page_life);
  build_pixel_home(page_home);

  g_home_touch_layer = lv_obj_create(page_home);
  lv_obj_remove_style_all(g_home_touch_layer);
  lv_obj_set_size(g_home_touch_layer, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_opa(g_home_touch_layer, LV_OPA_0, 0);
  lv_obj_center(g_home_touch_layer);
  lv_obj_remove_flag(g_home_touch_layer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(g_home_touch_layer, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(g_home_touch_layer, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_add_flag(g_home_touch_layer, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(g_home_touch_layer, on_food_click, LV_EVENT_CLICKED, NULL);

  lv_obj_t *dr_title = lv_label_create(page_draw);
  lv_label_set_text(dr_title, "draw lots");
  lv_obj_set_style_text_font(dr_title, UI_FONT_LG, 0);
  lv_obj_set_style_text_color(dr_title, lv_color_hex(0xCE93D8), 0);
  lv_obj_align(dr_title, LV_ALIGN_TOP_MID, 0, 16);
  label_no_click(dr_title);

  g_jar = lv_obj_create(page_draw);
  lv_obj_remove_style_all(g_jar);
  lv_obj_set_size(g_jar, 116, 148);
  lv_obj_set_style_radius(g_jar, 0, 0);
  lv_obj_set_style_bg_color(g_jar, lv_color_hex(0x8D6E63), 0);
  lv_obj_set_style_bg_opa(g_jar, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_jar, 3, 0);
  lv_obj_set_style_border_color(g_jar, lv_color_hex(0xBCAAA4), 0);
  lv_obj_align(g_jar, LV_ALIGN_CENTER, 0, -32);
  lv_obj_remove_flag(g_jar, LV_OBJ_FLAG_SCROLLABLE);
  pass_for_slide(g_jar);

  for (int i = 0; i < 7; i++) {
    px_block(g_jar, 5, 100, 0x5D4037, 18 + i * 14, 28);
  }
  px_block(g_jar, 84, 12, 0xA1887F, 16, 18);

  draw_result = NULL;

  lv_obj_t *shake_tip = lv_label_create(page_draw);
  lv_label_set_text(shake_tip, "shake to draw");
  lv_obj_set_style_text_font(shake_tip, &lv_font_montserrat_32, 0);
  lv_obj_set_style_text_color(shake_tip, lv_color_hex(0xB9A7FF), 0);
  lv_obj_align(shake_tip, LV_ALIGN_BOTTOM_MID, 0, -24);
  label_no_click(shake_tip);

  g_draw_popup = lv_obj_create(page_draw);
  lv_obj_set_size(g_draw_popup, LV_PCT(88), 96);
  lv_obj_align(g_draw_popup, LV_ALIGN_CENTER, 0, 8);
  lv_obj_set_style_bg_color(g_draw_popup, lv_color_hex(0xFF4D6D), 0);
  lv_obj_set_style_bg_opa(g_draw_popup, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_draw_popup, 3, 0);
  lv_obj_set_style_border_color(g_draw_popup, lv_color_hex(0xFFD166), 0);
  lv_obj_set_style_shadow_width(g_draw_popup, 18, 0);
  lv_obj_set_style_shadow_color(g_draw_popup, lv_color_hex(0xFF9F1C), 0);
  lv_obj_set_style_shadow_opa(g_draw_popup, LV_OPA_70, 0);
  lv_obj_set_style_radius(g_draw_popup, 6, 0);
  lv_obj_set_style_pad_all(g_draw_popup, 8, 0);
  pass_for_slide(g_draw_popup);
  lv_obj_add_flag(g_draw_popup, LV_OBJ_FLAG_HIDDEN);

  g_draw_popup_label = lv_label_create(g_draw_popup);
  lv_label_set_text(g_draw_popup_label, "");
  lv_obj_set_width(g_draw_popup_label, LV_PCT(100));
  lv_label_set_long_mode(g_draw_popup_label, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(g_draw_popup_label, UI_FONT, 0);
  lv_obj_set_style_transform_zoom(g_draw_popup_label, 512, 0);  // 2x
  lv_obj_set_style_text_color(g_draw_popup_label, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_align(g_draw_popup_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(g_draw_popup_label);
  label_no_click(g_draw_popup_label);

  lv_obj_add_event_cb(tv, on_tile_changed, LV_EVENT_VALUE_CHANGED, NULL);
  lv_tileview_set_tile_by_index(tv, home_col, 0, LV_ANIM_OFF);

  lv_timer_create(star_twinkle_cb, 420, NULL);
  lv_timer_create(home_mascot_frame_cb, 360, NULL);
}

void setup() {
#ifdef DEV_DEVICE_INIT
  DEV_DEVICE_INIT();
#endif

  USBSerial.begin(115200);
  randomSeed((uint32_t)esp_random());

  if (!gfx->begin()) {
    USBSerial.println("gfx->begin() failed!");
  }
  // CO5300 AMOLED does NOT support hardware rotation — keep portrait.
  gfx->fillScreen(0x0000);
  gfx->setBrightness(255);

  Wire.begin(IIC_SDA, IIC_SCL);
  Wire.setClock(100000);
  Wire.setTimeOut(80);
  while (FT3168->begin() == false) {
    USBSerial.println("FT3168 init fail");
    delay(2000);
  }
  FT3168->IIC_Write_Device_State(FT3168->Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
                                 FT3168->Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR);

  qmi_ready = false;
  USBSerial.println("Shake draw disabled by config.");

  board_axp_enable_audio_power();
  touch_audio_init();
  USBSerial.printf("[audio] ready=%d fail_stage=%u\r\n",
                   (int)touch_audio_is_ready(), (unsigned)touch_audio_init_fail_stage());

  lv_init();
  lv_tick_set_cb(millis_cb);

  // Physical portrait dimensions.
  const uint32_t physW = (uint32_t)LCD_WIDTH;   // 410
  const uint32_t physH = (uint32_t)LCD_HEIGHT;  // 502

  // Draw buffer sized for physical portrait strips (physW cols × kDispBufLines rows).
  bufSize = physW * kDispBufLines;
  const size_t buf_bytes = (size_t)bufSize * sizeof(lv_color_t);

#if defined(ESP32)
  // Draw buf: must be DMA-capable (used as QSPI source).
  disp_draw_buf = (lv_color_t *)heap_caps_malloc(buf_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  if (!disp_draw_buf)
    disp_draw_buf = (lv_color_t *)heap_caps_malloc(buf_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!disp_draw_buf)
    disp_draw_buf = (lv_color_t *)heap_caps_malloc(buf_bytes, MALLOC_CAP_8BIT);

  // Rotation buf: same size, used for SW pixel rotation before DMA write.
  // Try PSRAM first to save precious internal RAM.
  disp_rot_buf = (lv_color_t *)heap_caps_malloc(buf_bytes, MALLOC_CAP_SPIRAM);
  if (!disp_rot_buf)
    disp_rot_buf = (lv_color_t *)heap_caps_malloc(buf_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  if (!disp_rot_buf)
    disp_rot_buf = (lv_color_t *)heap_caps_malloc(buf_bytes, MALLOC_CAP_8BIT);
#else
  disp_draw_buf = (lv_color_t *)malloc(buf_bytes);
  disp_rot_buf  = (lv_color_t *)malloc(buf_bytes);
#endif

  if (!disp_draw_buf) {
    USBSerial.println("disp buffer failed");
    return;
  }
  if (!disp_rot_buf) {
    USBSerial.println("rot buffer failed — landscape flush will be wrong");
  }

  // Create LVGL display with PHYSICAL portrait dimensions.
  // lv_display_set_rotation will make LVGL expose logical landscape (502x410).
  disp = lv_display_create((int32_t)physW, (int32_t)physH);
  lv_display_set_default(disp);
  lv_display_set_flush_cb(disp, my_disp_flush);
  lv_display_set_buffers(disp, disp_draw_buf, NULL, buf_bytes,
                         LV_DISPLAY_RENDER_MODE_PARTIAL);

  // Tell LVGL the display is rotated 90° CW so UI layout uses landscape coords.
  // Actual pixel rotation is performed in my_disp_flush() via SW rotation.
  lv_display_set_rotation(disp, LV_DISPLAY_ROTATION_90);

  // Logical landscape dimensions (after rotation).
  screenWidth  = (uint32_t)lv_display_get_horizontal_resolution(disp);  // 502
  screenHeight = (uint32_t)lv_display_get_vertical_resolution(disp);    // 410
  USBSerial.printf("display: phys %ux%u  logical %ux%u  rot_buf=%s\r\n",
                   (unsigned)physW, (unsigned)physH,
                   (unsigned)screenWidth, (unsigned)screenHeight,
                   disp_rot_buf ? "ok" : "NULL");

  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, my_touchpad_read);
  lv_display_add_event_cb(disp, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL);

  build_ui();
  lv_refr_now(disp);
  USBSerial.printf("10_PixelScholar_Fortune ready, gallery=%u\r\n", (unsigned)XZS_PAGE_COUNT);
}

void loop() {
  lv_task_handler();
  delay(5);
}
