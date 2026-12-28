# Metal Gear Acid 2 Findings

## MGA2-F-001 - Supported disc identity

**Status:** Confirmed

**Inputs**

- Metal Gear Acid 2 USA v1.00 (`ULUS10077`)
- ISO size `917,307,392`
- ISO SHA-1 `87cebe80a93c4231bdbab26ad630c6d8e2fddab5`

**Observation**

The disc contains 476 files. `EBOOT.BIN` is encrypted, while `BOOT.BIN` is a
plaintext relocatable ELF for module `mgp_main`. The module and stage roots
contain 80 additional plaintext PRXs and 27 encrypted firmware PRXs.

**Impact**

Title configuration. No main-executable decryption step is required.

## MGA2-F-002 - Main module is statically translatable

**Status:** Confirmed

**Inputs**

- `BOOT.BIN` SHA-1 `c1fea0e177c98372eba78bb8cc4fd279f43c383b`
- `psp-recomp` commit `66c18a57bef4a470751a5d56ab53acd9420f3fb0`

**Observation**

| Property | Value |
|---|---|
| Base | `0x08804000` |
| Entry | `0x08804128` |
| GP | `0x089fa9a0` |
| Text size | `0x1cc834` |
| Image size | `0x2b3ac0` |
| Relocations | `73,393` |
| Functions | `18,401` |
| Imports | 164 stubs across 24 libraries |

Code generation emits zero trapping stubs. The exact cache reports 18,237
hits, zero misses, and zero writes on an unchanged rerun, with no generated
file timestamp changes.

**Impact**

Title configuration plus one shared `vmmov` implementation in native codegen
and interpreter fallback.

## MGA2-F-003 - Catalog matches are identity evidence only

**Status:** Confirmed

An optional local 37-function catalog reports zero exact matches and four
normalized soft-float candidates: `__extendsfdf2`, `__adddf3`, `__subdf3`,
and `__negdf2`. They remain review evidence and do not drive generated-code
reuse. Public generation does not require a catalog.

## MGA2-F-004 - Standalone boot contract

**Status:** Confirmed

**Inputs**

- PPSSPP commit `fa50bb1976065c4f8b1b47af227d367fe9771555`
- Interpreter and software renderer
- One-instruction trace at `0x08804128`

**Observation**

| State | Oracle value |
|---|---|
| Argument length | `0x21` |
| Argument pointer | `0x09fffed0` |
| Argument | `disc0:/PSP_GAME/SYSDIR/EBOOT.BIN\0` |
| `k0` | `0x09ffff00` |
| `sp` | `0x09fffe90` |
| `ra` | `0x08000030` |
| Module-start UID | `0x113` |
| Kernel next UID | `0x114` |
| Initial GE list ID | `0` |
| Priority | `0x20` |
| Stack size | `0x40000` |

The module entry creates `user_main` at `0x088041e4` (UID `0x114`) and
`Main` at `0x08804564` (UID `0x115`).

**Impact**

Title configuration. These values must not become shared defaults.

## MGA2-F-005 - Encrypted firmware modules use the `~SCE` signature

**Status:** Confirmed

Six modules needed during initial boot use `~SCE` rather than `~PSP`:
`videocodec`, `audiocodec`, `sc_sascore`, `libatrac3plus`, `mpegbase`, and
`mpeg`.

**Impact**

Shared runtime mechanism. The loader accepts either encrypted signature only
through the same exact path/hash HLE policy, with synthetic coverage for both
container types.

## MGA2-F-006 - Interpreter fallback boundaries include branch delay slots

**Status:** Confirmed

The dynamic-module interpreter originally returned at its instruction budget
after a branch but before the branch delay slot. The runtime CPU state does not
retain the reference interpreter's pending branch target, so the next fallback
segment resumed the delay-slot instruction as ordinary fall-through. This
eventually sent ZLIB down an invalid copy path that overwrote the SOUND thread
stack.

Normal taken and not-taken branches now both establish a delay slot, and an
interpreter segment may exceed its nominal budget by one instruction to finish
that slot. Exact regressions cover both outcomes at a one-instruction boundary.
The default one-million-instruction budget now advances past the former
ZLIB/SOUND corruption.

## MGA2-F-007 - UMD ioctl seek is required during native boot

**Status:** Confirmed

PPSSPP observes
`sceIoIoctlAsync(3, 0x01010005, 0x09f9faa0, 4, 0, 0)` as a UMD-file seek.
The runtime now executes synchronous and asynchronous ioctl operations through
the existing async-I/O worker, including the UMD query, seek, and read commands
used by the title. The asynchronous request completes through `SceIoAsync`
rather than returning synthetic success.

## MGA2-F-008 - Raw-LBN `libfont.prx` is an exact HLE module

**Status:** Confirmed

The title loads `PSP_GAME/USRDIR/modules/libfont.prx` through raw path
`disc0:/sce_lbn0xb760_size0x5bc0`. The module is encrypted, has SHA-1
`1b107660cd2b2c9ac946243822e67d0d421b9a91`, and PPSSPP identifies it as
`sceFont_Library`.

The exact path/hash policy accepts this module as HLE-only. A strict 55-second
native smoke run, with permissive dispatch and module loading disabled,
reached `sceFontNewLib` and `sceFontFindOptimumFont`, continued in the stage
overlay, and produced no HLE trap, interpreter fault, memory fault, or host
crash.

## MGA2-F-009 - Strict native execution reaches the 3D tutorial

**Status:** Confirmed

A clean-memstick software-renderer run captured deterministic native frames
without permissive dispatch or module loading. Presentation 120 reproduced
byte-for-byte across two independent runs with SHA-256
`e66ccf4337edff83eaebd345216d8c7fb289ead04e48ac356f7842a8832ca70c`
and displays the memory-stick check. Later checkpoints render the safety
notice, KONAMI and Kojima logos, title art, and the complete main menu.

The presentation-timed input sequence in
`tools/mga2/new_game_runtime.pad` enters **NEW GAME**, selects **EASY**,
declines MGA1 save transfer, and loads two further `mgp_stage` overlays:

| Raw path | UID | Image size |
|---|---:|---:|
| `disc0:/sce_lbn0x649f0_size0xe67` | `0x1b5` | `0x800` |
| `disc0:/sce_lbn0x66200_size0x1bf0f` | `0x1bc` | `0x16a00` |

By presentation 30000 the strict runtime renders the opening 3D tutorial,
including the player character and dialogue. The captured frame has SHA-256
`eb4abcd6e454a3c13c3724b07027ac9cac45c98e2e42d8ecda2780ee5c870d9f`.
Further scripted CIRCLE pulses advance through the opening movement
instructions. Presentation 82000 has SHA-256
`d679ddbd2b54a666fec067ad9f47658a7795cefe2902be724199307fdb5d30d2`.
No HLE trap, interpreter fault, memory fault, or host crash occurs before
either bounded clean exit.

## MGA2-F-010 - Exercised plaintext PRXs use exact guarded dispatch

**Status:** Confirmed

Ten unique dispatch tables cover the repeatedly exercised core PRXs and
stage overlays:

| Dispatch table | Module | Base | Functions | Cacheable |
|---|---|---:|---:|---:|
| `mga2_kjfs` | `KCEJ_FS` | `0x099c7b00` | 563 | 512 |
| `mga2_zlib` | `ZLIB` | `0x099d7f00` | 118 | 118 |
| `mga2_sound` | `KCEJ_SOUND` | `0x099dc000` | 919 | 831 |
| `mga2_stage_init` | `mgp_stage` | `0x09a0b500` | 215 | 215 |
| `mga2_stage_resource` | `mgp_stage` | `0x09a0b500` | 26 | 26 |
| `mga2_stage_title` | `mgp_stage` | `0x09a0b500` | 675 | 671 |
| `mga2_stage_tu0000` | `mgp_stage` | `0x09a0b500` | 843 | 843 |
| `mga2_stage_intermission` | `mgp_stage` | `0x09a0b500` | 960 | 960 |
| `mga2_stage_st0000` | `mgp_stage` | `0x09a0b500` | 187 | 187 |
| `mga2_stage_a0001` | `mgp_stage` | `0x09a0b500` | 660 | 660 |

