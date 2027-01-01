/* Player options (see options.h). */
#include "game/options.h"
#include "render/renderer.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static const int DEFAULT_KEYS[ACT_COUNT] = {
	[ACT_FORWARD]    = R_KEY_W,
	[ACT_BACK]       = R_KEY_S,
	[ACT_TURN_RIGHT] = R_KEY_D,
	[ACT_TURN_LEFT]  = R_KEY_A,
	[ACT_ZOOM_IN]    = R_KEY_Q,
	[ACT_ZOOM_OUT]   = R_KEY_Z,
	[ACT_BOMB]       = R_KEY_SPACE,
	[ACT_HARAKIRI]   = R_KEY_DELETE,
	[ACT_OVERVIEW]   = R_KEY_TAB,
	[ACT_CAM_LEFT]   = R_KEY_X,
	[ACT_CAM_RIGHT]  = R_KEY_C,
	[ACT_CAM_UP]     = R_KEY_PGUP,
	[ACT_CAM_DOWN]   = R_KEY_PGDN,
};

static const char *const ACT_CFG_KEY[ACT_COUNT] = {
	[ACT_FORWARD]    = "key_forward",
	[ACT_BACK]       = "key_back",
	[ACT_TURN_RIGHT] = "key_turn_right",
	[ACT_TURN_LEFT]  = "key_turn_left",
	[ACT_ZOOM_IN]    = "key_zoom_in",
	[ACT_ZOOM_OUT]   = "key_zoom_out",
	[ACT_BOMB]       = "key_bomb",
	[ACT_HARAKIRI]   = "key_harakiri",
	[ACT_OVERVIEW]   = "key_overview",
	[ACT_CAM_LEFT]   = "key_cam_left",
	[ACT_CAM_RIGHT]  = "key_cam_right",
	[ACT_CAM_UP]     = "key_cam_up",
	[ACT_CAM_DOWN]   = "key_cam_down",
};

static const char *const ACT_LABEL[ACT_COUNT] = {
	[ACT_FORWARD]    = "Move Forward",
	[ACT_BACK]       = "Move Back",
	[ACT_TURN_RIGHT] = "Turn Right",
	[ACT_TURN_LEFT]  = "Turn Left",
	[ACT_ZOOM_IN]    = "Zoom In",
	[ACT_ZOOM_OUT]   = "Zoom Out",
	[ACT_BOMB]       = "Release Bomb",
	[ACT_HARAKIRI]   = "Harakiri",
	[ACT_OVERVIEW]   = "Overview",
	[ACT_CAM_LEFT]   = "Cam Left",
	[ACT_CAM_RIGHT]  = "Cam Right",
	[ACT_CAM_UP]     = "Cam Up",
	[ACT_CAM_DOWN]   = "Cam Down",
};

game_options g_opts = {
	.master = 70, .music = 60, .sfx = 70, .music_on = true, .shadows = 2,
	.reflections = true, .highlights = true, .fog = true, .fullscreen = false,
	.keys = {
		[ACT_FORWARD]    = R_KEY_W,
		[ACT_BACK]       = R_KEY_S,
		[ACT_TURN_RIGHT] = R_KEY_D,
		[ACT_TURN_LEFT]  = R_KEY_A,
		[ACT_ZOOM_IN]    = R_KEY_Q,
		[ACT_ZOOM_OUT]   = R_KEY_Z,
		[ACT_BOMB]       = R_KEY_SPACE,
		[ACT_HARAKIRI]   = R_KEY_DELETE,
		[ACT_OVERVIEW]   = R_KEY_TAB,
		[ACT_CAM_LEFT]   = R_KEY_X,
		[ACT_CAM_RIGHT]  = R_KEY_C,
		[ACT_CAM_UP]     = R_KEY_PGUP,
		[ACT_CAM_DOWN]   = R_KEY_PGDN,
	},
};

static void cfg_path(const char *base, char *out, size_t n)
{
	snprintf(out, n, "%s/rewrite.cfg", base);
}

void options_reset_keys(void)
{
	memcpy(g_opts.keys, DEFAULT_KEYS, sizeof g_opts.keys);
}

void options_bind_key(int act, int key)
{
	if (act < 0 || act >= ACT_COUNT || key <= 0)
		return;
	int prev = g_opts.keys[act];
	for (int i = 0; i < ACT_COUNT; i++)
		if (i != act && g_opts.keys[i] == key) {
			g_opts.keys[i] = prev;         /* swap on collision so no action loses its key */
			break;
		}
	g_opts.keys[act] = key;
}

