# OpenCity — Project Documentation

Solo open-world action game. Unreal Engine 5.8.x, C++, native Linux, Vulkan SM6. Fully original: no names, assets, logos, story, characters, map or UI from any existing game, and no real brands.

**Working titles:** project `OpenCity`, fictional city `Marevia`.

This document consolidates the project conventions, architecture, roadmap status, source layout, and current state. Read `ARCHITECTURE.md`, `ROADMAP.md`, `ART_PIPELINE.md` and `STORY.md` before making changes. World layout, mission content and radio text must follow `STORY.md`. Work on one milestone at a time.

---

## Current milestone status

| Milestone | Focus | Status |
|-----------|-------|--------|
| M0 | Project setup | **Complete** — stability gate passed 2026-11-07 |
| M1 | Player character | Built + unit-tested; hands-on feel check pending |
| M2 | Vehicles | Built + unit-tested; motorbike feel tuning pending |
| M3 | Open world | Not started — awaits your go-ahead |

M0 acceptance: `scripts/build.sh` compiles with zero warnings, editor opens under XWayland, `scripts/test.sh` passes headless (3 tests), plugin smoke tests pass, `r.Substrate` and SM6 on Vulkan confirmed, Python commandlet runs headless, `scripts/package.sh` produces a running Linux Shipping build, `.uasset` tracked by Git LFS, baseline VRAM recorded, 60-minute stress gate passed with no freeze.

M1/M2 acceptance: movement state rules unit-tested, `AOCCharacter` has no gameplay logic beyond wiring, vehicle tuning comes entirely from `UOCVehicleData`, enter/exit works from both sides, motorbike stays upright at speed, damage reduces performance and can wreck, radio cycles stations, input contexts swap on enter/exit. Pending: your hands-on keyboard/gamepad feel check and motorbike tuning.

---

## Environment

| Item | Value |
|------|-------|
| Engine | `~/UnrealEngine` (prebuilt 5.8.x). Scripts read `UE_ROOT`, default to that path. |
| Project | `~/Projects/OpenCity` |
| Compiler | Unreal's bundled toolchain. Never system gcc/clang. |
| Editor session | Plasma 6.8 Wayland — run editor through XWayland: `SDL_VIDEODRIVER=x11`. Never `wayland`. |
| GPU | RTX 3050 6 GB laptop, driver 610.57.04 (pinned in `/etc/pacman.conf`), dGPU-only mode. |
| VRAM budget | 5,000 MiB game budget (card has 6 GB). Close browsers when measuring. |
| CPU / RAM | Ryzen 5 7235HS, 4c/8t, 23 GiB RAM + 8 GiB zram. Cap parallel compiles. |
| Disk | 214 GB free on btrfs. Engine ~70 GB after extraction; delete the 39 GB zip. |

### Key commands (see `CLAUDE.md` for the full table)

| Task | Command |
|------|---------|
| Build editor target | `scripts/build.sh` |
| Launch editor | `scripts/run_editor.sh` (Medium quality, capped at 60 FPS) |
| Play a map as game | `scripts/play.sh [Map]` (default `L_Marevia`) |
| Headless tests | `scripts/test.sh [filter]` |
| C++ editor commandlet | `scripts/run_commandlet.sh <Name> [args]` |
| Package Linux Shipping | `scripts/package.sh` |
| clangd database | `scripts/gen_clangd.sh` |
| Perf run | `scripts/perf_run.sh [Map] [Preset 0-3] [Laps]` |
| Stability gate (60 min) | `scripts/stability/stress_gate.sh [minutes]` |
| Recreate M0 test maps | `scripts/run_commandlet.sh OCMilestone -steps=m0` |
| Rebuild M1/M2 assets | `scripts/run_commandlet.sh OCMilestone -steps=m1` then `OCMilestone -steps=m2` |
| Regenerate Marevia layout | `scripts/make_layout.sh` → `SourceArt/World/` |
| Rebuild Marevia world map | `scripts/build_world.sh [--regen]` (~80 s with warm shaders, needs GPU) |
| Verify Marevia map | `scripts/run_commandlet.sh OCVerifyMarevia` |

