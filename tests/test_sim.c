/* Headless unit tests for engine-agnostic sim & scoring rules (no assets needed):
 *  - 1-deep turn pre-buffer (RE FUN_0041fb50/0041fbf0, pad3b)
 *  - Teleporter 500ms charge + 500ms arrival cooldown (RE skippy_tick 0x438770)
 *  - Vitality score formula clamp((jumps / play_time) * 25, 0, 100) (RE 0x4151ba)
 *  - Enemy splat/fall events & death removal (SplatCatcher/Thrower, FallCatcher/Thrower) */
#include "formats/jjm.h"
#include "sim/sim.h"
#include "game/score.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void expect(int ok, const char *what)
{
	printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		fails++;
}

static jjm_level lvl;
static sim_state sim;

static void make_flat(int w, int h, uint8_t z)
{
	memset(&lvl, 0, sizeof lvl);
	lvl.dim_x = (uint8_t)w;
	lvl.dim_y = (uint8_t)h;
	for (int x = 1; x < w - 1; x++)
		for (int y = 1; y < h - 1; y++) {
			lvl.tiles[x][y].type = TT_FLOOR;
			lvl.tiles[x][y].z_pos = z;
		}
}

static int has_event(unsigned char type)
{
	for (int i = 0; i < sim.num_events; i++)
		if (sim.events[i].type == type)
			return 1;
	return 0;
}

