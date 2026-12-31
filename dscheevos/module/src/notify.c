/*
 * In-module achievement notification engine. See notify.h.
 */
#include "notify.h"
#include "dsd_font_builtin.h"

#include <string.h>

#if defined(__arm__) && defined(__GNUC__) && !defined(__clang__)
#define NOTIFY_COLD __attribute__((section(".text_cold"), noinline))
#else
#define NOTIFY_COLD
#endif

static dsd_t g_dsd;
static dscm_display_settings_t g_settings;
static const dscm_notices_t* g_notices;
static const dscm_status_t* g_status;
static uint8_t g_strip_h;
static uint8_t g_ready;
static uint32_t g_rendered_gen;

/* 256 x (32 + 2 margin) BGR555 strip buffer, DMA-aligned. */
static uint16_t g_strip_buf[DSCM_NOTIFY_WIDTH * (DSCM_NOTIFY_MAX_H + DSCM_NOTIFY_MARGIN)]
    __attribute__((aligned(32)));

static const dscm_notice_t* find_notice(uint32_t seq)
{
  const dscm_notice_t* e;
  if (!g_notices || !seq)
    return 0;
  e = &g_notices->ring[seq % DSCM_NOTICE_RING];
  return e->seq == seq ? e : 0;
}

static const char* find_indicator_text(const dscm_indicator_t* arr, uint32_t id)
{
  int i;
  if (!id)
    return 0;
  for (i = 0; i < DSCM_INDICATOR_MAX; i++) {
    if (arr[i].id == id)
      return arr[i].text;
  }
  return 0;
}

/* Zero-allocation text callback serving strings directly from the notice ring
 * and indicator tables (or recent unlocks / game title as fallback). */
static const char* resolve_text(void* ctx, const dsd_item_t* item, int which)
{
  const dscm_notice_t* n;
  (void)ctx;
  if (!item)
    return "";

  if (item->kind == DSD_ITEM_CHALLENGE) {
    if (which == DSD_TEXT_TITLE && g_notices) {
      const char* s = find_indicator_text(g_notices->challenges, item->id);
      if (s && *s) return s;
    }
    return which == DSD_TEXT_TITLE ? "Challenge" : "";
  }
  if (item->kind == DSD_ITEM_TRACKER) {
    if (which == DSD_TEXT_DETAIL && g_notices) {
      const char* s = find_indicator_text(g_notices->trackers, item->id);
      if (s && *s) return s;
    }
    return which == DSD_TEXT_TITLE ? "Leaderboard" : "";
  }

  n = find_notice(item->seq);
  if (n)
    return which == DSD_TEXT_TITLE ? n->text : n->detail;

  if (item->kind == DSD_ITEM_UNLOCK && g_status) {
    if (which == DSD_TEXT_TITLE) {
      int i;
      for (i = 0; i < DSCM_RECENT_MAX; i++) {
        if (g_status->recent[i].id == item->id && g_status->recent[i].title[0])
          return g_status->recent[i].title;
      }
    }
  }
  if ((item->kind == DSD_ITEM_MODE || item->kind == DSD_ITEM_MASTERY) && g_status && which == DSD_TEXT_TITLE)
    return g_status->game_title;
  return "";
}

NOTIFY_COLD void notify_load_settings(const dscm_boot_t* boot, const char* replies_base,
                                      dscm_display_settings_t* out)
{
  uint32_t end;
  dscm_display_defaults(out);
  if (!boot || !replies_base || !(boot->flags & DSCM_BOOT_DISPLAY))
    return;

  end = boot->file_size;
  if (boot->flags & DSCM_BOOT_TLS_SESSION) {
    uint32_t tls_len;
    if (end < sizeof(dscm_boot_t) + 4u)
      return;
    memcpy(&tls_len, replies_base + end - 4u, 4u);
    if (!tls_len || tls_len >= end || DSCM_SESSION_PAD(tls_len) > end - sizeof(dscm_boot_t) - 4u)
      return;
    end -= 4u + DSCM_SESSION_PAD(tls_len);
  }

  if (end >= sizeof(dscm_boot_t) + sizeof(dscm_display_settings_t) + 4u) {
    uint32_t magic;
    memcpy(&magic, replies_base + end - 4u, 4u);
    if (magic == DSCM_DISPLAY_MAGIC)
      memcpy(out, replies_base + end - 4u - sizeof(dscm_display_settings_t), sizeof(*out));
  }
}