**Notes:** Scripts share settings in `scripts/common.sh` (engine path, 6 parallel jobs, build accelerator on localhost). DDC lives outside the repo at `~/.config/Epic/UnrealEngine/Common/Zen/Data`. `build.sh` fails on any compiler warning. Don't combine `rm` with `bash -c` — use `touch` a marker and `find -newer` to find new screenshots. Editor runs need ~4 GiB free RAM; kill Claude Code's clangd with `pkill -f '^clangd '` if it starves the editor.

**Hardware warning:** The laptop runs hot under sustained load (CPU peak 100 C, GPU 87 C with thermal slowdown). Hard GPU freezes have occurred during gaming on every kernel/driver tried. Ask before GPU-heavy runs, keep sessions short and frame-capped, and commit after every working step. Freezes: run `~/Projects/forge-os/utils/freeze-report.sh` first.

---

## Code conventions

- Unreal prefixes `A`, `U`, `F`, `E`, `I`, `T` + `OC`: `AOCCharacter`, `UOCWantedSubsystem`, `IOCDamageable`, `FOCHitInfo`, `EOCHeatLevel`.
- Modules: `OpenCityCore`, `OpenCity`, `OpenCityEditor`.
- Features live in folders in `OpenCity`. Features talk through `OpenCityCore` interfaces, subsystems and events — never each other's concrete classes. No `Cast<>()` across features.
- Small classes. Prefer components and interfaces over a large character class.
- `#include` paths must match file case exactly (Linux is case-sensitive).
- No Windows-only APIs or plugins.
- Blueprint subclasses hold tuning and art hookup only; gameplay logic stays in C++.
- Balance values go in DataAssets and DataTables, never in C++.
- `PrimaryActorTick.bCanEverTick = false` by default; a Tick needs a reason in a comment. Prefer timers, events, delegates. Pool projectiles, NPCs, traffic, decals and effects.
- Only `UOCWorldStateSubsystem` writes `MPC_World`.
- Respect the rendering budgets in `ARCHITECTURE.md` section 8. Report any breach. Measure with browsers closed, in standalone or packaged builds.

### Asset prefix conventions

| Prefix | Type |
|--------|------|
| `T_` | Texture (suffix `_BC`, `_N`, `_ORM`, `_E`, `_M`) |
| `M_` / `MI_` / `MF_` | Material, instance, function |
| `MPC_` | Material Parameter Collection |
| `SM_` / `SK_` | Static, skeletal mesh |
| `BP_` | Blueprint |
| `ABP_` | Animation Blueprint |
| `NS_` | Niagara System |
| `DA_` / `DT_` | Data asset, table |
| `IA_` / `IMC_` | Input action, mapping context |
| `WBP_` | Widget Blueprint |

Full rules in `ART_PIPELINE.md`. Every asset needs a row in `SourceArt/LICENSES.csv`; no Fab, Bridge or Megascans.

---

## Folder layout

```
Config/   Source/   scripts/   Tools/
SourceArt/   manifest.json, LICENSES.csv, Blender files
Content/
  Core/          Shared data assets, input, game modes
  Characters/  Vehicles/  Weapons/
  Environment/   Materials, Meshes, Foliage, Decals
  FX/  Audio/  UI/  Missions/
  Maps/          City, Test
  Materials/     Master materials and functions
  Python/        Editor scripts
```

Source breakdown:

```
Source/
  OpenCityCore/      Interfaces, gameplay tags, shared types, DataAsset bases.
                      Depends only on engine modules.
    Public/          OCLog.h, OCLocomotion.h, OCCameraPose.h, OCRoadGraph.h,
                      OCRoadGraphAsset.h, OCUnlockSchedule.h, OCVehicleModels.h,
                      OCDrivable.h, OCInteractable.h, OCFrameStats.h
    Private/         Module code + Tests/ (OCFrameStatsTest, OCLocomotionTest,
                      OCRoadGraphTest, OCUnlockScheduleTest, OCVehicleModelsTest)
  OpenCity/          All gameplay, by feature folder. Depends on OpenCityCore.
    Player/          OCCharacter, OCPlayerController, OCCameraRigComponent,
                      OCInteractionComponent, OCCharacterAnimInstance, OCInputConfig
    Vehicles/        OCVehicle, OCMotorbike, OCVehicleData, OCVehicleComponents
    Progression/     OCProgressionSubsystem, OCAreaUnlockData, OCProgressionSettings
    World/           OCBlockoutActor, OCDeepWaterVolume, OCLockedAreaVolume
    Game/            OCGameMode
    Dev/             OCDevCommands, OCPerfCameraPath
    Private/         OpenCityModule.cpp
  OpenCityEditor/    Editor-only tools and validators. Never packaged.
    OCWorldBuilderLibrary, OpenCityEditorModule
```

**Don't touch:** `~/UnrealEngine` (no engine edits), `IgnorePkg` in `/etc/pacman.conf` (NVIDIA pinned deliberately), `.uasset`/`.umap` hand-edits, `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, raw CC0 downloads in commits, engine version changes, `r.Substrate` or Experimental features without approval (approved exceptions in `ARCHITECTURE.md` section 10: Chaos Vehicles, Water, Mass, ZoneGraph), `git push --force`/history rewrites/LFS pruning without approval.

---

## Architecture summary

### Interfaces (OpenCityCore)

| Interface | Purpose |
|-----------|---------|
| `IOCDamageable` | Only entry point for damage. Implemented by GAS actors, light NPCs, vehicles, props |
| `IOCInteractable` | Doors, pickups, vehicle entry, mission triggers |
| `IOCVehicleSeatProvider` | Character enters a vehicle without knowing its type |
| `IOCPoolable` | `OnAcquired` / `OnReleased` reset hooks |
| `IOCSaveable` | Actors and subsystems that write save data |

### Subsystems

| Class | Scope | Owns |
|-------|-------|------|
| `UOCWorldStateSubsystem` | World | Time of day, weather state, sole writer of `MPC_World` |
| `UOCEventSubsystem` | World | Tag-based events: crimes, deaths, objective signals |
| `UOCPoolSubsystem` | World | Projectile, NPC, vehicle, decal pools |
| `UOCPopulationSubsystem` | World | Spawn/despawn rings around player, density budgets |
| `UOCRoadGraphSubsystem` | World | Lane and intersection queries |
| `UOCWantedSubsystem` | World | Heat level, search zones, police dispatch |
| `UOCMissionSubsystem` | World | Active mission, objective state, checkpoints |
| `UOCSaveSubsystem` | GameInstance | Save slots, versioning |
| `UOCSettingsSubsystem` | GameInstance | Scalability presets and graphics options |
| `UOCProgressionSubsystem` | GameInstance | Completed story milestones, answers "is area X open?" |

### Key actors and components

- `AOCCharacter` — small; movement and component wiring only. Behaviour in components: `UOCCameraAimComponent`, `UOCInteractionComponent`, `UOCVehicleOccupantComponent`, `UOCWeaponComponent`, `UOCLightHealthComponent`.
- `AOCPlayerController` — owns input context switching; possesses character or vehicle.
- `AOCVehicle` — derives `AWheeledVehiclePawn`, adds `UOCVehicleDamageComponent`, `UOCVehicleCameraComponent`, `UOCRadioComponent`.
- `AOCTrafficVehicle` — cheap kinematic actor; swaps to pooled physics `AOCVehicle` on impact or player takeover.
- `OCVehicleModels` — locomotion intent/rules, camera pose interpolation (mirrored for shoulder swap).
- `OCUnlockSchedule` — `FOCUnlockSchedule` rule logic (unit-tested); milestones, areas and gates are gameplay tags in `Config/DefaultGameplayTags.ini`.

### Systems communication

