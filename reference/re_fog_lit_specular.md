# RE Notes: Scene Fog, `Lit`/`NOLIT`/`UNLIT`, and `Specular`

Verified against `KaRoo/Karoo.exe` (DirectDraw4 + Direct3D3) and `KaRoo/Karoo.exe.c`.

## 1. `.thm` Environment `Fog` (`FUN_0040c110` @ `0x40ed94..0x40efb7`)

Keyword `"fog"` (`DAT_0046481c`) inside `Environment { ... }` sets theme fog flag `theme_mgr + 0x6f99c = 1` (`DAT_004dc22c`), enables `D3DRENDERSTATE_FOGENABLE` (`0x1c = 1`), and configures `D3DRENDERSTATE_FOGTABLEMODE` (`0x23`):

| Syntax | `FOGTABLEMODE` (`0x23`) | Render states set |
|---|---|---|
| `Fog none <density> <hex>` | `0` (`D3DFOG_NONE`) | `FOGDENSITY` (`0x26`), `FOGCOLOR` (`0x22`) |
| `Fog exp <density> <hex>` | `1` (`D3DFOG_EXP`) | `FOGDENSITY` (`0x26`), `FOGCOLOR` (`0x22`) |
| `Fog exp2 <density> <hex>` | `2` (`D3DFOG_EXP2`) | `FOGDENSITY` (`0x26`), `FOGCOLOR` (`0x22`) |
| `Fog linear <start> <end> <hex>` | `3` (`D3DFOG_LINEAR`) | `FOGSTART` (`0x24`), `FOGEND` (`0x25`), `FOGCOLOR` (`0x22`) |

- `<hex>` is parsed with `strtoul(..., 16)` as Direct3D `D3DCOLOR` (`0xAARRGGBB` / `0x00RRGGBB`, e.g., `00222244` → RGB `(0x22, 0x22, 0x44)`).
- In `main_render_func` (`0x42792a..0x427947`), the skybox (`FUN_0043cc00`) draws with fog disabled; `if (DAT_004dc22c != 0)` then calls `SetRenderState(0x1c, 1)` right after the skybox so only the 3D world receives fog.

## 2. Direct3D3 Light & Material Setup (`FUN_00426000` @ `0x42658b..0x426700`)

The engine creates a single global directional light (`D3DLIGHT2` @ `DAT_0046c834`) and material (`D3DMATERIAL` @ `DAT_004e039c`):

- **Ambient** (`SetLightState(D3DLIGHTSTATE_AMBIENT=2, 0x00404040)` @ `0x42658b`): RGB `(64/255, 64/255, 64/255) ≈ (0.251, 0.251, 0.251)`.
- **Material** (`dwSize = 0x50`):
  - `diffuse = (0.9, 1.0, 0.9, 1.0)`
  - `ambient = (1.0, 1.0, 1.0, 1.0)`
  - `specular = (1.0, 1.0, 1.0, 1.0)`
  - `emissive = (0, 0, 0, 0)`
  - `power = 20.0` (`0x41a00000`)
- **Directional Light** (`dltType = 3 = D3DLIGHT_DIRECTIONAL`, `dwFlags = 1 = D3DLIGHT_ACTIVE`):
  - `color = (0.8, 0.8, 0.8, 1.0)`
  - `dvDirection` (D3D Y-up) = `(1.0, -1.1, 1.2)` → world Z-up travel direction `(1.0, -1.2, -1.1)` → unit vector toward light `L = (-0.5234, +0.6281, +0.5758)`.

## 3. `Lit` (`.thm`) and `LIT`/`NOLIT`/`UNLIT` (`.leo`) Polarity

Both `.thm` `Model { Lit }` (`FUN_0040c110` @ `0x40fa32`, sets `mesh + 0x5ad = 1`) and `.leo` `Model ... LIT` (`0x4243cd`, sets `obj + 0x326 = 1` → runtime `obj + 0x1bd = 1`) select between the exact same two `IDirect3DDevice3::DrawPrimitive` wrappers (`FVF = 0x212`, `D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX2`):

- **`flag == 0`** (unmarked `.thm` model, or `.leo` `NOLIT`/`UNLIT`) → `FUN_00437b40`: `dwFlags = 0x08` (`D3DDP_DONOTUPDATEEXTENTS`) → **dynamically lit by D3D3**.
- **`flag != 0`** (`.thm` `Lit`, or `.leo` `LIT`) → `FUN_00437b80`: `dwFlags = 0x18` (`D3DDP_DONOTUPDATEEXTENTS | D3DDP_DONOTLIGHT`) → **pre-lit / self-lit (fullbright, bypasses D3D3 lighting)**.

Tile slabs / `Field` layers draw with `FVF = 0x242` (`D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX2`, no normal), so tile surfaces are always unlit/fullbright.

## 4. `Specular` (`FUN_0040c110` @ `0x40faa2`, `FUN_004095f0` @ lines 9267 & 10371)

- `.thm` `Model { Specular }` sets `mesh + 0x5bd = 1`.
- At draw time: `if (mesh->specular != 0 && *(char*)(god + 0x2aa138) != 0)` calls `SetRenderState(D3DRENDERSTATE_SPECULARENABLE=0x1d, 1)`, where `god + 0x2aa138` is the Video menu **Highlights** toggle (`g_opts.highlights`). Resets `0x1d` to `0` after the mesh draw.
