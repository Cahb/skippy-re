# RE Notes: `Explode`, `Flash`, `NoMoveStates`, `.leo` Euler Rotation, and `.par` Generators

Verified against `KaRoo/Karoo.exe` and `KaRoo/Karoo.exe.c`.

## 1. `.thm` `Explode` (`FUN_0040c110` @ `0x40fb12`, `FUN_00438170`..`FUN_004384d0`)
- Syntax (`Model { ... }`, `uVar20 > 6`, 6 float args):
  `Explode <spd_base> <spd_var> <fade_rate> <cx> <cy> <cz>`
  (Example: `Explode 2 0.1 200 0 0.4 0`)
- `FUN_00438170(this, spd_base, spd_var)` fills a 30-entry table of radial triangle velocities via `FUN_00448fb0`.
- `FUN_004381a0(this, fade_rate)` computes triangle dissolve rate `num_verts * fade_rate * (1/300)`.
- `(cx, cy, cz)` is rotated `-90°` about X into Z-up model space `(cx, -cz, cy)` and passed to `FUN_004381d0` as the explosion origin: each triangle's velocity direction is `normalize(tri_centroid - center)`.

## 2. `.thm` `Flash` (`FUN_0040c110` @ `0x410de3`, `FUN_004095f0` `case 1` @ `0x40a842..0x40a960`)
- Syntax (`Texture { ... }`, `uVar20 > 3`):
  `Flash <scale> <rate> <dir_mode>` (`+0x3e9`, `+0x3ed`, `+0x3f1`)
- Per-frame computation (`0x40a842..0x40a888`):
  - `f = fmod(time_ms * rate, 1.0)` (`0x45d2e8 = 1.0`)
  - `s = f * scale`
  - `switch ((int)dir_mode)` (`1..4`) pushes quad UVs outward by `±s` with CLAMP addressing so the additive glow converges inward along horizontal (`1`), vertical (`2`), diagonal-1 (`3`), or diagonal-2 (`4`). Stacking two exit layers with modes `3` and `4` forms the converging X-star flash.

## 3. `.thm` `NoMoveStates` (`FUN_0040c110` @ `0x40d0f1`, `FUN_004095f0` @ lines 9718 & 43995)
- Sets `*(int*)(mesh + 0x5b1) = 1`.
- At draw time: when `0`, selects the `.ani` clip matching the actor's movement state (`param_7`); when `1`, bypasses movement states and continuously loops clip `0x14` (`FUN_00401970` `case 0x14` → slot 0 = `walk_forward`) on wall-clock time.

## 4. `.leo` Euler Rotation (`FUN_00422...` @ lines 29285–29465)
- Static `.leo` `Model` entries store `(rot_x, rot_y, rot_z)` in radians (`+0x19d`, `+0x1a1`, `+0x1a5`) and compose the local orientation matrix as `Rz(rot_z) * Ry(rot_y) * Rx(rot_x)` before translation.

## 5. `.par` Generator Coverage (`FUN_004485d0` @ lines 53020–53210, vtables `0x45f044`/`0x45f06c`/`0x45f094`)
- Factory recognizes 5 concrete generator classes: `PointGenerator`, `BoxGenerator`, `StdGenerator`, `XStdGenerator`, and `CylinderGenerator`.
- Both `PointGenerator` (`0x45f044`) and `BoxGenerator` (`0x45f06c`) inherit the base no-op `FUN_004485c0` (`return 1`) for `Write`/`Read` (0 serialized bytes); only `StdGenerator`, `XStdGenerator`, and `CylinderGenerator` serialize fields. `src/formats/par.c` now accepts all 5 classes.