1. Direct calls go downward only (gameplay → subsystem or interface).
2. Sideways messages use subsystem delegates or `UOCEventSubsystem`.
3. No feature casts to another feature's concrete class.

Example — player shoots a pedestrian:
```
UOCWeaponComponent --hit--> IOCDamageable::ApplyDamage
target dies --> UOCEventSubsystem: Event.Crime.Murder
              --> UOCWantedSubsystem: witness check, raises heat
              --> OnHeatChanged --> HUD, UOCPopulationSubsystem (police spawns)
              --> UOCPopulationSubsystem: nearby NPCs panic
              --> UOCMissionSubsystem: fails objective if target protected
```

Example — weather changes:
```
UOCWorldStateSubsystem (~10 Hz, blends values)
    --> writes MPC_World (every material updates)
    --> OnWeatherChanged --> Niagara rain, audio, vehicle grip, NPC behaviour
```

---

## World and population

- **World Partition:** one persistent level, 128 m grid cells, 384 m loading range. One file per actor (Git LFS friendly).
- **Data Layers:** mission-specific content and night-only props.
- **HLOD:** two layers, built by commandlet.
- **Terrain:** standard Landscape; RVT for road/terrain blending.
- **City generation:** road graph asset is the single source of truth. PCG reads it for roads and building blockouts (edit time only, results saved into level). Traffic, minimap and police routing read the same graph.
- **Population rings (targets):** physics vehicles within 80 m, kinematic traffic up to 200 m, despawn beyond 250 m / out of view.
- **Budgets on Medium (targets):** 24 traffic vehicles, 40 pedestrians, 8 police. Pools allocated at load — no spawn spikes during play.
- **NPC AI:** State Tree, updating 2–5 Hz by distance. No per-frame AI on ambient NPCs.

### Area gates and progression

Milestones (`Story.Mission.*`), areas (`Area.<District>`) and gates (`Gate.<Name>`, matching road graph names) are gameplay tags. `UOCProgressionSubsystem` answers "is area X open?"; `UOCAreaUnlockData` holds each area's required milestone and Data Layers. The unlock schedule lives in data, not code (`DA_AreaUnlocks`, `DA_MareviaRoads` generated by `OCWorldStory.cpp`).

Each gate has a runtime Data Layer `DL_Gate_<Name>_Locked` (barriers, raised Ponte Mobile, turned Ponte Girevole); moving bridges also have `DL_Gate_<Name>_Open`. Locked-area volumes (`AOCLockedAreaVolume`) are always loaded; river volumes stream with their cells. Entering a locked area warns, then pushes back (fade to last open area before M7, police heat after). Deep water is a physics volume that resets characters to the nearest bank and wrecks vehicles — no swimming in v1.

### Marevia layout

The playable map is 3 km × 3 km: the city by the sea plus a mountain band to the north. Distant peaks and Isola Ventura (offshore) are scenery, unreachable in Part 1.

```
MONTE FERRALE (mountains) ── pass road ──╮
  Eremo delle Aquiles · quarry (La Cava)   │ radio mast
  Diga del Ferrale ▓▓ reservoir ▓▓         │
              ║ Fiume Ardo                 │
LE COLLINE (hills, villas) ────────────────┤
  Villa Salvi · lookout ║ olive terraces   │
       ╲ coast road checkpoint (hills gate)│
CITTÀ ALTA    [Ponte San Rocco]   LE FORNACI│
 old town · hospital ═════╬═════════ kilns · station│
  PORTO VECCHIO            ║            LUNGOMARE│
  docks, fish market [Ponte Mobile] clubs, hotels│
   ~~~ DARSENA ~~~ ═══════╬═══════════ beach road│
   [swing bridge]  BORGO MARINO (estuary village)│
   MOLO SALVI ── breakwater ── FARO (lighthouse) │
   ──────────────────────── sea ─────────────────┘
              ISOLA VENTURA (island, scenery: Part 2)
```