The table is the state when these runs were made. Since then most stages have
native code too: see [Native code for the stages](#native-code-for-the-stages).

Each policy entry requires the observed path, module name, SHA-1, and runtime
base. Code generation uses runtime JAL resolution and guest-byte verification.
The two byte-identical resource overlays share one table, while activation and
deactivation select the correct table as stage images reuse `0x09a0b500`.

All 5,166 dynamic-module functions generate without a trapping stub. Together
with the main image, an exact-cache rerun reports 23,260 hits, zero misses, and
zero writes. The clang-cl Release build compiles 361 generated translation
units.

A strict scripted run logs native activation for the three core PRXs and all
eight observed stage paths. Exact instruction guards remain active after
dispatch-table activation. Tutorial runs with `SR_DISABLE_NATIVE_MODULES=*`
produce byte-identical framebuffers at presentations 30000 and 82000.
Save-based Stage 01 runs match at presentations 80000, 100000, 120000, and
130000.

Arena `a0001.prx` was isolated by disabling only
`mga2_stage_a0001`; native and interpreted captures match at presentations
28000, 32000, 38000, and 45000:

| Presentation | SHA-256 |
|---:|---|
| 28000 | `40a6fa8b5034ff4fbba5ab48f025d210e2753757003a83edd005f1facd8f0769` |
| 32000 | `ab188633aabc54d34d0dc0be9f7d8e8b720e6d332e2d827bfd71d9ec565785d5` |
| 38000 | `8a43f66be7f0896b27114ba9545d10b000aa1c63cfdce490cf668e7e2a230b85` |
| 45000 | `e8add670ff2f695c1462f40d0bbc84540817facd26b564e0debfd229a6783777` |

Disabling every earlier native module changes the Arena random-hand seed and
therefore is not a valid late-frame comparison for this path. The isolated
table differential preserves the pre-Arena execution state.

The Arena overlay later rewrites three instructions in the function at
`0x09a0f7d0`. Its exact guard therefore sends that function to the interpreter
while the remainder of the activated table stays native. A diagnostic
live-instruction native variant reduced interpreted instructions from
13,019,660 to 990,705 but did not improve measured throughput, so the exact
guard and interpreter fallback were retained. The differential above validates
the guarded dispatch policy; it does not imply that runtime-modified functions
continue executing stale native code. No unhandled code mismatch, loader
failure, HLE trap, interpreter fault, memory fault, or host crash occurs.

## MGA2-F-011 - Authentic secure saves expand runtime coverage

**Status:** Confirmed

Three public North American save archives were kept as ignored validation
inputs. The fixtures are not distributed with this project.

| Game | GameFAQs ID | Description | PSP directory | Archive SHA-256 |
|---|---:|---|---|---|
| Acid 1 | `10243` | 100% completion | `ULUS10006001` | `7c451329205896f1fa125a7152683845fa4a165b0106ec743a147bd48b748bc8` |
| Acid 2 | `11430` | After the tutorial, complete card library | `ULUS10077003` | `80a2e5967c62b3915dceea3daeb6df730d20fab3c46f2df550dfcd4c42120f54` |
| Acid 2 | `11261` | Before the new Metal Gear fight | `ULUS10077003` | `3ba054bbf48bf2feef1a0c6c10f540315993be1b1a2fc630fc2cd412d5727b44` |

The source pages are
[Metal Gear Acid saves](https://gamefaqs.gamespot.com/psp/920776-metal-gear-acid/saves)
and
[Metal Gear Acid 2 saves](https://gamefaqs.gamespot.com/psp/928434-metal-gear-acid-2/saves).

Each test uses an isolated memory-stick root containing the listed directory
beneath `PSP\SAVEDATA`:

| Script | Required save directory | Validated path |
|---|---|---|
| `tools\mga2\import_mga1_runtime.pad` | `ULUS10006001` | Import SOCOM and reach the 54-point award |
| `tools\mga2\load_save_runtime.pad` | `ULUS10077003` | Load Acid 2 slot `003` into intermission |
| `tools\mga2\stage01_runtime.pad` | `ULUS10077003` | Enter Harbor Area and advance the aircraft briefing |
| `tools\mga2\arena_runtime.pad` | `ULUS10077003` | Enter Arena Easy and reach the playable card interface |

Keep the two Acid 2 fixtures in separate memory-stick roots because both use
`ULUS10077003`.

The runtime handles savedata mode 4 and securely decrypts both formats. The
Acid 1 host file is 30,868 bytes and yields a 30,852-byte payload for game
`ULUS10006`, save `001`. Acid 2 host files are 48,800 bytes and yield
48,784-byte payloads for game `ULUS10077`, save `003`.

The Acid 1 import browser displays SOCOM, confirms the transfer, reports
`Card transfer complete.`, and awards 54 points. Both Acid 2 saves load into
intermission. The post-tutorial save enters the Harbor Area Stage 01 aircraft
briefing, while the late-game save enters Arena Easy and reaches its playable
card interface.

These paths exposed and validated exact native policy for:

| Canonical image | Raw path | SHA-1 |
|---|---|---|
| `stage/intermission/intermission.prx` | `disc0:/sce_lbn0x62240_size0x22a51` | `cc53bb130dd68d55ecbd6e179e8ab5120037ba41` |
| `stage/st0000/st0000.prx` | `disc0:/sce_lbn0x62d90_size0x5331` | `436c19f97a9dc3858fd9c2d30010ae466e5092ba` |
| `stage/a0001/a0001.prx` | `disc0:/sce_lbn0x680f0_size0x154b8` | `231bd5573c63874ea2bb23dd3f9f9955238b5c4f` |

No secure-save, loader, HLE, interpreter, memory, or host fault occurs. Secure
save creation and reload are not yet covered.

## MGA2-F-012 - The abstract tutorial floor is original game art

**Status:** Confirmed

The opening tutorial's bright yellow, white, and purple floor initially
appeared inconsistent with the otherwise industrial texture set. An
independent PSP gameplay capture at `2:30-2:40` shows the same abstract atlas,
black side geometry, purple outlines, camera angle, and character placement:

`https://www.youtube.com/watch?v=vt0S_DG7c9U`

A targeted runtime trace also rules out stale VRAM or a failed texture upload.
Immediately before the first tutorial draw, the game copies the complete
`0x40000`-byte indexed source at `0x092928e0` into texture address
`0x040cc000`; its CLUT follows at `0x092d28e0`. The first transformed draws
then intentionally select that 512x512 swizzled format-5 texture. The source
comes from the tutorial resource path
`disc0:/sce_lbn0x66240_size0xac191`, not a retained title framebuffer.

Two independently traced presentation-14000 runs produced the same
software-framebuffer SHA-256:
`32d2126ef5adab31c3eff7c853eccc97b88cad72f0cd1c918f9835eddf422b41`.
No renderer workaround or title-specific suppression is warranted.

## MGA2-F-013 - Hardware renderers and xBRZ reach Arena gameplay

**Status:** Confirmed

The default clang-cl preset now compiles D3D12, Vulkan, and software into one
executable. Its launcher exposes and persists all four renderer choices
(including Automatic), 1x-8x internal resolution, 1x-5x texture scaling, and
balanced versus full-resolution D3D12 shading. A software-only preset retains
the deterministic GDI baseline and hides unavailable hardware choices.

SDL3 3.2.20 is fetched from the official release archive with pinned SHA-256
`33968846724f8b68d58ad0b42274e00e845fb4b35c0ac88cedbe023a755116d4`
when no local CMake package is available. The Vulkan SDK is discovered from
its standard Windows install root. The hardware build copies the matching
SDL3 3.2.20 DLL beside `mga2.exe`.

Decoded game textures can be scaled from 2x through 5x with the xBRZ
implementation used by PPSSPP v1.20.4. D3D12 and Vulkan share one C ABI around
the scaler. Framebuffer and render-target textures are deliberately excluded;
they retain each backend's normal ownership and resolution. Scaling is opt-in
because texture-cache resources and temporary buffers grow quadratically.

The following strict runtime checks completed without an HLE trap, renderer
fault, device loss, or host crash:

| Build / renderer | Settings | Route | Result |
|---|---|---|---|
| Combined / D3D12 | 8x internal (3840x2176), 2x xBRZ, full-rate 1x1 shading | Authentic late-game save to Arena Easy | Clean exit at presentation 45000 |
| Combined / Vulkan | Native GE target, 2x xBRZ | Same save and Arena input script | Clean exit at presentation 45000 |
| Combined / Vulkan | 4x internal, 2x xBRZ | Dead Cell and Arena visual checkpoints | Clean exit at presentation 38001 with Khronos validation |
| Combined / Vulkan | 8x internal, 2x xBRZ | Boot/front-end smoke | Clean exit at presentation 120 with Khronos validation |
| Combined / D3D12 | 2x internal, 5x xBRZ | Boot/front-end smoke | Clean exit at presentation 120 |
| Combined / Vulkan | Native GE target, 5x xBRZ | Boot/front-end smoke | Clean exit at presentation 120 |
| Software-only / GDI | Native PSP resolution | Boot/front-end smoke | Clean exit at presentation 120 |

The first D3D12 Arena attempt exposed a pre-existing fixed capture ceiling:
one dense frame requested 240,003 decoded vertices against a 240,000-vertex
limit. The renderer correctly refused a partial upload. Capture storage now
grows within explicit 4,194,304-vertex and 262,144-batch safety bounds and can
spill into the existing fenced upload slabs. A regression test captures the
exact 240,003-vertex case, and the identical 8x Arena rerun reaches
presentation 45000.

F11 was also exercised on both SDL3 backends. Each window expanded from
960x544 to the 3440x1440 desktop swapchain, continued rendering, restored to
960x544, and exited cleanly.

D3D12 is the high-resolution GE path: scaled color/depth targets, feedback,
copies, and presentation all follow the 1x-8x setting. Vulkan currently
presents to an arbitrary high-resolution swapchain and supports xBRZ texture
uploads, but its offscreen GE color/depth target remains native 512x272.

## MGA2-F-014 - D3D12 fallback textures synchronize GPU-newer framebuffers

**Status:** Confirmed

The tutorial scene alternates two 512-stride 5551 framebuffers at
`0x04000000` and `0x04044000`. Each rendered frame includes 240 sprite draws
that reinterpret the active 16-bit framebuffer as a 512x512 indexed texture.
That format mismatch correctly rejects the direct framebuffer alias, but the
D3D12 fallback texture path previously hashed and decoded the guest-VRAM mirror
without first materializing the newer GPU target. One stale mirror retained a
uniform dark character silhouette, so the artifact appeared and disappeared
as the displayed framebuffer changed.

A deterministic adjacent capture isolated the switch between presentations
28002 and 28003. Forced framebuffer-safe readback removed the silhouette. The
shared runtime now performs the normal watched VRAM read before hashing or
decoding a fallback texture, preserving direct aliases while synchronizing only
overlapping GPU-newer targets.

Without diagnostic safe mode, all 11 fixed captures from presentations
27996-28006 are byte-for-byte identical to the safe-readback control. The
targeted path required 2,245 readbacks over the replay instead of the control's
55,997. Graphics configuration, texture-scaler, and D3D12 vertex regression
tests also pass. The fixed D3D12 build also reaches presentation 45000 through
the authentic late-game Arena route without a renderer fault or host error.
The GPU-resident 16-bit feedback path in MGA2-F-016 now handles this scene
without entering the synchronized fallback; the fallback remains the explicit
correctness route for incompatible layouts.

## MGA2-F-015 - D3D12 direct stencil writes preserve character depth

**Status:** Confirmed

Arena cutscene character models showed moving triangular dark patches under
D3D12 while the software renderer produced the correct surfaces from the same
GE stream. At native pixel `(234,104)`, draw 12680 writes the visible front
surface at depth approximately 9202. Draw 12694 later submits a dark interior
surface at depth approximately 8192, which correctly fails the PSP `>=` depth
test in software but appeared in the D3D12 result.

The affected 5551 batches enabled stencil with an always-pass test, KEEP on
stencil and depth failure, and INCREMENT on depth pass. That state forced the
destination-snapshot shader path, whose fixed-function PSO used depth ALWAYS;
the path did not preserve the expected cross-draw depth ownership for these
surfaces. In one-bit 5551 alpha, the successful increment is
destination-independent and always writes 255.

The D3D12 runtime now admits safe destination-independent stencil states to its
direct path. Fixed-function D16 performs the PSP depth test and write, while the
direct pixel shader emits the known stencil value through alpha. Compatibility
requires an always-pass stencil test, a no-op depth-fail operation, an
depth-pass operation that is either a no-op or an unmasked,
destination-independent write, and blend state that does not consume the
replaced source alpha. Masked,
destination-dependent, and otherwise unsupported states remain on the exact
snapshot path.

Normal 4x D3D12 captures at presentations 27960, 27980, 28000, 28020, and
28040 keep the animated model surfaces intact without diagnostic overrides.
The final presentation-28000 capture has SHA-256
`d4f4a1b46dfd80b2d8bc1f33a605635e628e789b7dde238b741953a8c5463317`.
Its full-frame Lanczos-downsampled mean absolute error against the native
software reference is 2.6196, down from 4.4944 for the corrupted D3D12 frame.
Focused D3D12 pipeline tests cover the accepted 5551 increment state plus
depth-fail mutations, masked writes, destination-dependent operations, and
source-alpha blending that must remain manual.

On the same 60-flip late-Arena sample used during diagnosis, throughput is
31.85 FPS versus 31.53 FPS before the fix, while average GPU time falls from
11.19 ms to 7.87 ms. This is a correctness fix with a modest workload
reduction, not a remedy for the remaining guest GE CPU bottleneck.

## MGA2-F-016 - GPU-resident CLUT16 feedback restores tutorial speed

**Status:** Confirmed

The presentation-31,000 tutorial dialog stress case ran at 15.33 displayed FPS
on a Ryzen 7 9800X3D and GeForce RTX 5070 with the required D3D12 4x internal,
2x xBRZ, full-rate windowed profile. Slow frames spent approximately 109-122 ms
in frontend work, while backend CPU time averaged 2.25 ms and GPU work remained
within budget. Disabling xBRZ or reducing internal resolution to 1x did not
remove the stall.

The scene reinterprets alternating 512-stride 5551 render targets as 512x512
CLUT16 textures. D3D12 previously supported GPU feedback only for
8888-to-CLUT32, so these views repeatedly forced synchronous GPU readback,
content hashing, CPU palette decode, texture-cache allocation, upload, and
accidental xBRZ treatment. The fallback decoder had already synchronized the
whole texture range, but then issued a watched VRAM read for every CLUT16
texel. If the other framebuffer remained GPU-newer, each of those reads scanned
the framebuffer cache.

The shared renderer now:

- synchronizes each fallback texture level once and decodes from its bounded
  host span;
- accepts compatible unswizzled 565, 5551, and 4444 render targets as CLUT16
  feedback sources;
- carries the native source format in canonical texture/shader state;
- center-samples the scaled target, repacks the sampled color to the native
  16-bit PSP value, and performs the existing CLUT shift/mask/start lookup; and
- keeps framebuffer-derived textures out of the ordinary xBRZ texture cache.

Incompatible stride, bounds, format, swizzle, and active-mipmap layouts retain
the synchronized CPU fallback. `SR_D3D12_DISABLE_FEEDBACK_ALIASES=1` exposes
that route for differential validation.

The same 120-flip window now records:

| Metric | Before | After |
|---|---:|---:|
| Displayed FPS | 15.33 | 60.44 |
| Average frame interval | 65.24 ms | 16.54 ms |
| p95 / p99 | 116.74 / 122.31 ms | 16.76 / 17.09 ms |
| Maximum frame interval | 123.90 ms | 17.42 ms |
| Average frontend time | 63.03 ms | 15.49 ms |
| Average backend CPU time | 2.25 ms | 1.05 ms |
| Maximum GPU time | 8.57 ms | 12.28 ms |

The complete replay's framebuffer statistics changed from 2,689 readbacks,
zero aliases, and zero feedback snapshots to 2 readbacks, 654,720 aliases, and
493,587 ordered feedback snapshots. A repeated 1x-xBRZ fallback capture was
byte-identical across 49 emitted displayed frames. The GPU-feedback comparison
differed at 2,607 of 6,397,440 logical pixels (0.04075%, mean absolute channel
error 0.0583), confined to sparse character-edge samples; the dialog, model
fill, and silhouette remain visually aligned. The optimized route preserves
native game cadence and does not lower any requested quality setting.

### Renderer reference

This workload is unusually sensitive because the title does not treat the
render targets as ordinary sampled color textures. It alternates the
512-stride 5551 buffers at `0x04000000` and `0x04044000`, then submits 240
sprite draws per rendered frame that view the active buffer as a 512x512
CLUT16 index surface. Applying xBRZ to that view is both unnecessary and
incorrect: its source is already a scaled GPU render target, not a decoded
guest texture.

The D3D12 feedback compatibility matrix is intentionally narrow:

| Native render-target format | Indexed texture view | GPU feedback |
|---|---|---|
| 565, 5551, or 4444 | CLUT16 | Accepted |
| 8888 | CLUT32 | Accepted |
| Any other pairing | Any | Synchronized CPU fallback |

Admission also requires a matching byte stride, compatible base alignment and
bounds, an unswizzled view, and a compatible active mip level. These checks
must remain in place: interpreting only the format pair as sufficient can
alias a different guest-memory layout. Direct same-format framebuffer textures
are a separate path from the indexed feedback cases above.

The native source format is carried without enlarging the texture binding or
shader constant structures. Texture-binding bit 0 marks framebuffer CLUT
feedback, bit 1 retains the ordinary upscaled-texture flag, and bits 2-3 encode
the source PSP pixel format. The shader CLUT word mirrors the format in bits
28-29 while preserving the existing clamp flags in bits 30-31. The pixel
shader center-samples the internal-resolution texel, repacks it to the original
PSP 16-bit value, and only then applies the existing CLUT shift, mask, start,
and palette-format rules. Ordered snapshots are required when a render target
is sampled and subsequently modified in the same GE stream; using the live
target for every draw would let later writes change earlier feedback reads.

The correctness fallback still begins with one watched `sr_prepare_read()` for
the complete texture level. Decoding then uses a bounded host pointer for
direct-color, CLUT, swizzled, mipmapped, and DXT data. It does not globally
disable VRAM read watching. Reintroducing `MEM_R8`, `MEM_R16`, or `MEM_R32`
inside the per-texel loop would restore the pathological behavior: each of the
262,144 CLUT16 texels could rescan the framebuffer cache while another target
was GPU-newer.

### Profiling and validation notes

For this title, a large frontend frame time that is insensitive to internal
resolution and xBRZ is a strong indicator of guest-memory synchronization or
CPU texture decode rather than shader load. The optimized run deliberately
moves work back to the GPU, so its maximum GPU time rising from 8.57 ms to
12.28 ms is expected and remains within one 59.94 Hz period. Alias, feedback
snapshot, and readback counters are cumulative over the complete replay, not
only the measured window. The high alias and snapshot totals are expected from
the repeated 240-draw feedback workload and do not indicate a resource leak.

The reproducible gate is:

```powershell
python tools\mga2\benchmark_tutorial.py
```

It validates the executable's D3D12 4x/2x/full-rate profile, fast-forwards
`new_game_runtime.pad` to presentation 30,900, includes the CIRCLE pulse at
31,000, exits at 31,400, and summarizes 120 samples. Default acceptance is at
least 59 displayed FPS, p95 no greater than 18 ms, no frame above 33.4 ms,
maximum GPU time no greater than 16.68 ms, no more than four cumulative
readbacks, and nonzero alias and ordered-snapshot counts. Displayed FPS
measures host presentations, not unique game-state updates; the correct target
is full-speed 59.94 Hz emulation while leaving the title's native update
cadence unchanged.

GPU captures are queued and consumed on a later host presentation. In the
bounded differential runs, a 50-request manifest emitted 49 files because the
last queued request was not flushed before clean exit. Consecutive requested
PSP presentation numbers can also select guest-VRAM snapshots while a GPU
capture remains pending. Future byte comparisons should therefore use requests
spaced by observed host-present cadence and compare aligned emitted sequences,
not assume that every requested identifier names an immediately captured GPU
frame.

The small feedback-versus-fallback edge delta remained unchanged when using
legacy/conservative snapshots, matching the CPU CLUT expansion formula, and
running at native internal resolution. The expansion experiment was reverted.
No sampling, palette, or snapshot defect was isolated; asynchronous displayed
frame ordering in the capture path remains a possible explanation. Treat
silhouette attachment, stable sequence behavior, and the quantitative sparse
delta as the validation criteria rather than requiring byte identity between
the fast and queue-stalling paths.

## MGA2-F-017 - Save-based visuals pass while Arena remains below 60 FPS

**Status:** Confirmed

The two isolated Acid 2 slot `003` memory-stick fixtures were retested with the
current D3D12 4x internal-resolution, 2x xBRZ, full-rate profile on the same
Ryzen 7 9800X3D and GeForce RTX 5070. The completed-game fixture drives the
Arena replay through the Vamp/Dead Cell introduction and into card gameplay.
The post-tutorial fixture drives the Stage 01 aircraft briefing.

Each performance sample contains 120 actual host display flips and includes a
known replay presentation:

| Route | Sample includes | Displayed FPS | Average | p95 | Maximum | Frontend average | Backend average | GPU average / maximum |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Vamp/Dead Cell introduction | 28,000 | 48.45 | 20.64 ms | 38.19 ms | 63.83 ms | 19.76 ms | 0.89 ms | 5.57 / 11.62 ms |
| Arena card gameplay | 38,000 | 53.48 | 18.70 ms | 32.54 ms | 65.48 ms | 17.08 ms | 1.63 ms | 11.97 / 26.46 ms |
| Stage 01 aircraft briefing | 80,000 | 59.79 | 16.73 ms | 17.07 ms | 52.52 ms | 16.35 ms | 0.37 ms | 0.40 / 0.82 ms |

Stage 01 has one 52.52 ms frontend spike at presentation 79,905 immediately
after the fast-forward transition; the other 119 samples are at or below
17.47 ms. Its sustained cadence therefore passes, although the isolated spike
still fails the strict 33.4 ms maximum-frame gate.

The Arena results are not a recurrence of the framebuffer-readback defect.
Both Arena runs perform only two cumulative readbacks. The Dead Cell replay
uses 172,800 framebuffer aliases and 130,320 ordered feedback snapshots; the
longer Arena gameplay replay uses 474,000 aliases and 357,475 snapshots. The
feedback route is active and no texture fallback occurs.

Frame timing alternates between expensive new game frames and short repeated
presentations. In the Dead Cell window, 61 of 120 samples exceed 33.4 ms and
the expensive frames are frontend-bound while GPU work remains below budget.
Disabling vblank pacing raises throughput only to 50.57 FPS, with an 18.94 ms
frontend average and 11.75 ms maximum GPU time. This isolates a remaining
guest/GE frontend throughput limit rather than presentation pacing, xBRZ,
framebuffer readback, or GPU saturation.

Arena gameplay has a different mix. Its paced window includes 58 GPU samples
above 16.68 ms, while the unpaced run averages 73.55 FPS but retains 37.70 ms
p95 and 26.32 ms maximum GPU work. The route has average throughput headroom
but still contains both CPU and 4x full-rate GPU spikes. The fixed-quality
60-FPS target is therefore not yet met for either Arena phase.

Visual validation passes. A 50-frame GPU-backed Arena manifest spans
presentations 27,920-45,100, including 16 closely spaced Vamp animation frames
from 27,920 through 28,040. The model remains intact throughout: depth
ownership is stable, the former moving triangular dark surfaces do not return,
and the cartoon silhouette stays attached. The current presentation-28,000
capture has a mean absolute channel error of 1.5426 against the deterministic
480x272 software reference. A separate internal-resolution capture at
1920x1088 confirms the same surface and silhouette behavior before
downsampling.

The Stage 01 manifest emits 49 of 50 requested frames because the final
sentinel remains queued at bounded exit, matching the capture-harness behavior
documented in MGA2-F-016. All substantive requests are present. The cabin,
character models, portraits, text, and halftone dialogue panels remain stable
through the briefing. Presentations 80,000, 100,000, and 120,000 have mean
absolute channel errors of 3.2734, 3.4929, and 3.5264 against the software
reference. At 130,000 the current replay has advanced to the next dialogue
state, so that frame is not a valid pixel differential; it shows no rendering
fault.

This save-based pass expands the visual confidence of the CLUT16 and stencil
changes but also narrows the remaining performance work. The tutorial
feedback/readback bottleneck is fixed; the Dead Cell cutscene now needs
guest/GE frontend profiling, and Arena gameplay additionally needs 4x
full-rate GPU spike analysis.

## MGA2-F-018 - Arena bottlenecks cross the guest, GE, and D3D12 boundaries

**Status:** Confirmed, optimization in progress

The dedicated Arena benchmark samples 120 actual host flips around
presentations 28,000 and 38,000 after a 120-guest-presentation warm-up. Its
exclusive, fiber-aware profiler separates generated native guest execution,
interpreter fallback, HLE, scheduler, GE command processing, vertex work,
framebuffer synchronization, backend stages, and delayed D3D12 GPU queries.
This ruled out interpreter fallback as the primary cause and exposed different
limits in the two Arena phases.

The initial Dead Cell profile reached 50.86 FPS with 35.17 ms p95 and a
59.60 ms maximum. Expensive frames issued about 590 spline draws, and spline
tessellation alone reached 31.6 ms. The evaluator redundantly recomputed each
vertical patch-column intermediate for every generated vertex. Reusing that
separable intermediate per V row and U segment, retaining scratch storage, and
generating normals only when lighting or texture state consumes them reduced
the profiled window to 17.67 ms p95 at 59.51 FPS. Vertex work then averaged
5.75 ms and peaked at 12.48 ms; patch evaluation and draw work peaked at
6.03 ms and 3.06 ms. D3D12 vertex hashes remained identical, including
`cb55d899048a60c2` at backend presentation 12,480. That diagnostic enabled
`SR_GEDUMP=1` and therefore performed 118 readbacks, so a clean run is still
required before the strict acceptance gate can be marked passed.

Arena gameplay contains no patch workload. An expensive frame submits 39,972
transformed indices across 801 draws. An index-generation cache reduces those
to 23,132 unique transforms, while batched triangle capture removes repeated
backend reserve/capture calls. The current profile still reaches approximately
5.2 ms in decode/transform, 13.0 ms in primitive assembly, 14.2 ms in generated
native execution, and 4.0 ms in framebuffer synchronization. These maxima can
overlap differently across paced frames, but together explain why the CPU side
still misses one 59.94 Hz period.

Ordered framebuffer feedback was a separate GPU cost. The previous path copied
the entire 2048x2048 physical snapshot for every refresh even when a draw
sampled only a small PSP-space rectangle. The current path takes one full copy
when the target changes, tracks subsequent dirty draw regions, and refreshes
the bounding union of the requested source and accumulated dirt. On the
expensive gameplay frame it preserves the original 181 refreshes and 59 safe
reuses while reducing copied physical pixels from 759,169,024 to 16,030,000,
a 97.9% reduction. Maximum GPU time improved from 24.47 ms to 21.22 ms in the
paired `/O1` profile, but remains above the 16.68 ms gate.

A release `/O2` generated-code experiment required one full rebuild of all 361
generated translation units. The first paced gameplay run improved aggregate
throughput from 34.99 to 46.83 displayed FPS, but its 34.16 ms p95, 34.76 ms
maximum, and 22.90 ms maximum GPU time still failed. The changed host/guest
frame mix makes aggregate FPS insufficient by itself; matched workload
counters, percentiles, and aligned GPU queries remain the optimization
criteria. Runtime-only changes continue to use incremental targeted builds so
the generated corpus is not rebuilt unnecessarily.

## MGA2-F-019 - Vulkan required ordered destination fragment semantics

**Status:** Fixed and visually validated

The Vulkan route previously reached Arena presentation 45,000 without a
device loss, but route completion was a false correctness signal. At
presentation 28,000 the Dead Cell cinematic contained only the dark clear
color, while presentation 38,000 retained card UI but omitted the player,
stage, and map-preview rendering. The presentation-28,000 capture had a
whole-frame mean absolute channel error of 21.2253 against software even
though approximately 3.76 million triangles had reached the backend.

Culling, depth testing, the min/max depth range, and alpha testing were
independently disabled during the bisect without changing the black frame.
The divergence was instead in fragment ownership: the backend approximated or
ignored destination-alpha stencil, destination-dependent blend factors,
logic operations, native bit write masks, dithering, and framebuffer
feedback. Forcing whole-channel color writes changed the failure but could not
preserve the PSP ordering, confirming that this was not missing geometry.

The fixed Vulkan path now classifies each state before pipeline selection.
Provably representable states retain fixed-function blending and depth.
Everything else snapshots RGBA8 color and D16 depth, then evaluates the PSP
fragment order in GLSL: texture combine, alpha/color tests, stencil
fail/depth-fail/pass, depth testing, blending, dithering, logic operations,
native framebuffer packing, bit masks, and depth preservation. A packed
112-byte push-constant ABI stays within Vulkan's portable 128-byte guarantee.
Destination-dependent batches merge only within one GE draw identity.

Framebuffer color resources now retain a 512x512 sampling envelope while the
writable and presented region remains 512x272. Depth address and stride are
part of attachment ownership, overlapping GPU-newer aliases are materialized
before decode, and compatible sibling/self feedback remains GPU-resident.

The deterministic visual lane in `tools/mga2/validate_vulkan.py` captures
presentations 28,000 and 38,000 and checks whole frames plus character,
stage/player, map-preview, and card-UI regions. Against the software oracle:

| Renderer/profile | Presentation 28000 MAE | Presentation 38000 MAE |
|---|---:|---:|
| Vulkan, 1x textures | 0.0379 | 0.1068 |
| Vulkan, 2x xBRZ | 1.0100 | 1.3075 |
| D3D12, native internal resolution / 2x xBRZ | 1.2704 | 2.6574 |

At 2x the Vulkan map-preview region is byte-identical to software. The
visible main menu at presentation 8,000 also remains intact: its menu-panel
region measures MAE 0.9269 and RMSE 5.2073 against software with validation
enabled.

The initial Vulkan fix still ignored the shared `internal_resolution` setting,
so a nominal 4x Vulkan profile rasterized its GE targets at native 512x272
while D3D12 rasterized at 2048x1088. That produced visibly aliased model and
geometry edges despite matching launcher settings. Vulkan now scales color,
depth, destination and feedback snapshots, framebuffer-texture coordinates,
scissors, block transfers, guest uploads/readbacks, and the visible
presentation region together. A 4x route reaches both visual checkpoints and
an 8x smoke reaches presentation 120 with validation enabled and no
diagnostics. The native pixel gate explicitly sets `SR_VK_SCALE=1`.

The
Khronos validation pass also exposed a render-finished semaphore reused while
presentation still owned it and thousands of intentionally leaked shutdown
objects. Per-swapchain-image semaphores and complete backend teardown removed
both errors. Final 1x and 2x scene runs use the same pixel gates with
`SR_VK_VALIDATION=1`; successful execution without validation diagnostics is
part of the acceptance result.

## MGA2-F-020 - Character outline pixelation

**Status:** Opt-in launcher options implemented; sampled-scene validation

On D3D12, SMAA is an existing launcher option and operates on the final
internal-resolution image. A comparison at 4x internal resolution, native
textures, and full-rate shading confirmed that SMAA runs, but it does not
remove the large steps in the character outline. Texture scaling does not
apply to framebuffer feedback.

The Arena gameplay capture at presentation 38,000 exposes the effect in the
GE stream. The game draws 240 sprites using the active 512-stride 5551
framebuffer as a 512x512 CLUT16 texture, with source and destination shifted
by one PSP pixel in each diagonal direction. The repeated draws use an alpha
test and a dark vertex color. This is the same indexed-framebuffer feedback
class described in MGA2-F-016, not an ordinary texture.

The default **Original** mode retains the previous native-texel feedback.
**Sharper** samples detected outline feedback at physical render-target
resolution on D3D12 and Vulkan; at 1x it preserves the original sampling.
**Off** skips detected sprites on all three renderers. The title-specific
detector requires the observed same-target CLUT16/5551 layout, alpha and
stencil tests, modulate state, a dark vertex color, and a one-pixel diagonal
offset. It rejects active mip filtering, blending, logic operations, and
native RGB masks. Its cached feedback is limited to a CLUT index derived
solely from the 5551 alpha bit with KEEP stencil operations. Other states use
the normal renderer, rather than broadly suppressing indexed feedback.

At 4x, the opening tutorial's purple outline and Arena's dark outline both
responded to Sharper and Off. In one tutorial capture, Sharper changed 3,686
pixels and Off changed 18,221 relative to Original; partially filled 4x4
blocks in the character region increased from 888 to 1,704 with Sharper.
D3D12 and Vulkan produced identical tutorial captures for both modes.
Sampled Arena captures closely matched across backends, and native-resolution
Original and Sharper captures were identical. Vulkan validation reported no
warnings or errors on the tested paths. A software-renderer Arena capture also
confirmed that Off changes the outline.

In the sampled tutorial, Vulkan's Original mode already differed visibly from
D3D12's Original mode. A native capture from the previous installed executable
matched the new Vulkan Original capture byte-for-byte; this existing backend
difference is not changed by the outline options.

Vulkan's recognized, depth-disabled outline state reuses the alpha-only
feedback snapshot for its stencil check and writes RGB directly. This avoids
copying the full scaled destination for every outline sprite. Other states
retain the destination-aware path. In a short paced Arena cutscene at 4x,
Vulkan Sharper held about 60 host flips/s; the 95th-percentile frame time
improved from 29.0 ms before this optimization to 17.8 ms afterward. A short
8x sample measured 59.9 host flips/s and a 20.4 ms 95th percentile. Both
samples reported zero audio underruns, although the 8x sample recorded one
padding transition and audio resynchronization during the run. These are
short measurements on one machine, not a full-game performance or audio
guarantee; high resolution can still cause slowdown.

These options change rendering semantics above 1x and are deliberately
limited to observed outline states, not all framebuffer feedback. The
tutorial and Arena captures do not establish coverage of every scene or
effect. The opt-in tests in `tools/mga2/tests/test_outline_rendering.py`
exercise recorded scenes when an isolated Arena save is supplied, and
`test_outline_ui.py` can check the launcher on an interactive Windows desktop.

## MGA2-F-021 - Card-illustration replacement feasibility

**Status:** Implemented and validated in selected Arena card draws

The supported USA disc stores card illustrations in the compressed
`stage/init/_zar` resource, inside `resident.qar`. The following texture
packs contain 344 entries in total:

| Pack | Entries |
|---|---:|
| `cd_illustac.txp` | 27 |
| `cd_illustch.txp` | 122 |
| `cd_illustit.txp` | 44 |
| `cd_illustsp.txp` | 74 |
| `cd_illustwp.txp` | 77 |

These are not PNG files. The sampled packs contain compressed, swizzled,
paletted images; most illustration entries are 112x72 pixels. The count also
includes masks and other entries, so it is not a card count. Decoding the
entries produced 325 distinct RGBA images: 16 groups contain duplicate
images. Some entries have identical indexed pixels and palettes despite
distinct resource metadata, so a replacement keyed only by texture contents
cannot distinguish every resource.

In an isolated software-renderer Arena replay using
`tools\mga2\arena_runtime.pad`, a temporary texture diagnostic captured the
Survival Kit illustration. Its 112x72 RGB pixels matched entry 24 of
`cd_illustit.txp` byte-for-byte; the entry's texture metadata identifier is
`0x00692a43`. The live draw used a 128x128 logical texture with a 112-pixel
buffer width, swizzled 8-bit indices, and a palette. The presentation-38000
frame matched the uninstrumented replay byte-for-byte, with SHA-256
`8a43f66be7f0896b27114ba9545d10b000aa1c63cfdce490cf668e7e2a230b85`.
The live palette pointer led back to the relocated TXP and its metadata. The
loader uses that identity together with the original indexed pixels, palette,
and texture geometry, allowing differently identified duplicate images to be
replaced independently.

The exporter now verifies the user's ISO and creates a catalog and PNG
templates under `mods\cards`. A PNG copied from `templates` into that folder
replaces the corresponding illustration after a restart. Integer scales from
1x to 8x are accepted. Software uses a native-resolution downsample; D3D12
and Vulkan upload the higher-resolution artwork while retaining the PSP
logical dimensions, UVs, and original texture padding. See the
[card mod instructions](MODS.md#card-illustration-mods).

An unmodded software replay using the new driver reproduced the
presentation-38000 SHA-256 above. With a synthetic 4x Survival Kit replacement,
9,751 pixels changed, all within the original large 112x72 and small 56x36
artwork regions. In a separate accelerated Arena replay, a synthetic 4x
Bandage replacement (`cd_illustit.txp` entry 11, ID `0x00922a43`) was applied
on both D3D12 and Vulkan. At 4x internal resolution, the changed pixels were
confined to the corresponding 448x288 and 224x144 artwork regions; each
renderer retained alternating two-pixel stripes, demonstrating detail finer
than a four-pixel PSP texel. The D3D12 run enabled background-decode
verification, and Vulkan validation reported no errors or warnings.

Focused exporter and native-loader tests cover malformed input, resource
identity, 4-bit and 8-bit textures, transparency, scaling, and non-square
mips. The opt-in recorded regression in
[`test_card_rendering.py`](../tools/mga2/tests/test_card_rendering.py)
compares unmodded and modded hardware captures when
`MGA2_CARD_RENDER_MEMSTICK` points to an Arena save; optional executable, ISO,
renderer, and Vulkan-validation overrides are defined in the test.

These observations do not establish coverage of every card, scene, or
resource-loading path. The exported entries include masks and other
non-illustration resources, and filenames are resource identifiers rather
than friendly card names. Portraits, other UI artwork, and vector replacements
remain separate follow-up work. No ISO-derived artwork is distributed.

## The camera, roofs and the PS2 link

The camera in play is the object with update function `0x088134c0` in the list
at `0x08a79560`; its heading is 16 bits at `+0xa0`, and the game's stops are
`0x2000` apart. The object at `0x089a5cc8` only copies it for the compass. The
camera has a distance (`+0x1f8`, a number in map units) and a pitch (`+0x1fc`,
16 bits for a whole turn) of its own for a map. The same pair is at `+0x200` for the
nearer view while the cards are up (7000 and `0x12c0`), and at `+0x228` for looking
around (30000 and `0x3200`). The first two may be changed at any time: the game reads the
pair in use every frame and goes higher than the pitch where walls are in the way. The
third goes once for a map into the view for looking around (`+0xaa0`), which keeps the
distance at its `+0x38` and the pitch in the low half of `+0x30`. Changing
only the first leaves the picture still while the cards are up; what is shown has to be
measured, for instance by projecting someone's place with the picture's view matrix.

Aiming at someone is shown by another camera (an entry of its own in the scene's list),
without a distance. The scene that is drawn is at `0x08a4e100`: the view in use at `+0x08`,
a copy of where that is at `+0x20` and of what it looks at at `+0x30`, both floats.
`0x0880bc88` makes the matrices from that copy, once a frame. "Use OK?" (state 13) is
shown by the map's own camera, held in place: its flags at
`+0x300` then have `0x20` without `0x02`. With both, as in "NO AREA", the distance counts.

What each button does during a move is at `+0x21c` in the turn (left, right, up,
down: 0 step, 1 face, 2 lean, 3 leave the wall, 7 and 8 ladder) and `+0x220`
(Circle, Cross, Triangle, Square: 9 finish, 10 back, 11 turn on the spot, 12 crawl, 13
stand, 14 hit, 15 knock), with `0x40` added while it cannot be used. Triangle turns
on the spot, where every direction faces and Circle hits, if someone stands that way. A step goes on
while its direction is held; leaning, facing and ladders need a new press. The
square at `+0x1e8` is already the next one when a step begins. `+0x1dc` points at the
count of moves in use, `+0x1e1` standing or `+0x1e2` crawling.

Everybody on the map is in a list at `+0x44` of the object at `0x08a5be00`, the next at
`+0x40`: side `+0x60`, square `+0xae8` (x, height, z, facing as bytes) and its record
`+0xaec`. Bit 0 of `+0xc` in a square's record: only crawling fits there, as under a cover. The game
lists such a square as in reach only while they crawl. Most walls have no record of a square; the game knows them by where one can lean.

Map squares include roofs. The game does not draw one the character is under,
so squares at or above the lowest one over the character do not hide others
from the pointer.

`MGS3 SUBSISTENCE LINK` puts the title program in state 13, which tries for
good to load an encrypted USB driver (`a864a5f2...`) from the disc. By its own
text it exchanges MGS3 Subsistence photos to view in 3D and keeps them as "3D
Photo Data"; "Load Photo Data" is on that same screen. No code was found there
that writes cards, points or progress.

## The title screen

The title program is loaded at `0x09a0b500`. Its control task has the update
function `0x09a12b78`: state at `+0x48` (2 press start, 6 main menu, 10
difficulty, 13 link), rows left off the end of the menu at `+0x4c`, cursor at
`+0x54` and difficulty cursor at `+0x5c`. The game has no key repeat here
and does not go round at the ends; the cursor is put just past the other end
before the game handles the press, so the game still makes the move.

The display task is `0x09a13f38`, with its layout at `+0x40`: node count at
`+0x54`, nodes at `+0x60`, and in a node its name at `+0x10`, flags at `+0x14` and
drawn colour at `+0x1c`. The link row is the nodes `0x20ed1d` and `0xc8ec3e`.
It is now **QUIT GAME**. Its words are the node `0x650938`, whose `+0x54` leads to
the number of letters and a table of them: place, size and corners in the picture
of the alphabet, all in sixteenths of a pixel. `title_screen.c` writes other
letters into that table, so the row keeps the game's lettering and highlight, and
`link_notice.c` takes the press before the game sees it, since state 13 never
ends. The question and the way out are `quit_game.c`, which the options menu and
Esc at the title use as well. The copyright line is the picture node `0x541e61`; the two added lines follow its
visibility and fade, and are drawn by this project, not put into the artwork.

The address, the credit and whether the link row is shown are the three settings
at the top of `tools/mga2/title_screen.h`.

The count at `0x08a7c52c` goes up with each picture since a button was pressed, and
at 1800 the title starts one of its films. With the films off it is held at 0, so
nothing starts and the music carries on. "Press start" is the nodes `0x6a34f4` and
`0x305fbc`; the calmer flashing shows and hides them itself.

## Thin lines at higher resolutions

The menu's frames are pictures 184 by 24 dots, drawn over 184 by 24 pixels with
smooth filtering. The PSP reads each dot in its middle, so what lies beside the
picture in its texture never shows. With more pixels, the outermost ones are read
nearly at the edge, where filtering mixes in half of the next dot: a line one
pixel high across the row below. `sprite-edges.patch` keeps the reading half a dot
inside for such pictures, one dot to a pixel, when the resolution is above the PSP's.

## Moving pictures in menus

A layout keeps the ones that run in a chain at `+0xa8`: next, name, 1 to repeat,
time, length, speed as a float at `+0x18`. `0x088cf268` starts one that repeats,
from a layout and a name. The arrow at the end of a page of text is `0xbe7797`,
23 steps long; `calm_arrow.c` gives it a lower speed.

## The Solid Eye

Two entries need the folding viewer that came with the PSP game: a row of the
SYSTEM menu in a turn and the theatre between missions. `SOLID_EYE_SHOW` in
`solid_eye.h` brings both back. The turn menu is the task `0x08878e30` with its
lists at `+0x1b4`: a list has its count, cursor `+8` and rows `+0xc`; a row has 16
bytes, with flags at `+4` (4 to choose, 2 greyed and passed over) and a list inside
it at `+0xc`. `0x088a7de0` returns the places the
menu between missions leaves out, a set bit for each: 3 is the theatre. It holds the 47
side-by-side `3D_*` films and nothing else; the cards' own films are in the deck editor.

## The lesson about the deck editor

Block 213 of the intermission's script, run while the first story variable is 12: part 0
sets it to 13 and prepares, part 1 makes a list of what is to happen (what is new, pages,
button presses), and part 2, called from the end of that list, sets it to 14. The loaded
script's table is at `[0x08a7c3c8]` and its blocks at `[0x08a7c3d8]`. While the player is
asked, part 1 is a short wait that calls itself. Skipped, it tells what is new and goes to
its own last line. In a test the save's data after playing and after skipping differed only in
the clocks and the turning model behind the menu.

The red pages ("SOLID OFF!") are one task, `0x089a6da8`, made by `0x089a7244` with a number from 0
to 4. Only the title's script shows one without the mode being on: before the logos, for some
650 pictures. The others belong to the two entries above, or pass by themselves while bit 9 of the
word at `+8` of the object at `0x089eca20` is 0. The script waits for its page, so the page is not
left out: while its task is there, the game runs as fast as it can and no picture is shown. Some of
the others wait for a button, so after 900 pictures a page is shown after all. A save may have the
mode on, so that bit is cleared whenever the game reads its buttons.

## Hiding parts of the HUD

`0x088cdf64` draws a layout. Its layers (count at `+0x48`, 24-byte records at
`+0x4c`) have flags at `+0x16`, and bit 0 hides the layer. The labels beside
characters are the tasks at `0x0886fc8c` and the alert meter is `0x0887b340`;
both have their layout at `+0x40`. The red digits and blocks that fly across
the screen during an alert are the game's own.

## Moving parts of the HUD

A layout keeps its drawing steps as bytes in a list at `+0xa0`. `0x088b72d8`
runs them through the 35 routines at `0x089eccf4`. Every list starts with step
`0x0c` (`0x088b696c`) and ends with `0x21` (`0x088b70ec`). While a part is moved,
these two table entries go through `hud_place.c`, which writes a marker (a GE
NOP with data) before and after the layout. The GE then moves the 2D points in
between, for every renderer. With all parts in their usual place the table is
the game's own.

The cursor for GE commands is at `[0x08a8809c]+8`. The tasks are the status panel
`0x089a38e0`, alert meter `0x0887b340`, dial `0x0886ec84`, side buttons
`0x08879ed4`, labels `0x0886fc8c`, hand `0x08888514` with its card pictures
`0x08881a38`, and turn menu `0x08878e30`. The dial also has three 3D models at
`+0x40`; the routine at `+0x90` of each sets its matrix, and is wrapped too.
What draws the equipment boxes at the top right was not found, so they stay.

## Texture records

A picture is described by four words: the width in 12 bits, its logarithm in 4,
the height and its logarithm likewise; the format in the low byte; the address
of the pixels; and that of the palette. The texture registers only hold the
rounded-up height, and what follows a picture in memory changes between runs,
so texture packs use the record to find the end. Scenery is copied to video
memory before it is drawn, but its record keeps the palette's address. Two runs
of the first mission gave the same 156 names.

Each stage's `_zar` on the disc is a zlib stream of named files, preceded by its
unpacked size. The `.qar` files in it hold the texture packs (`.txp`): the
count at `+8`, the offset of 16-byte records at `+12`, and pixels that are packed
with zlib when the record's flags are 2. There are 370 different packs with 4,091
different pictures. One, 1,024 high, is too large to be replaced. The names worked out
from the disc equal those of the pictures drawn: 440 pictures from play in the
tutorial and stage 04 were the same to the pixel. What is drawn and not on the
disc was text being typed and one glow whose palette fades.

## Films

The 149 films in `PSP_GAME/USRDIR/mpg` are H.264, 480x272, 29.97 pictures a second,
and no picture depends on a later one. The game writes them to `0x04000000`,
`0x04088000` and `0x04110000` in turn, so a replacement is drawn when such a
buffer goes to the graphics card. The game's film is still decoded: its picture
count is the clock, which is why the two cannot drift. A film is known by its
first two 2,048-byte blocks; the first alone is the same in `3D_girl_208` and
`mgs1_pack`. The count is also written past the right edge of the buffer, because
the renderer only uploads memory that changed.

The settings of the pictures (PPS) change during a film. Windows' own MP4 writer
keeps the first and drops the rest, which breaks the pictures, so the originals are
saved by a small writer in `film_mod.c`.

A test film with its number drawn on every picture matched the game's count in
every sample: at 30 and 60 pictures a second exactly, and also at the full speed of
F2. Tried in the game were the opening and one card film shown in its place.

## The deck editor's list

The editor is the task whose update is `0x09a14420` in the intermission stage. It keeps the cards
it shows as `{u16 count[2]; s16 card[2][0x24e]}` at `+0x4c`, one list for each character, copied
from a list kept for every tab when a tab is chosen (`0x09a12064`). Copies in the deck are bytes at
`+0xe26`, for every card, and the checks when adding a card or leaving use only those. Nothing but
the rows, the cursor and the scroll bar reads the list.

So `deck_find.c` shortens or reorders the list after the game has filled it and calls the game's
own three drawing routines. An empty list is fine while a tab is being chosen: the game then does
not open it. Inside the list the cursor must be on a card, so filters that leave none are dropped.

Card types are attributes: `0x42` weapon, `0x40` action, `0x41` item, `0x2b` character, otherwise
movement. `0x62` is the set and `0x91` the copies a deck may hold.

Seen in the game with the 17 cards of an early save, and with all 565 cards given to a test copy:
every filter and order, adding and removing in a filtered list, card details, leaving. Not seen:
two characters with a deck each, and a real keyboard (keys were sent by the test).

## Saving

A save is 0xbe90 bytes: the word at `0x08a9aefc`, 0xa28c bytes of player data and 0x1c00
bytes of story script variables. The game saves its own copies of the last two, at
`[0x089eca24]` and `[0x089eca2c]`. It makes them from the live ones at `[0x089eca20]` and
`[0x089eca28]` at each checkpoint (`0x088a890c`), such as entering the menu between missions
(task `0x09a1603c`). So an autosave written while that menu waits holds the same bytes as a
save made by hand there. In a test, a loaded autosave matched the save made by hand after it.

The save screen is in the same program as that menu. Its texts are pointers at `0x09a264b0`,
0xcc bytes for each language; variable 0x65 numbers the area. The key is at `0x09a2435c`.
Two clocks (0x3c, 0x40) and the turning of the model behind the menu (0x5ee4 to 0x5f03)
always differ, so they do not count as something new to save.

On loading, the game reads the slot's name as a number to remember the last slot used, and
ignores one that is not from 1 to 100. A name with letters is therefore safe.

The game greys SAVE in the SYSTEM menu in the stages of the training, whose names
start with `tu`, and there is no menu between missions until the training is over.
So nothing at all was saved in the first hour. Saving works there: a save made in
the training came back with CONTINUE to the same turn, and play went on. The port
sets that row's flag (`training_save.c`). Other missions are left to the game.

### Cards from the first game

The import screen asks for a save of the first Metal Gear Acid and gives one of its cards
and a hundredth of its points. The port asks whether the player played it, and hands the
screen a save made up in memory (`first_game.c`) with every card and 5400 points. The
game does the rest, so nothing is given that a real save would not give.

The screen is the task `0x09a17914` in the system list. Its list has the index at `+0x614a`,
the row on the screen at `+0x6148` and the top at `+0x614c`, with the number of cards at
`+0x4c`. `+0x614e` is 3 while the list is up and `+0x6152` is not 0 while it asks "Do you
want this card?".

## Skipping scenes

Scenes set story variables, load stages and give cards along the way, so jumping over one
could leave the story broken. Skipping therefore plays the scene for real: no waiting between
pictures, no sound, two pictures a second shown, and Circle pressed while someone is speaking
(task `0x0891e080` in the control list). `mga2_menu_scene` says when to stop: a question, a
menu, a page of the guide, or the player's turn. Another side's turn is not skipped.

## Letters

The game has two fonts with smooth edges, at `0x08a9a500` (cells of 24 by 24 dots) and
`0x08a9a544` (10 by 10), with four shades to a dot. `0x088a2d00` draws a text with them into
a picture of 16 shades, at twice the PSP's resolution. In front of each picture stands a
description: its row length and size, the address of its first dot and the font. A picture is
known by that, so no list of texts is needed. A text wider than 512 dots is two pictures: the
first 512 dots, and the rest at the address at `+0x250` of the description.

**Smoother letters** enlarges such a picture two to four times and makes its edges narrower:
a small blur, then a steeper step around the middle shade. Only the picture gets more dots. It
is laid on the same place, so every letter keeps its position and size and no text can
outgrow its box. The game's light letters have a grey edge: their three part shades
are darker, not only thinner. **Edges of letters: Dark** draws the letter in its full colour
to the middle of the edge and puts a thin black line outside it. Below three times the PSP's resolution it would change nothing, because the
screen shows no more than the game's own dots. The pixel letters of menus and titles are part
of the screens' artwork and stay as they are.

A text picture has the size of a texture, and only `+0x08` by `+0x0c` of it is text. The rest
is whatever was in memory (a box of 672 by 112 is in textures of 512 and 256 by 128), so it is
left out before enlarging. Its blur and dark edge would reach the last row that shows.

**Small cards.** Use, Move, Equip, Trap, Linkage and Supplement in the corner of a small card, and
its cost, are not text but pictures in `lay_card_prm3d.txp`: 68 to 85 and, for the numbers, 38.
Their letters are five dots high, and enlarging them as a texture ran them together ("Use" looked
like "Usc"). The large card's pictures of the same words are in the same pack (39 to 56, and 19), at
nearly twice the size; the numbers are exactly twice as large. A pack in memory is a table of
16 bytes for each picture, in the order of the disc, so the large one is found from the small one's
place and checked by its hash. `card_words.c` draws the small word from it at the resolution in
use, with the black line around it. It belongs to **Letters: Smoother**, needs a picture sharpness
of 3 or more and leaves the software renderer alone. A picture in a texture pack comes first.

## Typing

The only text the game asks for is the Password: its title program fills in a request for the
PSP's keyboard and waits (`0x09a0c434`), for up to 12 capital letters. One of the 27 it
knows has a digit, so digits can be typed too. The answer is compared
with a list that its script hands over. The nickname is only read by the wireless lobby.

`text_entry.c` draws a keyboard while the game keeps running and asking. The window code puts
what is typed into a small queue (`sr_input_typed`), in the player's own layout: SDL's key
names for Direct3D 12 and Vulkan, Windows characters for the software renderer. While text is
typed no key is a button, and Esc, F10 and F11 do nothing else. SDL is not asked for text
input, since that opens the system's keyboard on some machines. The card search reads the same
queue.

## The words about a Memory Stick

Every text goes through `0x088a2d00`, so the port looks at it there (`save_words.c`) and hands
over other words. The disc's text is never changed. Only English is replaced; each has the
lines and width of its original:

| Where the game says | Now |
|---|---|
| that it is checking the stick, at the start | It saves automatically; do not close it while the icon shows. With the autosave off: Checking your save data |
| that the stick is not inserted correctly, with the space it needs | The save folder cannot be used, and the same space |
| that the stick lacks space, with the space it needs | Not enough space for save data, and the same space |
| whether to delete data on the stick to make space | Delete some of your save data to make space? |
| to insert a stick with a save of the first game | Did you play the first "Metal Gear Acid"? Then take one of its cards with you, and some PTS to spend. |

The pictures of a Memory Stick above the messages are left out by their hashes
(`card_mods.cpp`), unless a texture pack has one for them.

`wrap_functions.py` puts the port's function in front of the game's in a copy of the generated
code.

## Native code for the stages

The disc has 76 stage folders with 71 different programs, all linked for
`0x09a0b500`. They hold about 55,000 functions, but only some 5,500 different ones:
each stage has its own copy of the same library code at other addresses. Written
out in full they are a gigabyte of C. `share_code.py` keeps one copy of each and
passes the constants that differ in a table, which leaves 104 MB. It turns every
use back into the generated text and stops if that is not identical. The check of
the code in memory before each function is unchanged in what it accepts, and is
now one loop over a table (`stage_code.c`). `mga2.exe` grew from 140 MB to 187 MB;
generating takes about 3 minutes and compiling the stages about half a minute.

62 programs are included. Left out are the leftovers `try0000`, `try0001`,
`try0100`, `try0200`, `arena_test`, `st_debug` and `pic_story_e3`; `link00`, which
needs a PlayStation 2; and `lobby`, for wireless play. They run in the
interpreter if they are ever loaded.

To compare, a test copy began a new game with each stage in place of the
tutorial and pressed the same buttons with and without that stage's native code
(`SR_DISABLE_NATIVE_MODULES`). For each of 56 stages, 14
pictures and the whole of the game's memory at the same 14 moments were identical.
`init`, `title` and `resource` run at every start and were compared before. Three
stages could not be compared this way: `a0001`, `a0001b` and `st0801` read through
an empty pointer when begun like this, where the interpreter stops on purpose and
compiled code, like the PSP, reads on.
Two settings were needed. `SR_RTC_FIXED_TICK` fixes the clock.
`SR_TIMESLICE` makes the time slice so long that it never runs out: interpreted
code does not count towards it, so threads would otherwise change places at other
moments. This covers the opening minute or so of each stage, not whole missions.

## Music

The 93 files in `PSP_GAME/USRDIR/a3p` are RIFF ATRAC3plus, 44.1 kHz stereo at
376 bytes a frame, most with a `smpl` loop. Six are silent placeholders. As in
the PSP's library, `0x170` samples of codec delay follow the encoder's own.

## Arena speed on 24 December 2026

At 4x resolution, 4x textures, SMAA and D3D12 in real time without sound, the
Easy match measured 59.94 displayed and 30 new pictures a second while waiting
for a card (about 8,000 displayed pictures, none late but for the last). The
opening scenes had 19 pictures over 20 ms, the longest 66 ms, when the match
loaded and when effects were first used. This is one route on one PC (RTX 5070
Ti), not an acceptance run: later fights and the Fortune scene were not reached.

## Screens found for the mouse

- Turn state 17 is the map view, entered with Triangle. State 18, picking another
  card, is in the code but no shipped card has the ability that opens it.
- The area selector (`0x08865bc4`) is in the system task list `0x08a79670`. The
  turn's own square (`+0x1e8`) is only set while moving, so the character's
  position is read instead.
- A card's details are task `0x0890e2d4` in `0x08a79780`: page `+0x48`, pages
  `+0x4c`, title text handle `+0x60`. The title's y (`+0x64` in the text) is 23 in
  a mission and lower in the deck editor.
- Card texts use the letters of the cross and square buttons for "3x3" and attack
  areas. Those uses are moved to two Japanese letters the US game never prints.
- The theatre's list (`a81705`, 272 rows) and warning (`fb240f`, 264 rows) are
  whole 16-colour pages with the button symbols painted in.

- In the hand (turn state 2, `0x088e0b68`) the cursor is the byte turn `+0x1bc` and the
  choice the byte `+0x1bd`: up sets 0, use, and down 1, move. Left and right step to
  the next card in state 1, then `0x088e0810` builds the display again from the
  cursor alone. Circle takes the other choice when the card has only that one.
- The card in each place is a halfword at hand list `+0x9c`, and what can be done
  with the one chosen is counted at `+0xbc`. Card records are at `0x08a910d4`,
  `0x34` bytes each, with a halfword at `+0xe`: 0 move only, 1 equip, 2 use, 3 attach.
- In the hand's layout, node `0xac54ce` holds the left and right arrows and
  `0x6aa461` the list of choices. The game shows and hides their parents. Its animations
  show both nodes again whenever a card or the whole hand comes up, so they are hidden
  as the layout is drawn (`0x088ce33c`): at any other time they are there for a picture.
- The hand list has `+0x44` 0 once its cards are there, `+0xb4` not 0 while they come up
  or leave, and at `+0xb8` the place shown as chosen, a few pictures after the cursor.
- A step from an empty place in the hand first goes to the next card there is, so a
  cursor written there ends on the wrong card.
- Some cursors in a task are copies that the game writes and does not read. The turn
  menu's own are the halfwords `0x089ed600` and, for SYSTEM, `0x089ed59c`; the guide's
  is the halfword guide `+0x160`, not `+0x15c`.
- The deck list keeps its row on the screen at `+0x6396` beside the index `+0x6398` and
  the top `+0x639a`, and the theatre at `+0x29e0`, `+0x29e2` and `+0x29e4`. Index and
  row have to be written together. The options redraw only the row that is left by a
  step, so the port lends that step the handle of the row really left, and puts it back.
- Every screen with a cursor, and how pointing reaches it. All go there in one press:
  title menu, difficulty, options; hand, discard, turn menu and its submenu, guide,
  equipment slots and view, targets, area squares; the menu between missions, deck
  tabs and list, theatre, card shop. Prompts, yes and no, and card details are buttons.
  The port's own menus have no cursor of the game's.
- The map selection (task update `0x09a17804`): place at `+0xb4`, 16 places of 0x60 bytes from
  `+0xc0`, each with its neighbours down, right, up and left at `+8`. The goal is lent as a
  neighbour for one press. Its joint in the model (`+0x1308`) and the matrix at `0x08ab38c0` give
  its position on the screen. From places 0 to 9 the inside of the last building is not shown.
- Extra missions there (state 3, a place that is done): chosen `+0xb8`, count at the place's
  `+0x34`. The mark is a running animation, `sel1` to `sel10`, in the layout's list at `+0xa8`. The
  game removes it by the name of the old choice, so for that press the name is changed too. It
  is freed then, or kept by name (list at `+0xac`) if bit 0 of the layout's `+0xc` is set.
- A turn (task `0x08a79670` list, update `TURN_UPDATE`) draws with its cursors before it
  asks `0x088dfcec` for the newly pressed buttons. A cursor written when the pad is
  read shows the wrong target's numbers for one frame, so it is written in there.
- The area selector paints the marked square: the colour of the square left is kept at
  `+0x54` and put back from there, so it is lent together with the mark.
- The menu between missions (`0x09a1603c`) rolls with the places above and below the one
  left. For a jump the place left and its picture are lent to the one beside the goal.
- The card shop is task `0x09a1be1c`: state `+0xc8` (2 tabs, 3 packs, 4 single cards,
  5 selling, 6 cards drawn), step `+0xd0`, shop level `+0xb0`, number of packs `+0xb4`,
  their ids from `+0xb8`, tab `+0xd8`, pack `+0xdc`, card `+0xe0`, an animation running
  `+0x48`. Selling is task `0x09a1e7a4`, with the deck list's table: view `+0x2c28`, row
  `+0x2c2e`, index `+0x2c30`, top `+0x2c32`. Circle on a pack or a card buys at once.

## START pressed by the runtime

Without a controller the runtime pressed START for 4 of every 240 frames, for
unattended runs. `pad.patch` keeps that to runs that set `SR_PAD`. Test runs with
`SR_NOINPUT` never had it, so they did not show the problem.

## How text on screen is kept

Text is drawn into pictures by `0x088a2d00`. It has five callers:

- Text boxes, tasks `0x089864a8` and `0x08987b8c`: text `+0x50`, size `+0x54`,
  changes `+0x4c` (bit 0: draw the text again), asleep bit 5 of `+0x0c`. The step at
  `+0x48` is 0 to hide the box and draw it in the next picture, and 1 to draw it now:
  a text changed from outside is drawn with 1, or the box blinks.
- Speech, objects of kind `0x400` in the list at `0x08a80fec`: text `+0x21c`
  (0 once typed), letters shown `+0x40`, next page `+0x38`, time waited `+0x1f0`
  (0 only between two drawings), picture `+0x350`, its size `+0x1c8`. Each letter
  typed draws the whole text again, over several frames.
- Labels in layouts (`0x088d018c`), none of which was seen to name a button.

Words made of single letters, such as the title's, are layout parts of type 10
with bit 19: letters at `*(+0x54)+4`, 24 bytes each (place, size, picture, the
character), number of them in the high half of `*(+0x54)+8`. `0x088c9458` places
them from the font (layout `+0xd0`) and alphabet (`+0xf8`).

## Life, alert and the rest of the HUD

- Characters are tasks with the update `0x088201bc` in the list `0x08a79670`: life
  `+0x50`, maximum `+0x52`, both halfwords. Each bullet that lands is one drop. The
  player's is the one whose turn (camera `*(0x08a5be00)+0x40`, character `+0x58`,
  state `+0x134`) reaches state 2, picking a card.
- The alert meter's task `0x0887b340` holds the value at `+0x50`: 10000 a phase,
  above 20000 is a full alert. The game writes it from the mission every frame.
- Status panel `0x089a38e0` and camera dial `0x0886ec84` are in the display list.
  The dial has three models (`+0x40`, `+0x44`, `+0x48`, hidden with `0x3000` in
  `+0x5c`) and a layout at `+0x4c`. The buttons at the sides, `0x08879ed4`, are in
  the control list `0x08a79780`.

## Why surfaces looked blocky at 4x

With `d3d12_full_rate = 0` the renderer colours one point for each PSP pixel (4x4
shading at 4x), so only edges gained from the resolution and most of a 4x texture
was never seen. `smooth_surfaces` colours every pixel and samples 3D draws with 16x
anisotropy, with smaller sizes of each enlarged texture down to the game's own.
2D draws keep their sampler, so pictures side by side gain no seams.

Film frames are written by the processor at 480x272 and were enlarged by repeating
pixels, in `upload_color`. A film frame is known there by 68 of its pixels, noted
when it was decoded, so nothing else is smoothed.

In a mission the film's buffers are also known as places the game draws to, so each
picture was enlarged for `upload_color` as well, before it was shown: 45 to 55 ms at 8x.
`film-mission.patch` leaves a film's picture out of that when nothing is drawn in the
same frame. Card 150 at 8x with smoother films went from 17.5 to 30 pictures a second,
card 151 from 17.6 to 30.

The frame after a film in a mission does draw something, so there every waiting picture is
put on the graphics card at once: 94 ms at 8x, on the film's last picture.
`film-upload.patch` shares that work among eight threads, writes no pixel twice and does
not clear 64 MB first: 35 ms, and a film picture costs 4 ms in place of 11.

A graphics card has so little to do during a film that it saves power: in eight seconds from
2685 to 380 MHz, and its memory from 13801 to 810. The first pictures of the map after it
then took 135 and 90 ms instead of 17, most of all in full screen. `film-awake.patch` copies
1 GB inside the card after each film picture at 4x and up, which takes about 9 more watts
at half of that and 22 at twice, against 70 for the map. With it no picture after the film
takes over 40 ms, apart from the two on the black screen.

What is left cannot be seen. A film ends on a still card with the game's name, then the screen
is black for about 22 frames, then the map comes out of white. Three films (cards 150, 181 and
182) five times each, full screen at 2560x1440 and 8x: the frame that ends the card took 30 to
53 ms, where a film picture takes 33. On the black screen one frame took 110 to 154 ms each
time, and the one before it 44 to 77 ms in three of the fifteen. The map's first 100 frames were
all under 24 ms, and the slowest up to the 150th took 34. The long black frame is counted as the
game's own code, but a sampler hardly found the game's functions at work in it: the time is
probably spent waiting, for what is not known. Nothing was changed for it.

## Ending a film

- `0x089b0008` decodes a film's pictures and `0x089b06d8` shows them, each on its own
  thread. Their eight pictures, and at `+0x8c` flags, `+0x94` the second thread and
  `+0x98` the semaphore for a picture that is ready, are in one block.
- With no picture ready, `0x089b06d8` looks at its flags, sleeps 16.7 ms and waits for
  that semaphore, without looking at the flags again. `0x089b05f4` ends it: flag
  `0x08000000`, `sceKernelReleaseWaitThread`, `sceKernelWaitThreadEnd`. Released from the
  sleep, the thread went on to wait for a picture that never came, and the game waited
  for it on a black screen. `film_stop.c` sets the flag and signals the semaphore first.
- The other threads of a film look at their flags after each sleep.

## Views, and what the game leaves out

- Four views at `0x08ab3800`, `0x2f0` apart: camera `+0x00`, view matrix `+0x40`,
  projection `+0x80`, both multiplied `+0xc0`, size `+0x1b0`/`+0x1b4`, flags `+0x1cc`
  (bit 0: in use). `0x088aae48` works the matrices out.
- `0x088ac938` tests a box (model matrix, low corner, high corner, views to test) and
  `0x088ac824` a point. Both return a bit for each view that cannot see it, or -1 for all.
  `0x0881242c` turns a world point into a place on screen and says whether it is in view.
- `0x088b3724` tests the box of a model, or of one of its parts, with the matrix in the
  vector registers (`v[112]` on): 2 is out of view, and 2 in a part's halfword leaves it out.
  Characters go through this one, called from `0x088b4100` and `0x088b3964`.
- `0x0886f200` puts a character's face and numbers beside it: places around it are tried
  with `0x0886f158` (32 by 64, inside the view's size), and a corner is used if none fits.
- `0x088b6a14` takes the picture's edges for the flat things that follow, and quads are cut
  at the copy it keeps at `0x08a7e470` (right, left, bottom, top).
- `0x08873920` and `0x08873a94` put a character's label at its place on screen, kept between
  0 and 480. `wide_scene.c` moves those limits out where `0x088738ec` and `0x08873114` take it.
- `wide_scene.c` replaces the four on wide screens, with the left and right limits moved
  out. `wrap_functions.py` renames the game's own in a copy of the generated file.

The picture stays 480 by 272 on wide screens. While a scene is drawn everything is squeezed
sideways about its middle, and the result is stretched over the window, so there is room
beside the old edges. Pictures without a 3D scene are left as they were. Wide or not is
decided at the first draw of a picture, from the one before it. Places on the screen keep
the PSP's numbers: what was gained is left of 0 and right of 480.

## The opening of the Research Block (`st0400`)

- One picture of it, the first after the fade to the bodies, draws 5,091 curved patches, each
  once. That is about two million vertices. The limit of 1,048,576 stopped the game there, on
  either route and with any setting. `full-picture.patch` raises it to 4,194,304.
- Its wide views took 62 ms a picture (median, 5,000 and more draws, 8x, an RTX 5070 Ti), nearly all of
  it on the processor: 29 ms working out the curved surfaces, 13 ms turning them into triangles, 5 ms
  copying. The graphics card was not the limit. Two patches bring it to 33 ms:
  - `patch-index.patch` sends a patch as its 81 points and an index list, not as 384 points: 54 ms alone.
    Only D3D12 takes index lists. `SR_D3D12_NO_INDEXED=1` switches it off, for ordinary draws too.
  - `kept-surfaces.patch` keeps the last few thousand surfaces it worked out, up to 64 MB, and uses one
    again only when every control point is the same bit for bit. `SR_GE_KEEP_SURFACES_OFF=1` switches it off.
- The scene is block 269: 274 and 275 walk Snake in and ring, 285 lets him stand up, 267 ends it.
  Text lines are shown by block 44, the ring is 58 and a camera is 93.
- Begun on its own, the stage stays black: it waits for what the change from the mission before
  writes. Three script variables are enough: `12000098` = 14 and `11000000` = 34 before its
  script runs, `11100180` = 4 after. A variable is a type (1 short, 2 and 3 byte), a store and
  an offset: store 8 is at `*0x089eca20`, store 1 at `0x08a7c40c`, any other at `*0x089eca28`.
- Vulkan has a limit of 131,072 vertices and 4,096 batches for one submission. It submits what
  it has and goes on, so it does not stop there. The software renderer keeps no picture's
  vertices. This is from reading the code; the scene was not played with either.
- At 8x with 4x textures and smooth surfaces the whole opening plays into the mission, in a
  window of 2560 by 1440 and with ultrawide at 2560 by 1072. Half of the pictures take 16.7 ms
  or less; about one in ten, all in the wide views, takes 50 to 87 ms, so those run at some 15
  to 20 pictures a second. The program's memory peaks at 2.8 GB.

## When a renderer cannot start

- `mga2.exe` was linked to `vulkan-1.dll`, a file that comes with graphics drivers. Without it
  Windows ends the program before its first line (0xc0000135), with Direct3D 12 chosen too. It is
  now loaded when the first Vulkan function is called, which is only after SDL has found it.
- The choice is made in `gui.c` (`renderer-start.patch`) and `tools/mga2/renderer_start.c`. Every
  attempt cleans up after itself: a device that was made but then failed is released before the
  next one is tried. Software shows its picture through SDL and Vulkan if it can and through a plain
  window if it cannot.
- `graphics.ini` files from before say `renderer = d3d12` even where the player never chose it. They are
  read as a choice, so a failure asks instead of falling back by itself.
- `SR_TEST_RENDERER_FAILS` makes steps fail, as a list with commas: `d3d12-adapter`,
  `d3d12-swapchain`, `d3d12-shaders`, `vulkan-device`, `vulkan-swapchain`, `vulkan-shaders`,
  `software-window`. `d3d12-lost@600` takes the real device away after 600 pictures, and
  `vulkan-lost@600` acts as if a call had said so. `VK_LOADER_DRIVERS_DISABLE=*` hides the
  Vulkan drivers from one program.
- A mistake in `graphics.ini` or `input.ini` used to end the game without a word. The strict parsers
  are unchanged; when one refuses a file, `sr_settings_read_lines` (`settings-mistakes.patch`) takes
  the refused line out of the copy in memory and tries again. After 50 lines, or with a zero byte in
  it, the file is not taken for a settings file and every usual setting is used. A `renderer` line that can't be
  read counts as Automatic. A file with mistakes is not brought up to date at the start, so that it
  is not written over. If `input.ini` gets a mistake while the game runs, the controls stay as they
  were. The other files beside the game (`iso-path.txt`, `iso-check.txt`, `pso_keys.bin`, the
  card catalogue) were already made again, passed over or named in the log when they are damaged.
- A lost device ends the game with a message and a report. Going on would mean making every texture,
  target and pipeline again in the middle of a picture, which none of the renderers can do.
