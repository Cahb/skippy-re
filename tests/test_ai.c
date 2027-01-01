/* Enemy-AI wake/route regression vs original-game footage (re_g6_enemy_ai.md).
 *
 * Facts encoded (observed frame-by-frame in the original):
 *  - Forest\EnemyStart: the frog at (13,13) opens by hopping -Y: (13,12) then
 *    (13,11) — the backward search's fixed expansion order + LIFO ties pick the
 *    column route, not the row route.
 *  - Space\Bonus: NO robot moves while the player sits at spawn (the 50-pop budget
 *    never reaches them through the glue/ice/jump-pad conveyor). The robot at
 *    (5,8) wakes when the player stands on (7,8); the one at (10,5) wakes at
 *    (10,7).
 */
#include "formats/jjm.h"
#include "formats/asset.h"
#include "sim/sim.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void expect(int ok, const char *what)
{
	printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		fails++;
}

static jjm_level lvl;   /* file-scope: too big for the stack */
static sim_state sim;

static int load(const char *base, const char *rel)
{
	char p[1024];
	if (!asset_resolve(base, rel, p, sizeof p) || !jjm_load(p, &lvl)) {
		printf("  SKIP %s (not found)\n", rel);
		return 0;
	}
	sim_init(&sim, &lvl);
	return 1;
}

static sim_player *enemy_at(int x, int y)
{
	for (int i = 0; i < sim.num_enemies; i++)
		if (sim.enemies[i].home_x == x && sim.enemies[i].home_y == y)
			return &sim.enemies[i];
	return NULL;
}

/* pin the player to a cell (as if standing there) without touching enemy state */
static void player_at(int x, int y)
{
	sim.p.cx = x; sim.p.cy = y;
	sim.p.rx = (float)x; sim.p.ry = (float)y;
	sim.p.moving = sim.p.turning = sim.p.falling = false;
}

/* run `secs` of sim; true if enemy e commits any action (turn or hop) during it */
static int acts_within(sim_player *e, float secs)
{
	for (float t = 0.0f; t < secs; t += 0.016f) {
		sim_tick(&sim, 0.016f);
		if (e->turning || e->moving)
			return 1;
	}
	return 0;
}

/* synthetic floor grid helper (no external assets needed) */
static void make_flat_grid(int w, int h)
{
	memset(&lvl, 0, sizeof lvl);
	lvl.dim_x = (uint8_t)w;
	lvl.dim_y = (uint8_t)h;
	for (int x = 1; x < w - 1; x++)
		for (int y = 1; y < h - 1; y++) {
			lvl.tiles[x][y].type = TT_FLOOR;
			lvl.tiles[x][y].z_pos = 1;
		}
}

