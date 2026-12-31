#include "config.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SETTINGS_PATH DSC_DIR "dscheevos.ini"
#define DEFAULT_HOST "https://retroachievements.org"

static char* trim(char* s)
{
  char* e;
  while (isspace((unsigned char)*s)) s++;
  e = s + strlen(s);
  while (e > s && isspace((unsigned char)e[-1])) *--e = '\0';
  return s;
}

/* Calls fn(key, value) for each "KEY = VALUE" line. */
static int read_ini(const char* path, void (*fn)(const char*, const char*, void*), void* ud)
{
  char line[320];
  FILE* f = fopen(path, "r");
  if (!f)
    return 0;
  while (fgets(line, sizeof(line), f)) {
    char* eq = strchr(line, '=');
    if (!eq || line[0] == '[' || line[0] == ';' || line[0] == '#')
      continue;
    *eq = '\0';
    fn(trim(line), trim(eq + 1), ud);
  }
  fclose(f);
  return 1;
}

static void copy(char* dst, size_t size, const char* src)
{
  strncpy(dst, src, size - 1);
  dst[size - 1] = '\0';
}

static void set_bit32(uint32_t* flags, uint32_t bit, int on)
{
  if (on) *flags |= bit;
  else *flags &= ~bit;
}

static void set_bit16(uint16_t* flags, uint16_t bit, int on)
{
  if (on) *flags |= bit;
  else *flags &= (uint16_t)~bit;
}

static void set_bit8(uint8_t* flags, uint8_t bit, int on)
{
  if (on) *flags |= bit;
  else *flags &= (uint8_t)~bit;
}

static void on_setting(const char* key, const char* value, void* ud)
{
  dsc_settings_t* s = (dsc_settings_t*)ud;
  dscm_display_settings_t* d = &s->display;
  int on = atoi(value) != 0;
  if (!strcmp(key, "ENABLED")) s->enabled = on;
  else if (!strcmp(key, "HARDCORE")) s->hardcore = on;
  else if (!strcmp(key, "SEND_DURING_PLAY")) s->live = on;
  else if (!strcmp(key, "USERNAME")) copy(s->username, sizeof(s->username), value);
  else if (!strcmp(key, "TOKEN")) copy(s->token, sizeof(s->token), value);
  else if (!strcmp(key, "SPECTATOR")) s->spectator = on;
  else if (!strcmp(key, "SKIP_UNOFFICIAL")) s->skip_unofficial = on;
  else if (!strcmp(key, "HOST")) copy(s->host, sizeof(s->host), value);
  /* Display & notification settings (docs/display-settings.md) */
  else if (!strcmp(key, "NOTICES")) set_bit32(&d->notice_flags, DSCM_NF_MASTER, on);
  else if (!strcmp(key, "NOTICE_UNLOCK")) set_bit32(&d->notice_flags, DSCM_NF_UNLOCK, on);
  else if (!strcmp(key, "NOTICE_MASTERY")) set_bit32(&d->notice_flags, DSCM_NF_MASTERY, on);
  else if (!strcmp(key, "NOTICE_PROGRESS")) set_bit32(&d->notice_flags, DSCM_NF_PROGRESS, on);
  else if (!strcmp(key, "NOTICE_CHALLENGE")) set_bit32(&d->notice_flags, DSCM_NF_CHALLENGE, on);
  else if (!strcmp(key, "NOTICE_LB_START")) set_bit32(&d->notice_flags, DSCM_NF_LB_START, on);
  else if (!strcmp(key, "NOTICE_LB_RESULT")) set_bit32(&d->notice_flags, DSCM_NF_LB_RESULT, on);
  else if (!strcmp(key, "NOTICE_LB_TRACKER")) set_bit32(&d->notice_flags, DSCM_NF_LB_TRACKER, on);
  else if (!strcmp(key, "NOTICE_MODE")) set_bit32(&d->notice_flags, DSCM_NF_MODE, on);
  else if (!strcmp(key, "NOTICE_NETWORK")) set_bit32(&d->notice_flags, DSCM_NF_NETWORK, on);
  else if (!strcmp(key, "NOTICE_BADGES")) set_bit8(&d->misc, DSCM_DM_BADGES, on);
  else if (!strcmp(key, "NOTICE_SCREEN")) {
    d->placement &= (uint8_t)~DSCM_PL_SCREEN_MASK;
    if (!strcmp(value, "top")) d->placement |= DSCM_PL_SCREEN_TOP;
    else if (!strcmp(value, "bottom")) d->placement |= DSCM_PL_SCREEN_BOT;
  } else if (!strcmp(key, "NOTICE_EDGE")) {
    set_bit8(&d->placement, DSCM_PL_EDGE_TOP, !strcmp(value, "top"));
  } else if (!strcmp(key, "NOTICE_SIDE")) {
    set_bit8(&d->placement, DSCM_PL_SIDE_RIGHT, !strcmp(value, "right"));
  } else if (!strcmp(key, "NOTICE_SIZE")) {
    d->placement &= (uint8_t)~DSCM_PL_SIZE_MASK;
    if (!strcmp(value, "full")) d->placement |= (uint8_t)(DSCM_PL_SIZE_FULL << DSCM_PL_SIZE_SHIFT);
    else if (!strcmp(value, "compact")) d->placement |= (uint8_t)(DSCM_PL_SIZE_COMPACT << DSCM_PL_SIZE_SHIFT);
  } else if (!strcmp(key, "PLACARD")) {
    s->placard = on;
    set_bit8(&d->misc, DSCM_DM_PLACARD, on);
  } else if (!strcmp(key, "LED_STYLE")) {
    d->led_flags &= (uint16_t)~DSCM_LF_STYLE_MASK;
    if (!strcmp(value, "dark")) d->led_flags |= (uint16_t)(DSCM_LED_STYLE_DARK << DSCM_LF_STYLE_SHIFT);
    else if (!strcmp(value, "off")) d->led_flags |= (uint16_t)(DSCM_LED_STYLE_OFF << DSCM_LF_STYLE_SHIFT);
  } else if (!strcmp(key, "LED_UNLOCK")) set_bit16(&d->led_flags, DSCM_LF_UNLOCK, on);
  else if (!strcmp(key, "LED_PROGRESS")) set_bit16(&d->led_flags, DSCM_LF_PROGRESS, on);
  else if (!strcmp(key, "LED_LEADERBOARD")) set_bit16(&d->led_flags, DSCM_LF_LEADERBOARD, on);
  else if (!strcmp(key, "LED_CHALLENGE")) set_bit16(&d->led_flags, DSCM_LF_CHALLENGE, on);
  else if (!strcmp(key, "LED_CAMERA")) set_bit16(&d->led_flags, DSCM_LF_CAMERA, on);
  else if (!strcmp(key, "BADGES")) s->badges = on;
  else if (!strcmp(key, "BADGES_LARGE")) s->badges_large = on;
}

