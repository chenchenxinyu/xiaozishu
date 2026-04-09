/*
 * Lvgl Font Tool V0.4 — XBF 外置字库占位实现。
 * 原工具生成的 __g_font_buf / .bin 未随仓库提供；请将字模读入缓冲区或映射到 Flash，
 * 并确保 __user_font_getdata 返回有效指针后，再在 Arduino 工程中加入本文件编译。
 *
 * 当前主程序使用 lv_font_simsun_16_cjk（见上级 lv_conf.h），无需编译本文件。
 */
#include "zishu_font.h"

static const uint8_t *__user_font_get_bitmap(const lv_font_t *font, uint32_t unicode_letter) {
  LV_UNUSED(font);
  LV_UNUSED(unicode_letter);
  return NULL;
}

static bool __user_font_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                       uint32_t unicode_letter, uint32_t unicode_letter_next) {
  LV_UNUSED(font);
  LV_UNUSED(dsc_out);
  LV_UNUSED(unicode_letter);
  LV_UNUSED(unicode_letter_next);
  return false;
}

lv_font_t zishu_font = {
    .get_glyph_bitmap = __user_font_get_bitmap,
    .get_glyph_dsc = __user_font_get_glyph_dsc,
    .line_height = 17,
    .base_line = 0,
};