static void run_synthetic_tests(void)
{
	printf("Synthetic — AI type 7 (flee + player avoidance + crystal death-drop):\n");
	{
		make_flat_grid(12, 5);
		lvl.tiles[2][2].type = TT_SPAWN;
		lvl.tiles[4][2].pickup_type = PU_CATCHER;
		lvl.tiles[4][2].clip_rule = 7;
		sim_init(&sim, &lvl);
		sim_player *e = &sim.enemies[0];
		expect(e->ai_type == 7 && e->ai_cap == 150 && e->drop_pickup == PU_CRYSTAL,
		       "type 7 initializes with cap=150 and crystal death-drop");
		for (int i = 0; i < 400 && !e->moving; i++)
			sim_tick(&sim, 0.016f);
		expect(e->moving && e->tx > 4, "type 7 flees away from player (+X toward farthest tile)");

		/* player-blocking corridor: player sits between type-7 and the far end -> routes around */
		make_flat_grid(9, 5);
		lvl.tiles[4][2].type = TT_SPAWN;            /* player blocks middle lane */
		lvl.tiles[3][2].pickup_type = PU_CATCHER;
		lvl.tiles[3][2].clip_rule = 7;
		sim_init(&sim, &lvl);
		e = &sim.enemies[0];
		for (int i = 0; i < 400 && !e->moving; i++)
			sim_tick(&sim, 0.016f);
		expect(e->moving && !(e->tx == 4 && e->ty == 2),
		       "type 7 routes around player cell (reservation == 4)");

		/* kill the fleeing enemy on solid ground -> drops PU_CRYSTAL on its cell */
		e->moving = false;
		e->cx = 5; e->cy = 2; e->rx = 5.5f; e->ry = 2.5f; e->rz = 1.0f;
		e->dying_t = 0.05f;
		sim_tick(&sim, 0.1f);
		expect(e->removed && sim_pickup_at(&sim, 5, 2) == PU_CRYSTAL,
		       "type 7 drops collectible PU_CRYSTAL upon ground death");
	}

	printf("Synthetic — AI type 3 (crystal eater within dist < 5):\n");
	{
		make_flat_grid(12, 5);
		lvl.tiles[1][2].type = TT_SPAWN;
		lvl.tiles[6][2].pickup_type = PU_CATCHER;
		lvl.tiles[6][2].clip_rule = 3;
		lvl.tiles[8][2].pickup_type = PU_CRYSTAL;   /* dist 2 from enemy, away from player */
		sim_init(&sim, &lvl);
		sim_player *e = &sim.enemies[0];
		bool ate = false;
		for (int i = 0; i < 600 && !ate; i++) {
			sim_tick(&sim, 0.016f);
			if (sim_pickup_at(&sim, 8, 2) == 0)
				ate = true;
		}
		expect(ate && e->cx == 8 && e->cy == 2,
		       "type 3 walks to crystal (away from player) and eats it");
	}

	printf("Synthetic — AI type 2 (switch saboteur):\n");
	{
		make_flat_grid(12, 5);
		lvl.tiles[1][2].type = TT_SPAWN;
		lvl.tiles[5][2].pickup_type = PU_CATCHER;
		lvl.tiles[5][2].clip_rule = 2;
		lvl.tiles[7][2].type = TT_SWITCH;
		lvl.tiles[7][2].clip_rule = 1;
		lvl.tiles[7][3].type = TT_BRIDGE_X;
		lvl.tiles[7][3].clip_rule = 1;
		lvl.tiles[8][3].type = TT_VOID;
		sim_init(&sim, &lvl);
		sim.bridges[0].extended = true;             /* activate bridge so switch (7,2) is active */
		sim_player *e = &sim.enemies[0];
		for (int i = 0; i < 400 && !e->moving; i++)
			sim_tick(&sim, 0.016f);
		expect(e->moving && e->tx == 6 && e->ty == 2,
		       "type 2 moves toward active switch (7,2) instead of player (1,2)");
	}

	printf("Synthetic — AI type 5 (leader-follow, cap 150) & clip >= 101 facing:\n");
	{
		make_flat_grid(12, 5);
		lvl.tiles[1][2].type = TT_SPAWN;
		lvl.tiles[3][2].pickup_type = PU_THROWER;
		lvl.tiles[3][2].clip_rule = 5;
		lvl.tiles[9][2].pickup_type = PU_CATCHER;
		lvl.tiles[9][2].clip_rule = 102;            /* facing = SPAWN_FACE[2] = DIR_PY, mode 0 */
		sim_init(&sim, &lvl);
		sim_player *esc = &sim.enemies[0];
		sim_player *ldr = &sim.enemies[1];
		expect(esc->ai_type == 5 && esc->ai_cap == 150, "type 5 has cap 150");
		expect(ldr->ai_type == 0 && ldr->facing == DIR_PY,
		       "clip_rule=102 sets initial facing DIR_PY and resets ai_type=0");
		for (int i = 0; i < 400 && !esc->moving; i++)
			sim_tick(&sim, 0.016f);
		expect(esc->moving && esc->tx == 4, "type 5 moves toward live catcher leader (+X)");

		ldr->removed = true;
		esc->moving = esc->turning = false;
		sim_tick(&sim, 0.016f);
		expect(esc->ai_idle && !esc->moving, "type 5 goes idle when no catcher leader exists");
	}

	printf("Synthetic — clip_rule 11/77 drops & exact 3D catch sphere (< 0.5):\n");
	{
		make_flat_grid(8, 5);
		lvl.tiles[2][2].type = TT_SPAWN;
		lvl.tiles[4][2].pickup_type = PU_CATCHER;
		lvl.tiles[4][2].clip_rule = 11;             /* drops crystal + increments crystals_total */
		lvl.tiles[5][2].pickup_type = PU_CATCHER;
		lvl.tiles[5][2].clip_rule = 77;             /* drops heart */
		sim_init(&sim, &lvl);
		expect(sim.crystals_total == 1 && sim.enemies[0].drop_pickup == PU_CRYSTAL
		       && sim.enemies[1].drop_pickup == PU_HEART,
		       "clip 11/77 configure crystal(+total)/heart death-drops");

		/* dist = 0.55 horizontally: player idle at (2.5,2.5,1.0), enemy mid-hop 3->2 at t=0.45 -> rx=3.05 */
		sim_player *e = &sim.enemies[0];
		sim.enemies[1].removed = true;
		e->moving = true; e->turning = false;
		e->fx = 3; e->fy = 2; e->tx = 2; e->ty = 2;
		e->move_t = 0.44f;
		sim_tick(&sim, 0.0001f);
		expect(sim.p.alive, "horizontal dist 0.56 (> 0.50) does NOT catch player");

		/* dist = 0.44 horizontally -> CAUGHT */
		e->move_t = 0.56f;
		sim_tick(&sim, 0.0001f);
		expect(!sim.p.alive, "horizontal dist 0.44 (< 0.50) catches player");

		/* vertical separation dz = 0.60 (dx=dy=0) on a stair step -> NOT caught (3D sphere < 0.5) */
		make_flat_grid(8, 5);
		lvl.tiles[2][2].type = TT_SPAWN;
		lvl.tiles[2][2].z_pos = 1;
		lvl.tiles[3][2].type = TT_STAIR_PX;
		lvl.tiles[3][2].z_pos = 1;                  /* cell_top = 1.5 */
		lvl.tiles[4][2].type = TT_FLOOR;
		lvl.tiles[4][2].z_pos = 2;                  /* cell_top = 2.0 */
		lvl.tiles[4][2].pickup_type = PU_CATCHER;
		sim_init(&sim, &lvl);
		e = &sim.enemies[0];
		/* player idle on (3,2) at z=1.5; enemy mid-hop from (4,2) z=2.0 -> (3,2) z=1.5 is dz<=0.5,
		 * instead put player on (2,2) z=1.0 and enemy on elevator at (2,2) z=1.6 -> dx=dy=0, dz=0.6 */
		sim.p.cx = 2; sim.p.cy = 2;
		sim.num_elevators = 1;
		sim.elevators[0] = (sim_elevator){ .cx = 2, .cy = 2, .z0 = 1, .z1 = 3, .z = 1.6f, .phase = 0 };
		e->cx = 2; e->cy = 2; e->turning = true; e->turn_t = 0.0f;
		e->ride_kind = 2; e->ride_idx = 0;          /* enemy carried at z=1.6 while player is at z=1.0 */
		sim.p.moving = true; sim.p.fx = 2; sim.p.fy = 2; sim.p.tx = 2; sim.p.ty = 2; sim.p.move_t = 0.0f;
		sim.p.rz = 1.0f;
		/* ride_carry runs on e -> e->rz = 1.6; tick_moving sets sim.p.rz = cell_top(2,2)=1.0 (override via elev?) */
		/* simplest: put player at (2,2) z=1.0 (no elev), enemy on (3,2) elevator at z=1.6 moving? No,
		 * dynamic_floor(2,2) returns elev z=1.6, so test (2,2) z=1 vs (3,2) z=2 with dx=0.45, dz=0.35 -> dist=0.57 */
		sim.num_elevators = 0;
		lvl.tiles[3][2].type = TT_FLOOR;
		lvl.tiles[3][2].z_pos = 2;
		sim.p.moving = false; sim.p.cx = 2; sim.p.cy = 2;   /* rx=2.5, rz=1.0 */
		e->ride_kind = 0; e->turning = false; e->moving = true;
		e->fx = 3; e->fy = 2; e->tx = 2; e->ty = 2; e->move_t = 0.70f;
		/* non-step hop from z=2 -> z=1 stays at rz=2.0 -> dx=0.30, dz=1.0 -> dist=1.04 >= 0.5 */
		sim_tick(&sim, 0.0001f);
		expect(sim.p.alive, "vertical separation (dx=0.30, dz=1.00) does NOT catch player");
	}
}

