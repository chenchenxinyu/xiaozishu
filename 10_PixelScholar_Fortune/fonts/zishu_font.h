#pragma once
#include <lvgl.h>

/**
 * Lvgl Font Tool 外置 XBF 字库（需配套 .bin 数据与 __user_font_getdata 实现）。
 * 当前工程默认使用 lv_conf.h 中的 lv_font_simsun_16_cjk 显示中文。
 * 若已将字模接入 Flash/数组，在 sketch 中 include 本目录下的 zishu_font.c 并改用 &zishu_font。
 */
extern lv_font_t zishu_font;