void settings_load(dsc_settings_t* s)
{
  memset(s, 0, sizeof(*s));
  s->enabled = 1;
  s->hardcore = 1;
  s->live = 1;
  s->placard = 1;
  s->badges = 1;
  s->badges_large = 0;
  dscm_display_defaults(&s->display);
  strcpy(s->host, DEFAULT_HOST);
  read_ini(SETTINGS_PATH, on_setting, s);
}

int settings_save(const dsc_settings_t* s)
{
  const dscm_display_settings_t* d = &s->display;
  uint32_t scr = d->placement & DSCM_PL_SCREEN_MASK;
  uint32_t sz = (d->placement & DSCM_PL_SIZE_MASK) >> DSCM_PL_SIZE_SHIFT;
  uint32_t ls = (d->led_flags & DSCM_LF_STYLE_MASK) >> DSCM_LF_STYLE_SHIFT;
  FILE* f = fopen(SETTINGS_PATH, "w");
  if (!f)
    return 0;
  fprintf(f, "[DSCHEEVOS]\nENABLED = %d\nHARDCORE = %d\nSEND_DURING_PLAY = %d\nUSERNAME = %s\nTOKEN = %s\n",
          s->enabled, s->hardcore, s->live, s->username, s->token);
  if (strcmp(s->host, DEFAULT_HOST) != 0)
    fprintf(f, "HOST = %s\n", s->host);
  if (s->spectator)
    fprintf(f, "SPECTATOR = 1\n");
  if (s->skip_unofficial)
    fprintf(f, "SKIP_UNOFFICIAL = 1\n");
  fprintf(f, "\n[DISPLAY]\n"
             "NOTICES = %d\nNOTICE_UNLOCK = %d\nNOTICE_MASTERY = %d\nNOTICE_PROGRESS = %d\n"
             "NOTICE_CHALLENGE = %d\nNOTICE_LB_START = %d\nNOTICE_LB_RESULT = %d\n"
             "NOTICE_LB_TRACKER = %d\nNOTICE_MODE = %d\nNOTICE_NETWORK = %d\n"
             "NOTICE_BADGES = %d\nNOTICE_SCREEN = %s\nNOTICE_EDGE = %s\n"
             "NOTICE_SIDE = %s\nNOTICE_SIZE = %s\nPLACARD = %d\n",
          (d->notice_flags & DSCM_NF_MASTER) != 0,
          (d->notice_flags & DSCM_NF_UNLOCK) != 0,
          (d->notice_flags & DSCM_NF_MASTERY) != 0,
          (d->notice_flags & DSCM_NF_PROGRESS) != 0,
          (d->notice_flags & DSCM_NF_CHALLENGE) != 0,
          (d->notice_flags & DSCM_NF_LB_START) != 0,
          (d->notice_flags & DSCM_NF_LB_RESULT) != 0,
          (d->notice_flags & DSCM_NF_LB_TRACKER) != 0,
          (d->notice_flags & DSCM_NF_MODE) != 0,
          (d->notice_flags & DSCM_NF_NETWORK) != 0,
          (d->misc & DSCM_DM_BADGES) != 0,
          scr == DSCM_PL_SCREEN_TOP ? "top" : scr == DSCM_PL_SCREEN_BOT ? "bottom" : "auto",
          (d->placement & DSCM_PL_EDGE_TOP) ? "top" : "bottom",
          (d->placement & DSCM_PL_SIDE_RIGHT) ? "right" : "left",
          sz == DSCM_PL_SIZE_FULL ? "full" : sz == DSCM_PL_SIZE_COMPACT ? "compact" : "auto",
          s->placard != 0);
  fprintf(f, "\n[LEDS]\n"
             "LED_STYLE = %s\nLED_UNLOCK = %d\nLED_PROGRESS = %d\n"
             "LED_LEADERBOARD = %d\nLED_CHALLENGE = %d\nLED_CAMERA = %d\n",
          ls == DSCM_LED_STYLE_DARK ? "dark" : ls == DSCM_LED_STYLE_OFF ? "off" : "flash",
          (d->led_flags & DSCM_LF_UNLOCK) != 0,
          (d->led_flags & DSCM_LF_PROGRESS) != 0,
          (d->led_flags & DSCM_LF_LEADERBOARD) != 0,
          (d->led_flags & DSCM_LF_CHALLENGE) != 0,
          (d->led_flags & DSCM_LF_CAMERA) != 0);
  fprintf(f, "\n[BADGES]\nBADGES = %d\nBADGES_LARGE = %d\n",
          s->badges != 0, s->badges_large != 0);
  fclose(f);
  return 1;
}