int main(int argc, char **argv)
{
	const char *base = (argc > 1) ? argv[1] : "../game_root/SkippyAdventure";

	printf("Forest\\EnemyStart — opening route:\n");
	if (load(base, "Levels\\Forest\\EnemyStart.jjm")) {
		sim_player *frog = enemy_at(13, 13);
		expect(frog != NULL, "frog spawns at (13,13)");
		if (frog) {
			/* let it decide: it turns first (spawns facing -X), then hops */
			for (int i = 0; i < 400 && !frog->moving; i++)
				sim_tick(&sim, 0.016f);
			expect(frog->moving && frog->tx == 13 && frog->ty == 12,
			       "first hop is -Y onto (13,12)   [footage: column route]");
			for (int i = 0; i < 400 && !(frog->moving && frog->ty == 11); i++)
				sim_tick(&sim, 0.016f);
			expect(frog->moving && frog->tx == 13 && frog->ty == 11,
			       "second hop continues -Y onto (13,11)");
		}
	}

	printf("Space\\Bonus — conveyor-gated aggro:\n");
	if (load(base, "Levels\\Space\\Bonus.jjm")) {
		sim_player *r1 = enemy_at(5, 8), *r2 = enemy_at(10, 5);
		expect(r1 && r2, "robots spawn at (5,8) and (10,5)");
		if (r1 && r2) {
			int moved = 0;
			for (float t = 0.0f; t < 2.0f; t += 0.016f) {
				sim_tick(&sim, 0.016f);
				for (int i = 0; i < sim.num_enemies; i++)
					moved |= sim.enemies[i].turning || sim.enemies[i].moving;
			}
			expect(!moved, "no robot self-aggros with the player at spawn");

			sim_init(&sim, &lvl);                    /* fresh board per scenario */
			r1 = enemy_at(5, 8);
			player_at(7, 8);                         /* the observed wake tile (ice) */
			expect(acts_within(r1, 1.0f), "player on (7,8) wakes the (5,8) robot");

			sim_init(&sim, &lvl);
			r2 = enemy_at(10, 5);
			player_at(10, 7);                        /* the observed wake tile */
			expect(acts_within(r2, 1.0f), "player on (10,7) wakes the (10,5) robot");
		}
	}

	printf("Candy\\Candy01 — mover-track planning (wait for the ride):\n");
	if (load(base, "Levels\\Candy\\Candy01.jjm")) {
		/* (1,8) is a +Y mover whose track crosses void to (1,13): the track must be
		 * plannable so an enemy at (1,7) approaches, WAITS for the platform, boards,
		 * rides across, and steps off — never walking into the gap. */
		sim_player *e = &sim.enemies[0];
		expect(sim.num_enemies > 0, "level has an enemy to reposition");
		if (sim.num_enemies > 0) {
			e->cx = e->home_x = 1; e->cy = e->home_y = 7;
			e->rx = 1.0f; e->ry = 7.0f;
			e->moving = e->turning = e->falling = false;
			player_at(1, 13);
			expect(acts_within(e, 2.0f), "enemy at (1,7) plans across the mover gap");
			bool fell = false;
			float crossed = -1.0f;
			for (float t = 0.0f; t < 40.0f; t += 0.016f) {
				sim_tick(&sim, 0.016f);
				fell |= e->falling;
				if (crossed < 0.0f && e->cx == 1 && e->cy >= 12)
					crossed = t;
			}
			expect(!fell, "never hops into the open gap (waits for the platform)");
			expect(crossed >= 0.0f, "rides the platform across (reaches (1,>=12))");
		}

		/* boarding timing: a car that departs mid-hop must be REFUSED (a hop takes
		 * MOVE_DUR while the car crosses a full cell — boarding it = death) */
		sim_init(&sim, &lvl);
		e = &sim.enemies[0];
		sim_platform *pl = NULL;
		for (int i = 0; i < sim.num_platforms; i++)
			if (sim.platforms[i].hx == 1 && sim.platforms[i].hy == 8)
				pl = &sim.platforms[i];
		expect(pl != NULL, "found the (1,8) mover");
		if (pl && sim.num_enemies > 0) {
			e->cx = e->home_x = 1; e->cy = e->home_y = 7;
			e->rx = 1.0f; e->ry = 7.0f;
			e->moving = e->turning = e->falling = false;
			e->facing = DIR_PY;                  /* pre-faced: next ai act would be the hop */
			player_at(1, 13);
			pl->t = 0.05f; pl->phase = 1; pl->wait = 0.0f;   /* at home but DEPARTING */
			int hopped = 0;
			for (int i = 0; i < 3; i++) {        /* while it still looks aligned */
				sim_tick(&sim, 0.016f);
				hopped |= e->moving;
			}
			expect(!hopped, "refuses to board a departing car");
			pl->t = 0.0f; pl->phase = 0; pl->wait = 0.0f;    /* freshly parked at home */
			e->moving = e->turning = false;
			for (float t = 0.0f; t < 0.5f && !e->moving; t += 0.016f)
				sim_tick(&sim, 0.016f);
			expect(e->moving && e->tx == 1 && e->ty == 8,
			       "boards the freshly-parked car at (1,8)");
		}
	}

	run_synthetic_tests();

	printf(fails ? "test_ai: %d FAILURE(S)\n" : "test_ai: all ok\n", fails);
	return fails != 0;
}