int main(void)
{
	printf("Turn pre-buffer (pad3b 1-deep):\n");
	{
		make_flat(10, 6, 1);
		lvl.tiles[5][3].type = TT_SPAWN;
		lvl.tiles[5][3].clip_rule = 1;           /* DIR_NX */
		sim_init(&sim, &lvl);

		sim_forward(&sim);
		expect(sim.p.moving && sim.p.tx == 4, "player starts forward hop 5->4");
		sim_tick(&sim, 0.10f);                   /* mid-hop (0.10 / 0.20 = 0.50) */
		sim_turn(&sim, +1);                      /* queue right turn mid-hop */
		sim_turn(&sim, -1);                      /* second turn ignored (1-deep) */
		expect(sim.p.moving && !sim.p.turning && sim.p.buf_turn == 1,
		       "mid-hop turn buffered (1-deep, does not interrupt hop)");

		/* hold forward on arrival frame: buffered turn must still take priority */
		sim_forward(&sim);
		sim_tick(&sim, 0.12f);                   /* arrives with 0.02s (10%) overshoot */
		expect(!sim.p.moving && sim.p.turning && sim.p.turn_dir == 1
		       && sim.p.cx == 4 && sim.p.buf_turn == 0 && sim.p.turn_t > 0.05f,
		       "buffered turn fires immediately on hop arrival carrying overshoot");
	}

	printf("Teleporter 500ms charge + 500ms arrival cooldown:\n");
	{
		make_flat(10, 6, 1);
		lvl.tiles[5][3].type = TT_SPAWN;
		lvl.tiles[5][3].clip_rule = 1;           /* DIR_NX */
		lvl.tiles[4][3].type = TT_TELEPORT;
		lvl.tiles[4][3].clip_rule = 1;
		lvl.tiles[8][3].type = TT_TELEPORT;
		lvl.tiles[8][3].clip_rule = 1;
		sim_init(&sim, &lvl);

		sim_forward(&sim);                       /* step onto (4,3) teleporter */
		sim_tick(&sim, 0.21f);                   /* arrive -> enters charge state 1 */
		expect(sim.p.cx == 4 && sim.p.tele_state == 1 && has_event(SIM_EV_TELEPORT),
		       "landing on teleporter enters charge state 1 and emits SIM_EV_TELEPORT");
		sim.num_events = 0;

		sim_tick(&sim, 0.30f);                   /* 300ms < 500ms: still charging */
		sim_forward(&sim);                       /* input blocked during charge */
		expect(sim.p.cx == 4 && sim.p.tele_state == 1 && !sim.p.moving,
		       "stays on source pad and blocks input before 500ms charge elapses");

		sim_tick(&sim, 0.25f);                   /* 550ms >= 500ms: warps -> state 2 */
		expect(sim.p.cx == 8 && sim.p.cy == 3 && sim.p.tele_state == 2
		       && sim.stats.teleports == 1 && has_event(SIM_EV_TELEPORT),
		       "warps after 500ms to paired pad and enters 500ms arrival cooldown");
		sim.num_events = 0;

		sim_tick(&sim, 0.30f);
		sim_forward(&sim);                       /* still locked during cooldown */
		expect(sim.p.tele_state == 2 && !sim.p.moving,
		       "blocks input during 500ms arrival cooldown");

		sim_tick(&sim, 0.25f);                   /* cooldown expires -> state 0 */
		expect(sim.p.tele_state == 0 && sim.p.cx == 8,
		       "unlocks after 500ms cooldown without bouncing back");

		sim_forward(&sim);                       /* step off destination pad (8->7) */
		expect(sim.p.moving && sim.p.tx == 7,
		       "can step off destination pad once cooldown clears");
	}

	printf("Vitality score formula (RE 0x4151ba..0x4151fd):\n");
	{
		make_flat(6, 6, 1);
		lvl.tiles[2][2].type = TT_SPAWN;
		sim_init(&sim, &lvl);

		score_summary sum;
		score_compute(&sum, &sim, &lvl, 10.0f, 0);
		expect(sum.count[SC_VITALITY] == 0 && sum.points[SC_VITALITY] == 0,
		       "play_time == 0 yields 0 vitality safely");

		sim.stats.jumps = 8;
		sim.stats.play_time = 4.0f;              /* 2 hops/s * 25 = 50 */
		score_compute(&sum, &sim, &lvl, 10.0f, 0);
		expect(sum.count[SC_VITALITY] == 50 && sum.points[SC_VITALITY] == 50,
		       "8 jumps in 4.0s yields 50 vitality");

		sim.stats.jumps = 40;
		sim.stats.play_time = 2.0f;              /* 20 hops/s * 25 = 500 -> clamped 100 */
		score_compute(&sum, &sim, &lvl, 10.0f, 0);
		expect(sum.count[SC_VITALITY] == 100 && sum.points[SC_VITALITY] == 100,
		       "high jump rate clamps vitality at 100");
	}

	printf("Enemy splat & fall events:\n");
	{
		/* Catcher & thrower splat from >2-block drop */
		make_flat(8, 6, 1);
		lvl.tiles[1][2].type = TT_SPAWN;
		lvl.tiles[4][2].pickup_type = PU_CATCHER;
		lvl.tiles[4][2].clip_rule = 11;          /* crystal death-drop */
		lvl.tiles[5][2].pickup_type = PU_THROWER;
		sim_init(&sim, &lvl);

		sim_player *c = &sim.enemies[0];
		sim_player *t = &sim.enemies[1];
		c->falling = true; c->fall_from = 4.0f; c->rz = 1.05f; c->fall_v = -5.0f;
		t->falling = true; t->fall_from = 4.0f; t->rz = 1.05f; t->fall_v = -5.0f;
		sim.num_events = 0;
		sim_tick(&sim, 0.05f);
		expect(has_event(SIM_EV_ESPLAT) && has_event(SIM_EV_TSPLAT),
		       "catcher & thrower >2-block drops emit SIM_EV_ESPLAT and SIM_EV_TSPLAT");
		expect(c->dying_t > 0.0f && t->dying_t > 0.0f && sim.stats.enemies == 2,
		       "splatted enemies enter death anim and count toward destroyed enemies");

		sim_tick(&sim, 0.70f);                   /* finish death anim -> removed + crystal drop */
		expect(c->removed && t->removed && sim_pickup_at(&sim, 4, 2) == PU_CRYSTAL,
		       "splatted enemies are permanently removed and drop carried pickups");

		/* Catcher & thrower void-fall when destruct floor collapses beneath them */
		make_flat(8, 6, 1);
		lvl.tiles[1][2].type = TT_SPAWN;
		lvl.tiles[4][2].type = TT_DESTRUCT;
		lvl.tiles[4][2].pickup_type = PU_CATCHER;
		lvl.tiles[5][2].type = TT_DESTRUCT;
		lvl.tiles[5][2].pickup_type = PU_THROWER;
		sim_init(&sim, &lvl);
		sim.enemy_freeze_t = 10.0f;              /* hold them on the destruct tiles */
		sim.destruct_open[4][2] = true;
		sim.destruct_open[5][2] = true;
		sim.num_events = 0;
		sim_tick(&sim, 0.016f);
		expect(has_event(SIM_EV_EFALL) && has_event(SIM_EV_TFALL),
		       "catcher & thrower dropping into void emit SIM_EV_EFALL and SIM_EV_TFALL");
	}

	printf("John Harakiri (RE 0x41fc90):\n");
	{
		make_flat(8, 6, 1);
		lvl.tiles[4][3].type = TT_SPAWN;
		lvl.tiles[4][3].clip_rule = 1;
		sim_init(&sim, &lvl);

		/* mid-hop: ignored (move_turn_state != 0) */
		sim_forward(&sim);
		sim_harakiri(&sim);
		expect(sim.p.alive && sim.p.moving, "harakiri ignored while mid-hop");

		/* settle to idle (first tick chains buf_move from sim_forward; second lands idle) */
		sim_tick(&sim, 0.25f);
		sim_tick(&sim, 0.25f);
		sim.num_events = 0;
		sim_harakiri(&sim);
		expect(!sim.p.alive && has_event(SIM_EV_SPLAT),
		       "harakiri while idle kills player and emits SIM_EV_SPLAT");
	}

	printf("Paraglide deploy sound event (MoveParaglidingStart):\n");
	{
		make_flat(8, 6, 1);
		lvl.tiles[4][3].type = TT_SPAWN;
		lvl.tiles[4][3].z_pos = 6;
		lvl.tiles[4][3].clip_rule = 1;           /* face -X toward (3,3) at z=1 (5-block drop) */
		sim_init(&sim, &lvl);
		sim.inv[PU_PARAGLIDE] = 1;
		sim_forward(&sim);
		sim.num_events = 0;
		for (int i = 0; i < 60 && !sim.p.gliding; i++)
			sim_tick(&sim, 0.03f);
		expect(sim.p.gliding && sim.inv[PU_PARAGLIDE] == 0 && has_event(SIM_EV_PARASTART),
		       "dropping >2 cells with paraglide deploys chute and emits SIM_EV_PARASTART");
	}

	printf(fails ? "test_sim: %d FAILURE(S)\n" : "test_sim: all ok\n", fails);
	return fails != 0;
}
