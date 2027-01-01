/* Debug free-look camera + third-person follow/death cameras — see camera.h.
 * Moved verbatim out of main.c (no logic change). */
#include "game/camera.h"

#include <math.h>

static r_vec3 v_madd(r_vec3 a, r_vec3 d, float s)
{
	return (r_vec3){ a.x + d.x * s, a.y + d.y * s, a.z + d.z * s };
}

void freecam_sync(freecam *fc, r_camera cam)
{
	r_vec3 d = { cam.target.x - cam.pos.x, cam.target.y - cam.pos.y, cam.target.z - cam.pos.z };
	float len = sqrtf(d.x*d.x + d.y*d.y + d.z*d.z);
	if (len < 1e-5f)
		len = 1.0f;
	fc->eye   = cam.pos;
	fc->yaw   = atan2f(d.y, d.x);
	fc->pitch = asinf(d.z / len);
}

r_camera freecam_view(const freecam *fc, float fovy)
{
	float cp = cosf(fc->pitch), sp = sinf(fc->pitch);
	float cy = cosf(fc->yaw),   sy = sinf(fc->yaw);
	r_vec3 fwd = { cp * cy, cp * sy, sp };
	r_camera c = {
		.pos    = fc->eye,
		.target = v_madd(fc->eye, fwd, 1.0f),
		.up     = { 0, 0, 1 },
		.fovy   = fovy,
	};
	return c;
}

/* WASD move, Q/E down/up, hold RIGHT mouse to look, wheel to dolly; dt seconds */
void freecam_update(freecam *fc, float dt)
{
	if (r_mouse_down(1)) {
		float mdx, mdy;
		r_mouse_delta(&mdx, &mdy);
		fc->yaw   -= mdx * 0.004f;
		fc->pitch -= mdy * 0.004f;
		float lim = 1.55f;                     /* ~89 deg */
		if (fc->pitch >  lim) fc->pitch =  lim;
		if (fc->pitch < -lim) fc->pitch = -lim;
	}

	float cp = cosf(fc->pitch), sp = sinf(fc->pitch);
	float cy = cosf(fc->yaw),   sy = sinf(fc->yaw);
	r_vec3 fwd   = { cp * cy, cp * sy, sp };
	r_vec3 right = { sy, -cy, 0 };             /* fwd x world-up on XY plane */
	r_vec3 up    = { 0, 0, 1 };

	float spd = (r_key_down(R_KEY_SHIFT) ? 24.0f : 8.0f) * dt;
	if (r_key_down(R_KEY_W)) fc->eye = v_madd(fc->eye, fwd,    spd);
	if (r_key_down(R_KEY_S)) fc->eye = v_madd(fc->eye, fwd,   -spd);
	if (r_key_down(R_KEY_D)) fc->eye = v_madd(fc->eye, right,  spd);
	if (r_key_down(R_KEY_A)) fc->eye = v_madd(fc->eye, right, -spd);
	if (r_key_down(R_KEY_E)) fc->eye = v_madd(fc->eye, up,     spd);
	if (r_key_down(R_KEY_Q)) fc->eye = v_madd(fc->eye, up,    -spd);

	float wheel = r_mouse_wheel();
	if (wheel != 0.0f)
		fc->eye = v_madd(fc->eye, fwd, wheel * 2.0f);
}

#define CAM_DIST_DEF   7.1f
#define CAM_DIST_MIN   2.0f            /* RE 0x45d3bc */
#define CAM_DIST_MAX   20.0f           /* RE 0x45d404 */
#define CAM_DIST_OVER  40.0f           /* RE 0x42200000 (John OverView) */
#define CAM_ZOOM_RATE  10.0f           /* RE 0x45d400 = 0.01 u/ms */
#define CAM_YAW_RATE   1.0f            /* RE 0x45d308 = 0.001 rad/ms */
#define CAM_PIT_DEF    0.686f          /* ~39.3 deg */
#define CAM_PIT_MAX    1.553343f       /* 89.0 deg (RE 0x45d40c) */
#define CAM_PIT_OVER   1.5691f         /* 89.9 deg occlusion overhead (RE 0x45d314) */
#define CAM_PIT_RATE   0.8726646f      /* 50 deg/s (RE 0x45d408 = 0.05 deg/ms) */