const char *options_action_label(int act)
{
	return (act >= 0 && act < ACT_COUNT) ? ACT_LABEL[act] : "";
}

const char *options_key_name(int key)
{
	static char ch[2];
	if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) {
		ch[0] = (char)key;
		ch[1] = 0;
		return ch;
	}
	switch (key) {
	case R_KEY_SPACE:     return "SPACE";
	case R_KEY_ENTER:     return "ENTER";
	case R_KEY_SHIFT:     return "SHIFT";
	case R_KEY_CTRL:      return "CTRL";
	case R_KEY_UP:        return "UP";
	case R_KEY_DOWN:      return "DOWN";
	case R_KEY_LEFT:      return "LEFT";
	case R_KEY_RIGHT:     return "RIGHT";
	case R_KEY_ESC:       return "ESC";
	case R_KEY_BACKSPACE: return "BKSP";
	case R_KEY_TAB:       return "TAB";
	case R_KEY_DELETE:    return "DEL";
	case R_KEY_PGUP:      return "PGUP";
	case R_KEY_PGDN:      return "PGDN";
	case R_KEY_MINUS:     return "-";
	case R_KEY_EQUAL:     return "=";
	default:              return "?";
	}
}

void options_apply(void)
{
	r_set_volume(R_VOL_MASTER, (float)g_opts.master / OPT_VOL_MAX);
	r_set_volume(R_VOL_MUSIC, g_opts.music_on ? (float)g_opts.music / OPT_VOL_MAX : 0.0f);
	r_set_volume(R_VOL_SFX, (float)g_opts.sfx / OPT_VOL_MAX);
	r_set_fullscreen(g_opts.fullscreen);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void options_load(const char *base)
{
	options_reset_keys();
	char p[1024], line[128];
	cfg_path(base, p, sizeof p);
	FILE *f = fopen(p, "r");
	if (f) {
		while (fgets(line, sizeof line, f)) {
			char key[32];
			int v;
			if (sscanf(line, "%31[^=]=%d", key, &v) != 2)
				continue;
			if      (!strcmp(key, "vol_master")) g_opts.master = clampi(v, 0, OPT_VOL_MAX);
			else if (!strcmp(key, "vol_music"))  g_opts.music = clampi(v, 0, OPT_VOL_MAX);
			else if (!strcmp(key, "vol_sfx"))    g_opts.sfx = clampi(v, 0, OPT_VOL_MAX);
			else if (!strcmp(key, "music_on"))   g_opts.music_on = v != 0;
			else if (!strcmp(key, "shadows"))     g_opts.shadows = clampi(v, 0, 2);
			else if (!strcmp(key, "reflections")) g_opts.reflections = v != 0;
			else if (!strcmp(key, "highlights"))  g_opts.highlights = v != 0;
			else if (!strcmp(key, "fog"))         g_opts.fog = v != 0;
			else if (!strcmp(key, "fullscreen"))  g_opts.fullscreen = v != 0;
			else {
				for (int i = 0; i < ACT_COUNT; i++)
					if (!strcmp(key, ACT_CFG_KEY[i]) && v > 0) {
						g_opts.keys[i] = v;
						break;
					}
			}
		}
		fclose(f);
	}
	options_apply();
}

void options_save(const char *base)
{
	char p[1024];
	cfg_path(base, p, sizeof p);
	FILE *f = fopen(p, "w");
	if (!f)
		return;
	fprintf(f, "vol_master=%d\nvol_music=%d\nvol_sfx=%d\nmusic_on=%d\nshadows=%d\n"
	           "reflections=%d\nhighlights=%d\nfog=%d\nfullscreen=%d\n",
	        g_opts.master, g_opts.music, g_opts.sfx, g_opts.music_on ? 1 : 0, g_opts.shadows,
	        g_opts.reflections ? 1 : 0, g_opts.highlights ? 1 : 0,
	        g_opts.fog ? 1 : 0, g_opts.fullscreen ? 1 : 0);
	for (int i = 0; i < ACT_COUNT; i++)
		fprintf(f, "%s=%d\n", ACT_CFG_KEY[i], g_opts.keys[i]);
	fclose(f);
}