typedef struct game_ini_t {
  char* path;
  int path_size;
  int* dsi_mode;
} game_ini_t;

static void on_bootstrap(const char* key, const char* value, void* ud)
{
  game_ini_t* g = (game_ini_t*)ud;
  if (!strcmp(key, "NDS_PATH")) copy(g->path, (size_t)g->path_size, value);
  else if (!strcmp(key, "DSI_MODE")) *g->dsi_mode = atoi(value);
}

static void on_donor20(const char* key, const char* value, void* ud)
{
  game_ini_t* g = (game_ini_t*)ud;
  if (!strcmp(key, "DONOR20_NDS_PATH")) copy(g->path, (size_t)g->path_size, value);
}

int bootstrap_ini_donor20(char* path, int path_size)
{
  game_ini_t g = { path, path_size, NULL };
  path[0] = '\0';
  read_ini("sd:/_nds/nds-bootstrap.ini", on_donor20, &g);
  return path[0] != '\0';
}

int bootstrap_ini_game(char* path, int path_size, int* dsi_mode)
{
  game_ini_t g = { path, path_size, dsi_mode };
  path[0] = '\0';
  *dsi_mode = 1;  /* nds-bootstrap's default when DSI_MODE is missing */
  read_ini("sd:/_nds/nds-bootstrap.ini", on_bootstrap, &g);
  return path[0] != '\0';
}