void cam_smooth_init(struct cam_smooth *cs, float fwd_x, float fwd_y)
{
	cs->fx = fwd_x;
	cs->fy = fwd_y;
	cs->pitch = CAM_PIT_DEF;
	cs->user_pitch = CAM_PIT_DEF;
	cs->dist = CAM_DIST_DEF;
	cs->dist_user = CAM_DIST_DEF;
	cs->yaw_off = 0.0f;
	cs->overview = false;
}

void cam_control_update(struct cam_smooth *cs, float dt,
                        int zoom_dir, int yaw_dir, int pitch_dir, bool overview)
{
	if (cs->dist_user < CAM_DIST_MIN) cs->dist_user = CAM_DIST_DEF;
	if (cs->dist < CAM_DIST_MIN)      cs->dist = cs->dist_user;
	if (cs->user_pitch < CAM_PIT_DEF) cs->user_pitch = CAM_PIT_DEF;

	if (zoom_dir != 0) {
		cs->dist_user += (float)zoom_dir * CAM_ZOOM_RATE * dt;
		if (cs->dist_user < CAM_DIST_MIN) cs->dist_user = CAM_DIST_MIN;
		if (cs->dist_user > CAM_DIST_MAX) cs->dist_user = CAM_DIST_MAX;
	}
	if (yaw_dir != 0)
		cs->yaw_off += (float)yaw_dir * CAM_YAW_RATE * dt;
	if (pitch_dir != 0) {
		cs->user_pitch += (float)pitch_dir * CAM_PIT_RATE * dt;
		if (cs->user_pitch < CAM_PIT_DEF) cs->user_pitch = CAM_PIT_DEF;
		if (cs->user_pitch > CAM_PIT_MAX) cs->user_pitch = CAM_PIT_MAX;
	}
	cs->overview = overview;
}

bool cam_seg_hits_obb(r_vec3 a, r_vec3 b, const struct cam_obb *obb)
{
	/* transform segment endpoints into the OBB's local space (inverse Z-yaw). */
	float c = cosf(obb->yaw_rad), s = sinf(obb->yaw_rad);
	float ax = a.x - obb->pos.x, ay = a.y - obb->pos.y, az = a.z - obb->pos.z;
	float bx = b.x - obb->pos.x, by = b.y - obb->pos.y, bz = b.z - obb->pos.z;
	float p0[3] = {  ax * c + ay * s, -ax * s + ay * c, az };
	float p1[3] = {  bx * c + by * s, -bx * s + by * c, bz };
	float mn[3] = { obb->bmin.x, obb->bmin.y, obb->bmin.z };
	float mx[3] = { obb->bmax.x, obb->bmax.y, obb->bmax.z };

	/* Kay-Kajiya slab intersection for t in [0, 1] (equivalent to 6-axis SAT). */
	float tmin = 0.0f, tmax = 1.0f;
	for (int k = 0; k < 3; k++) {
		float d = p1[k] - p0[k];
		if (fabsf(d) < 1e-8f) {
			if (p0[k] < mn[k] || p0[k] > mx[k])
				return false;
			continue;
		}
		float inv = 1.0f / d;
		float t0 = (mn[k] - p0[k]) * inv;
		float t1 = (mx[k] - p0[k]) * inv;
		if (t0 > t1) { float tmp = t0; t0 = t1; t1 = tmp; }
		if (t0 > tmin) tmin = t0;
		if (t1 < tmax) tmax = t1;
		if (tmin > tmax)
			return false;
	}
	return true;
}

