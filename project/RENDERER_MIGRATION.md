# Native renderer migration — preservation baseline

This document records the existing Chapter 1 runtime contracts before any renderer migration.
It is intentionally additive: do not replace the current game loop or remove the software framebuffer
until the native backend has been implemented and validated on real 3DS hardware or a suitable emulator.

## Current implementation (audited on 2026-12-27)

- The application is built with devkitARM and libctru.
- `main.c` initializes Citro3D, but the scene is still drawn into the libctru framebuffers
  obtained through `gfxGetFramebuffer`.
- The current PICA vertex shader is a pass-through shader. Compiling it does not make the
  current scene GPU-rendered; it is not loaded or submitted by the runtime.
- Citro2D is linked by the Makefile, but there is no active Citro2D initialization/render pass
  in the existing game loop.
- The current dialogue portrait is already invoked by the dialogue drawing path. Preserve it.
- Kat, Dusty, NPCs, enemies, camera, world geometry, dialogue, mission state, save slots,
  and cinematic progression live in the existing runtime. Keep these systems intact.

## Non-regression rules

1. Keep the current software framebuffer renderer as a working fallback during migration.
2. Do not remove or rewrite gameplay state, input handling, save data format, dialogue content,
   scene progression, or cinematic timing as part of renderer work.
3. Keep the current application identity and title ID stable.
4. Do not claim GPU rendering merely because Citro3D initializes or a shader compiles.
5. A native backend is complete only after it submits real PICA200 geometry and has been
   visually checked on target hardware or a compatible emulator.
6. If native initialization or resource creation fails, fall back to the existing framebuffer path.

## Incremental migration order

### Stage A — backend boundary
Introduce a small renderer interface around scene submission while leaving gameplay simulation
and the current framebuffer drawing path unchanged. The interface must not own gameplay state.

### Stage B — PICA200 scene path
Create and load shader programs, vertex formats, GPU buffers allocated with `linearAlloc`,
and depth/color targets. Submit a small test primitive first, then migrate existing world geometry
in bounded groups. Preserve the software path as fallback.

### Stage C — 2D interface
Add a dedicated Citro2D pass for HUD and dialogue after the 3D pass is stable. Preserve the
existing comic-style dialogue layout and the already-connected pixel portrait. Add tex3ds assets
only when actual sprite assets are present.

### Stage D — audio
Add NDSP initialization, voice/channel ownership, and deterministic cleanup separately from
rendering changes. Preserve graceful operation when audio initialization fails.

### Stage E — validation
Build both CIA and 3DSX in CI. Check Old 2DS memory use, frame stability, top/bottom screen
output, controls, save/load, dialogue line wrapping, cinematic transitions, and fallback behavior.

## Acceptance checklist

- [ ] Existing Chapter 1 starts and remains playable through the same progression.
- [ ] Kat and world remain visible during movement, jumping, gravity shifts, and combat.
- [ ] Dialogue portrait and comic-style dialogue remain intact and do not overlap.
- [ ] Save slots remain readable and writable with the existing format.
- [ ] Native PICA200 geometry is actually submitted in the runtime.
- [ ] Citro2D HUD pass is visually checked.
- [ ] NDSP audio lifecycle is checked.
- [ ] CIA and 3DSX artifacts build successfully.
- [ ] Target-hardware or emulator visual validation is recorded.

This file is a preservation and implementation contract, not a claim that Stages A–E are complete.
