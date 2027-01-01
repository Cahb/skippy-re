/* Player options: the original's three volume knobs (0..90 in steps of 10, per
 * the menu_manager RE), music toggle, and the 13 rebindable gameplay/camera
 * actions (RE FUN_00403940 & menu_manager.md 0x14..0x20).
 * Persisted as flat key=value lines in <base>/rewrite.cfg. */
#ifndef GAME_OPTIONS_H
#define GAME_OPTIONS_H

#include <stdbool.h>

#define OPT_VOL_MAX  90
#define OPT_VOL_STEP 10

/* All 13 rebindable actions matching the original DirectInput action table. */
enum game_action {
	ACT_FORWARD = 0,
	ACT_BACK,
	ACT_TURN_RIGHT,
	ACT_TURN_LEFT,
	ACT_ZOOM_IN,
	ACT_ZOOM_OUT,
	ACT_BOMB,
	ACT_HARAKIRI,
	ACT_OVERVIEW,
	ACT_CAM_LEFT,
	ACT_CAM_RIGHT,
	ACT_CAM_UP,
	ACT_CAM_DOWN,
	ACT_COUNT
};

typedef struct {
	int  master, music, sfx;   /* 0..90 */
	bool music_on;
	int  shadows;              /* 0=off, 1=actors, 2=all (RE god+0x2aa136) */
	bool reflections;          /* sphere-mapped Environment reflection toggle (RE MenuVideoReflection) */
	bool highlights;           /* specular highlights toggle (RE god+0x2aa138) */
	bool fog;                  /* scene distance fog toggle */
	bool fullscreen;           /* window fullscreen toggle */
	int  keys[ACT_COUNT];      /* r_key code bound to each game_action */
} game_options;

extern game_options g_opts;

void options_load(const char *base);   /* read rewrite.cfg (defaults if absent) + apply */
void options_save(const char *base);
void options_apply(void);              /* push the knobs into r_set_volume */
void options_reset_keys(void);         /* restore the 13 default key bindings */
void options_bind_key(int act, int key); /* bind act -> key (swapping on collision) */
const char *options_action_label(int act);
const char *options_key_name(int key);

#endif /* GAME_OPTIONS_H */