/* third-person boom/follow camera (occlusion-aware + zoom/overview/orbit). */
r_camera follow_cam(const jjm_level *l, r_vec3 jw, float fwd_x, float fwd_y,
                    struct cam_smooth *cs, float dt, bool freecam_active, bool dying,
                    const struct cam_obb *obbs, int num_obbs)
{
	if (cs->dist_user < CAM_DIST_MIN) cs->dist_user = CAM_DIST_DEF;
	if (cs->dist < CAM_DIST_MIN)      cs->dist = cs->dist_user;
	if (cs->user_pitch < CAM_PIT_DEF) cs->user_pitch = CAM_PIT_DEF;

	if (!freecam_active) {
		float k = 1.0f - expf(-10.0f * dt);
		cs->fx += (fwd_x - cs->fx) * k;
		cs->fy += (fwd_y - cs->fy) * k;
		float len = sqrtf(cs->fx * cs->fx + cs->fy * cs->fy);
		if (len > 1e-4f) { cs->fx /= len; cs->fy /= len; }
	}

	/* apply manual azimuth offset (CamMode Left/Right) to the eased facing vector */
	float ca = cosf(cs->yaw_off), sa = sinf(cs->yaw_off);
	float dfx = cs->fx * ca - cs->fy * sa;
	float dfy = cs->fx * sa + cs->fy * ca;

	/* ease boom distance toward 40.0 (OverView) or player's zoom radius (RE 0.005/ms) */
	if (!freecam_active && !dying) {
		float want_d = cs->overview ? CAM_DIST_OVER : cs->dist_user;
		cs->dist += (want_d - cs->dist) * (1.0f - expf(-5.0f * dt));
	}

	/* Boom camera: eye sits `cs->dist` behind John along a pitch angle. When a wall
	 * occludes the line from John to the eye, the pitch eases toward overhead so the
	 * camera rises above the obstruction and looks down (never through it) — per RE
	 * (occlusion raycast -> pitch snaps toward vertical). Tested at `user_pitch` so it
	 * doesn't flip-flop once already swung up; overview lifts pitch for a clear survey. */
	r_vec3 piv = { jw.x, jw.y, jw.z + 1.0f };   /* boom pivot ~ John's body centre */
	if (!freecam_active && !dying) {
		float ref_p = cs->user_pitch;
		float ch = cosf(ref_p), sh = sinf(ref_p);
		float ray_d = cs->dist_user;
		r_vec3 de = { piv.x - dfx * ray_d * ch, piv.y - dfy * ray_d * ch,
		              piv.z + ray_d * sh };
		bool blocked = false;
		if (!cs->overview) {
			for (int s = 1; s <= 20 && !blocked; s++) {
				float u = (float)s / 20.0f;
				float sx = piv.x + (de.x - piv.x) * u;
				float sy = piv.y + (de.y - piv.y) * u;
				float sz = piv.z + (de.z - piv.z) * u;
				int cxx = (int)floorf(sx), cyy = (int)floorf(sy);
				if (cxx < 0 || cyy < 0 || cxx >= l->dim_x || cyy >= l->dim_y)
					continue;
				if (l->tiles[cxx][cyy].type == TT_VOID)
					continue;
				if (sz < (float)l->tiles[cxx][cyy].z_pos - 0.05f)
					blocked = true;   /* sample is inside a solid slab */
			}
			/* RE build_orbit_camera_view -> FUN_00423240: also test static .leo
			 * 3D decoration OBBs (e.g., beehives, pillars, walls). */
			for (int i = 0; i < num_obbs && !blocked; i++) {
				if (cam_seg_hits_obb(piv, de, &obbs[i]))
					blocked = true;
			}
		}
		float base_want = cs->overview && cs->user_pitch < 1.134f ? 1.134f : cs->user_pitch;
		float want = blocked ? CAM_PIT_OVER : base_want;
		cs->pitch += (want - cs->pitch) * (1.0f - expf(-6.0f * dt));
	}
	float pch = cosf(cs->pitch), psh = sinf(cs->pitch);
	float look_ahead = cs->overview ? 0.0f : 2.0f;
	return (r_camera){
		.pos    = { piv.x - dfx * cs->dist * pch, piv.y - dfy * cs->dist * pch,
		            piv.z + cs->dist * psh },
		.target = { jw.x + dfx * look_ahead, jw.y + dfy * look_ahead, jw.z + 1.2f },
		.up     = { 0, 0, 1 },
		.fovy   = 50.0f,
	};
}

/* frozen death overview latched on the death cell (see camera.h). */
r_camera death_cam(float dx, float dy, float dz, float a0)
{
	const float el = 60.0f * 0.01745329f, dd = 7.0f;   /* elevation / distance defaults */
	float hz = dd * cosf(el);
	return (r_camera){
		.pos    = { dx + cosf(a0) * hz, dy + sinf(a0) * hz, dz + dd * sinf(el) },
		.target = { dx, dy, dz + 1.2f },
		.up     = { 0, 0, 1 },
		.fovy   = 50.0f,
	};
}
