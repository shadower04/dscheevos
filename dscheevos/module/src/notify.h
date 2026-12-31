/*
 * In-module achievement notification engine (wrapper around dscheevos/display).
 * Zero malloc, zero IRQ work: ingests dscm_g_notices in idle time, filters
 * events by the player's display/LED settings from session.bin, and renders
 * BGR555 achievement toasts into a fixed strip buffer (plus 2 margin rows for
 * safe DSi NDMA exit).
 */
#ifndef DSCM_NOTIFY_H
#define DSCM_NOTIFY_H

#include "dscheevos_module.h"
#include "dsd.h"

#define DSCM_NOTIFY_WIDTH   256u
#define DSCM_NOTIFY_MAX_H   32u
#define DSCM_NOTIFY_MARGIN  2u

/* Read optional display settings trailer from session.bin (before the TLS
 * session blob, if present). Falls back to dscm_display_defaults(). */
void notify_load_settings(const dscm_boot_t* boot, const char* replies_base,
                          dscm_display_settings_t* out);

/* Initialise the scheduler and renderer with the session's display settings. */
void notify_init(const dscm_display_settings_t* settings, int hardcore,
                 const dscm_notices_t* notices, const dscm_status_t* status);

/* Idle time: ingest new notices and tick the toast scheduler once per frame.
 * Renders up to max_rows of the active toast into the strip buffer. */
void notify_service(uint32_t frame, int max_rows);

/* LED cue filters derived from LED_STYLE / LED_* settings. */
int notify_led_unlock_allowed(void);
uint32_t notify_filter_cues(uint32_t raw_cues);

/* Active toast surface for presenters (dsd_d1 / dsd_strip / in-game menu). */
const uint16_t* notify_strip_pixels(void);
int notify_strip_rows(void);
const dsd_t* notify_display(void);
const dscm_display_settings_t* notify_settings(void);

#endif