Water: Fiume Ardo (~50 m river, two road bridges + footbridge), Diga del Ferrale (dam, drivable top), Estuary (shallow wadable edges), Darsena (walled inner harbour), the sea (map boundary). Deep water is not swimmable in v1.

Districts (from `STORY.md`): Città Alta, Porto Vecchio, Le Fornaci, Lungomare, Le Colline, Borgo Marino. Gates: Ponte San Rocco, Ponte Mobile, hills gate, rail crossing. Unlock order opens the road network step by step until everything is reachable.

---

## Rendering budget (targets → replace with measurements)

**VRAM: 5,000 MiB** (packaged, 1080p, Medium, browsers closed)

| Category | MiB |
|----------|-----|
| Texture streaming pool | 2,000 |
| Render targets, TSR history | 650 |
| Non-Nanite meshes, skeletal meshes, GPU Scene | 600 |
| Nanite streaming pool | 400 |
| Lumen scene | 350 |
| Shadows (VSM physical pages) | 300 |
| Niagara, decals, other | 150 |
| Headroom | 550 |
| **Total** | **5,000** |

**Frame time: 16.6 ms** — Nanite/base 3.5, shadows 2.5, Lumen GI+reflections 4.0, post+TSR 2.0, translucency/particles/decals 1.0, other 1.5, margin 2.1. CPU game+render threads each under 12 ms.

**Scalability presets:** Low / Medium (target) / High / Ultra. Render scale 58% / 67–75% dynamic / 83% / 100%. GI: screen-space / Lumen Lite / Lumen software / Lumen software higher. Clouds: none / none / volumetric cheap / volumetric full. Texture pool 1,200 / 2,000 / 2,400 / 2,800 MiB.

**M0 measured baseline (daylight, browsers closed):**

| Map | Build | FPS | GPU ms | VRAM MiB |
|-----|-------|-----|--------|----------|
| `L_PerfBaseline` (empty) | Shipping Medium | 80–82 | 12.0–12.2 | 1,202 |
| `L_PerfBaseline` (empty) | Editor -game Low | 129–143 | 6.5–7.4 | 1,161 |
| `L_DevDriving` (3 vehicles) | Development | 96–98 | 9.7 | 2,183 |
| `L_Stress` (900 Nanite meshes) | Development Medium | 77 | 12.7 | 2,277 |

Volumetric clouds cost ~3.5–4.5 ms GPU; disabled on Low/Medium. `Substrate` is **off for v1** (standard shading models; car paint needs only Clear Coat).

---

## Plugin matrix (UE 5.8.4)

| Plugin | Label | Needed | M0 state |
|--------|-------|--------|----------|
| Enhanced Input | Stable | M1 | On |
| Chaos Vehicles | Experimental | M2 | On |
| Python Editor Script | Beta | M0 | On |
| Editor Scripting Utilities | Beta | M0 | On |
| PCG | Stable | M3 | On |
| Water | Experimental | M3 | Smoke test, then off |
| Gameplay Abilities | Stable | M6 | On |
| State Tree, Gameplay State Tree | Stable | M5 | On |
| Mass / Mass AI / Mass Crowd | Experimental | M5 spike | Smoke test, then off |
| ZoneGraph | Experimental | M5 spike | Smoke test, then off |
| CommonUI | Stable | M9 | Smoke test, then off |
| MetaSounds, Niagara | Stable | M2+ | On |

Chaos Vehicles is Experimental but is the engine's only built-in vehicle system; vehicle code stays behind `AOCVehicle` so it can be swapped. Fab and Quixel Bridge not needed.

---

## Testing

