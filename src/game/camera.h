/* Debug free-look camera (Z-up): WASD move, Q/E down/up, hold RMB to look, wheel to
 * dolly. Toggled with F1 in the game; seeded from the active look-at camera. */
#ifndef GAME_CAMERA_H
#define GAME_CAMERA_H

#include "render/renderer.h"
#include "formats/jjm.h"

typedef struct {
	r_vec3 eye;
	float  yaw, pitch;   /* radians */
	bool   active;
} freecam;

/* smoothed follow/boom camera state: eased facing (fx,fy), boom pitch & distance,
 * plus user-controlled zoom/orbit/pitch/overview (RE 0x419c30..0x419dd5). */
struct cam_smooth {
	float fx, fy;
	float pitch;       /* live smoothed elevation (rad) */
	float user_pitch;  /* player-selected elevation (rad, default ~39deg, max 89deg) */
	float dist;        /* live smoothed boom radius (units) */
	float dist_user;   /* player-selected zoom radius (2..20, default 7.1) */
	float yaw_off;     /* manual azimuth offset (rad, CamMode Left/Right) */
	bool  overview;    /* hold-to-overview active this frame (glides dist -> 40) */
};

/* initialize boom camera defaults facing (fwd_x, fwd_y). */
void     cam_smooth_init(struct cam_smooth *cs, float fwd_x, float fwd_y);

/* apply one frame of player camera controls (RE 0x419c30..0x419dd5):
 *   zoom_dir:  -1 Zoom In, +1 Zoom Out (10 u/s, clamped [2, 20])
 *   yaw_dir:   -1 CamMode Left, +1 CamMode Right (1 rad/s)
 *   pitch_dir: -1 CamMode Down, +1 CamMode Up (50 deg/s, clamped [default, 89 deg])
 *   overview:  hold-to-overview (target dist -> 40 while held) */
void     cam_control_update(struct cam_smooth *cs, float dt,
                            int zoom_dir, int yaw_dir, int pitch_dir, bool overview);

/* seed freecam yaw/pitch/eye from an existing look-at camera. */
void     freecam_sync(freecam *fc, r_camera cam);

/* build a look-at camera from the freecam's eye/orientation at the given fov. */
r_camera freecam_view(const freecam *fc, float fovy);

/* advance one frame of free-look input (move/look/dolly), dt seconds. */
void     freecam_update(freecam *fc, float dt);

/* oriented bounding box of a static .leo 3D decoration for camera occlusion
 * (RE build_orbit_camera_view 0x404470 -> FUN_00423240 -> FUN_00422b90). */
struct cam_obb {
	r_vec3 pos;        /* world centre-base (x, y, z) */
	r_vec3 bmin, bmax; /* local model-space frame-0 bbox */
	float  yaw_rad;    /* Z rotation (rad) */
};

/* test whether world-space segment a..b intersects an oriented bounding box. */
bool     cam_seg_hits_obb(r_vec3 a, r_vec3 b, const struct cam_obb *obb);

/* Third-person boom/follow camera: eases facing (*cam_fx,*cam_fy) toward John's
 * facing and the boom pitch (*cam_pitch) toward overhead when terrain or a static
 * .leo 3D decoration OBB occludes the eye. Skips those eases while freecam is
 * active or John is dying, but always returns the framed camera from the current
 * state. jw = John's world pos; obbs/num_obbs may be NULL/0. */
r_camera follow_cam(const jjm_level *l, r_vec3 jw, float fwd_x, float fwd_y,
                    struct cam_smooth *cs, float dt, bool freecam_active, bool dying,
                    const struct cam_obb *obbs, int num_obbs);

/* Death camera: frozen ~60deg overview latched on the death cell, azimuth held at
 * the death-time facing a0 — the angel rises out of a static frame. */
r_camera death_cam(float dx, float dy, float dz, float a0);

#endif /* GAME_CAMERA_H */