NOTIFY_COLD void notify_init(const dscm_display_settings_t* settings, int hardcore,
                             const dscm_notices_t* notices, const dscm_status_t* status)
{
  dsd_config_t cfg;
  uint32_t size_mode;

  if (settings)
    g_settings = *settings;
  else
    dscm_display_defaults(&g_settings);

  g_notices = notices;
  g_status = status;
  g_rendered_gen = ~0u;

  size_mode = (g_settings.placement & DSCM_PL_SIZE_MASK) >> DSCM_PL_SIZE_SHIFT;
  g_strip_h = (size_mode == DSCM_PL_SIZE_COMPACT) ? 16u : 32u;

  memset(&cfg, 0, sizeof(cfg));
  cfg.font = &dsd_font_builtin;
  cfg.text = resolve_text;
  cfg.side = (g_settings.placement & DSCM_PL_SIDE_RIGHT) ? DSD_SIDE_RIGHT : DSD_SIDE_LEFT;
  cfg.hardcore = (uint8_t)(hardcore != 0);
  /* Ensure we pass a non-zero mask so notice_flags is actively enforced:
   * keep DSCM_NF_MASTER cleared if the user turned all notices off. */
  cfg.notice_flags = g_settings.notice_flags ? g_settings.notice_flags : 0x80000000u;
  /* RA compliance (docs/display-settings.md): in Hardcore mode, if both the
   * pre-boot placard and the mode notice are off, still show the mode notice. */
  if (hardcore && !(g_settings.misc & DSCM_DM_PLACARD)
      && (!(g_settings.notice_flags & DSCM_NF_MASTER) || !(g_settings.notice_flags & DSCM_NF_MODE)))
    cfg.force_mode_notice = 1;

  dsd_init(&g_dsd, &cfg);
  memset(g_strip_buf, 0, sizeof(g_strip_buf));
  g_ready = 1;
}

NOTIFY_COLD void notify_service(uint32_t frame, int max_rows)
{
  dsd_caps_t caps;
  if (!g_ready)
    return;

  dsd_ingest(&g_dsd, g_notices);

  caps.strip_lines = g_strip_h;
  caps.tray_ok = (uint8_t)(((g_settings.notice_flags & DSCM_NF_MASTER)
                            && (g_settings.notice_flags & (DSCM_NF_CHALLENGE | DSCM_NF_LB_TRACKER))) ? 1 : 0);
  dsd_tick(&g_dsd, frame, &caps);

  if (max_rows > 0 && dsd_current(&g_dsd)->kind && g_rendered_gen != dsd_scene_gen(&g_dsd)) {
    dsd_surface_t s;
    s.pixels = g_strip_buf;
    s.w = DSCM_NOTIFY_WIDTH;
    s.h = g_strip_h;
    s.stride = DSCM_NOTIFY_WIDTH;
    if (dsd_render(&g_dsd, &s, max_rows)) {
      /* Copy the last strip row into the 2 margin rows so a late NDMA exit
       * shows the toast's border rather than garbage or a FIFO underrun. */
      uint16_t* last_row = g_strip_buf + (g_strip_h - 1u) * DSCM_NOTIFY_WIDTH;
      uint32_t m;
      for (m = 0; m < DSCM_NOTIFY_MARGIN; m++)
        memcpy(g_strip_buf + (g_strip_h + m) * DSCM_NOTIFY_WIDTH, last_row,
               DSCM_NOTIFY_WIDTH * sizeof(uint16_t));
      g_rendered_gen = dsd_scene_gen(&g_dsd);
    }
  }
}

NOTIFY_COLD int notify_led_unlock_allowed(void)
{
  uint32_t style = (g_settings.led_flags & DSCM_LF_STYLE_MASK) >> DSCM_LF_STYLE_SHIFT;
  if (style == DSCM_LED_STYLE_OFF)
    return 0;
  return (g_settings.led_flags & DSCM_LF_UNLOCK) != 0;
}

NOTIFY_COLD uint32_t notify_filter_cues(uint32_t raw_cues)
{
  uint32_t style = (g_settings.led_flags & DSCM_LF_STYLE_MASK) >> DSCM_LF_STYLE_SHIFT;
  uint32_t out = raw_cues;
  if (style == DSCM_LED_STYLE_OFF)
    return 0;
  if (!(g_settings.led_flags & DSCM_LF_PROGRESS))
    out &= ~DSCM_CUE_PROGRESS_MASK;
  if (!(g_settings.led_flags & DSCM_LF_LEADERBOARD))
    out &= ~DSCM_CUE_LEADERBOARD_MASK;
  if (!(g_settings.led_flags & DSCM_LF_CHALLENGE))
    out &= ~DSCM_CUE_CHALLENGE;
  return out;
}

const uint16_t* notify_strip_pixels(void)
{
  return g_ready ? g_strip_buf : 0;
}

int notify_strip_rows(void)
{
  return g_ready ? dsd_visible_rows(&g_dsd, g_strip_h) : 0;
}

const dsd_t* notify_display(void)
{
  return g_ready ? &g_dsd : 0;
}

const dscm_display_settings_t* notify_settings(void)
{
  return &g_settings;
}