- Automation tests in C++: heat rules, mission state machine, pool lifecycle, save versioning, damage maths, lane graph queries.
- Functional tests in a small test map: possession, enter/exit, pickups.
- Headless: `UnrealEditor-Cmd` with `-nullrhi` via `scripts/test.sh`.
- Editor validators in `OpenCityEditor` reject wrongly named assets, wrong texture settings, materials not using approved masters.
- Performance reports from a fixed camera path in a test map for cross-milestone comparison.
- Dev commands: `oc.dev.status`, `oc.dev.goto X Y Z`, `oc.dev.interact`, `oc.dev.exitvehicle`, `oc.dev.drive T S B`, `oc.dev.impact KMH`, `oc.dev.radio`, `oc.dev.resetvehicle`, `oc.dev.flip`, `oc.dev.tilt DEG`, `oc.dev.spawn coupe\|offroad\|bike`, `oc.dev.unlock <Story.Mission.X \| X \| all>`, `oc.dev.progress`, `oc.dev.resetprogress`. `-ocdevscript="2:oc.dev.status;3:oc.dev.interact;9:quit"` runs them on a timeline.
- World checks: `oc.dev.viewfrom X Y Z Pitch Yaw [FOV]` (cm; freezes player until `off`), `oc.dev.ground X Y` (terrain height). World Partition streams around the camera — for overview shots run `wp.Runtime.OverrideRuntimeLoadingRange -grid=MainPartition -range=600000`.

---

## Milestones ahead (summary)

- **M3 (Open world, L):** 3×3 km World Partition level, Landscape (coast, hills, Monte Ferrale), road graph, PCG roads + building blockout, HLOD, ocean, area gates via `UOCProgressionSubsystem` + Data Layers, deep-water reset. Grey-box all story landmarks from `STORY.md`.
- **M4a (Look-dev pipeline, L):** CC0 fetch + license ledger, ORM packing, texture import script, `MPC_World`, day/night cycle, master materials, first color-grade LUT.
- **M4b (Look-dev completion, L):** remaining masters (car paint, glass, foliage, character, water), decals, weather presets, final post-process, showcase street block.
- **M5 (Life in the city, L):** Mass spike (time-boxed), kinematic traffic, pooled pedestrians, flee/panic, spawn/despawn rings.
- **M6 (Combat, L):** GAS attributes/abilities, pistol, SMG, melee, hit reactions, ragdoll, decals, Niagara effects, ammo, weapon wheel.
- **M7 (Wanted system, L):** crime events, witnesses, heat 1–5, police foot/vehicle, search zones, escape logic, heat HUD.
- **M8 (Missions, L):** data-driven mission framework; 3 story missions: "Funerale" (drive), "Strada Costiera" (chase), "La Fornace" (shootout).
- **M9 (UI and UX, L):** HUD, minimap, full map, waypoints, phone menu, pause, graphics settings.
- **M10 (Persistence and polish, L):** save/load, money/shops, MetaSounds audio, ambient sound, vehicle paint/customization.
- **M11 (Optimization and packaging, M to L):** Insights profiling, hot-spot fixes, final scalability tuning, Linux Shipping package.

**Cut list** (if time runs short, in order): Windows build → motorbike → vehicle customization → shops/economy → phone menu → third sample mission → police helicopters/extras.

---

## Open questions / next decisions

1. **M3 go-ahead:** M3 starts only on your approval. Ready to begin when you are.
2. **Hands-on feel check:** M1 movement and M2 vehicle/motorbike feel need your keyboard/gamepad validation in the editor.
3. **Water plugin:** M3 spike decides Water plugin vs custom ocean plane — maturity and World Partition behaviour unverified.
4. **DLSS on Linux:** unverified; TSR remains baseline. Check in M4.
5. **Blender:** broken by partial upgrade (needs `sudo pacman -Syu` for openjph 0.33). Project avoids Blender for now (glTF generated in Python).
6. **Freeze capture:** `/etc/sysctl.d/99-freeze-capture.conf` installed; EFI pstore still disabled (needs `efi_pstore.pstore_disable=0` in GRUB).
7. **IDE:** Rider or VS Code not yet chosen; `compile_commands.json` generated for clangd.

---

## License

Original work. All assets CC0 or original Blender/Python-generated glTF. See `SourceArt/LICENSES.csv` and `SourceArt/manifest.json`. No Megascans/Fab/Bridge dependencies.