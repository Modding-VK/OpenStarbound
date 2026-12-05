INCLUDE_DIRECTORIES (
    ${STAR_EXTERN_INCLUDES}
    ${STAR_CORE_INCLUDES}
    ${STAR_BASE_INCLUDES}
    ${STAR_PLATFORM_INCLUDES}
    ${STAR_GAME_INCLUDES}
  )

ADD_EXECUTABLE (asset_packer
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  asset_packer.cpp)
TARGET_LINK_LIBRARIES (asset_packer PRIVATE ${STAR_EXT_LIBS})

ADD_EXECUTABLE (asset_unpacker
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  asset_unpacker.cpp)
TARGET_LINK_LIBRARIES (asset_unpacker PRIVATE ${STAR_EXT_LIBS})

ADD_EXECUTABLE (btree_repacker
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  btree_repacker.cpp)
TARGET_LINK_LIBRARIES (btree_repacker PRIVATE ${STAR_EXT_LIBS})

ADD_EXECUTABLE (dump_versioned_json
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  dump_versioned_json.cpp)
TARGET_LINK_LIBRARIES (dump_versioned_json PRIVATE ${STAR_EXT_LIBS})

#ADD_EXECUTABLE (game_repl
#  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
#  game_repl.cpp)
#TARGET_LINK_LIBRARIES (game_repl ${STAR_EXT_LIBS})

ADD_EXECUTABLE (make_versioned_json
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  make_versioned_json.cpp)
TARGET_LINK_LIBRARIES (make_versioned_json PRIVATE ${STAR_EXT_LIBS})

#ADD_EXECUTABLE (planet_mapgen
#  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
#  planet_mapgen.cpp)
#TARGET_LINK_LIBRARIES (planet_mapgen ${STAR_EXT_LIBS})

#ADD_EXECUTABLE (render_terrain_selector
#  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
#  render_terrain_selector.cpp)
#TARGET_LINK_LIBRARIES (render_terrain_selector ${STAR_EXT_LIBS})

#ADD_EXECUTABLE (update_tilesets
#  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
#  update_tilesets.cpp tileset_updater.cpp)
#TARGET_LINK_LIBRARIES (update_tilesets ${STAR_EXT_LIBS})

#ADD_EXECUTABLE (fix_embedded_tilesets
#  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
#  fix_embedded_tilesets.cpp)
#TARGET_LINK_LIBRARIES (fix_embedded_tilesets ${STAR_EXT_LIBS})

# Opt-in OpenGL compute probe for H4 (Windows/RTX validator). Built only when
# STAR_ENABLE_WORLDGEN_GL_COMPUTE=ON; excluded from default ALL when flag is off.
IF(STAR_ENABLE_WORLDGEN_GL_COMPUTE)
  ADD_EXECUTABLE (world_generation_gl_compute_probe
    $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
    world_generation_gl_compute_probe.cpp)
  TARGET_LINK_LIBRARIES (world_generation_gl_compute_probe PRIVATE ${STAR_EXT_LIBS})
  IF(STAR_ENABLE_TRACY)
    TARGET_LINK_LIBRARIES (world_generation_gl_compute_probe PRIVATE Tracy::TracyClient)
  ENDIF()

  # Desktop wall-clock upload/dispatch/fence/readback → TransportCostModel sample.
  ADD_EXECUTABLE (world_generation_transport_wallclock_probe
    $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
    world_generation_transport_wallclock_probe.cpp)
  TARGET_LINK_LIBRARIES (world_generation_transport_wallclock_probe PRIVATE ${STAR_EXT_LIBS})
  IF(STAR_ENABLE_TRACY)
    TARGET_LINK_LIBRARIES (world_generation_transport_wallclock_probe PRIVATE Tracy::TracyClient)
  ENDIF()

  # Desktop production-shaped setores/s (32² BaseTiles stack; ≠ gain ratio).
  ADD_EXECUTABLE (world_generation_sector_throughput_probe
    $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
    world_generation_sector_throughput_probe.cpp)
  TARGET_LINK_LIBRARIES (world_generation_sector_throughput_probe PRIVATE ${STAR_EXT_LIBS})
  IF(STAR_ENABLE_TRACY)
    TARGET_LINK_LIBRARIES (world_generation_sector_throughput_probe PRIVATE Tracy::TracyClient)
  ENDIF()
ENDIF()

# Desktop WorldStorage sector-adopt probe (CPU path; needs Root + assets from Instalaveis).
ADD_EXECUTABLE (world_generation_sector_adopt_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_sector_adopt_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_sector_adopt_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_sector_adopt_probe PRIVATE Tracy::TracyClient)
ENDIF()

# Desktop live-install probe (gated: requires verified save backup + rollback).
ADD_EXECUTABLE (world_generation_live_install_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_live_install_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_live_install_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_live_install_probe PRIVATE Tracy::TracyClient)
ENDIF()

# Desktop BR-05 vivo probe (V1 scratch .world + V2 WST headless + V3 FakePeer in-process).
ADD_EXECUTABLE (world_region_br05_vivo_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_region_br05_vivo_probe.cpp)
TARGET_LINK_LIBRARIES (world_region_br05_vivo_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_region_br05_vivo_probe PRIVATE Tracy::TracyClient)
ENDIF()

# Desktop Prefetch→WorldStorage vivo probe (queueSectorPrefetch → BaseTiles).
ADD_EXECUTABLE (world_generation_prefetch_ws_vivo_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_prefetch_ws_vivo_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_prefetch_ws_vivo_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_prefetch_ws_vivo_probe PRIVATE Tracy::TracyClient)
ENDIF()

# Desktop H3 OS WorldStorage vivo probe (AuthorizedSandbox → loadHarnessSector scratch).
ADD_EXECUTABLE (world_generation_h3_os_ws_vivo_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_h3_os_ws_vivo_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_h3_os_ws_vivo_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_h3_os_ws_vivo_probe PRIVATE Tracy::TracyClient)
ENDIF()

# Desktop H1 G-LIVE T3 probe (PreparedSector→WS real + backup/rollback). Lands in dist/ All-DevOnly.
ADD_EXECUTABLE (world_generation_live_publish_ws_install_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_live_publish_ws_install_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_live_publish_ws_install_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_live_publish_ws_install_probe PRIVATE Tracy::TracyClient)
ENDIF()

# Desktop H4 L5→WS probe (ServerTile bridge → WorldStorageComputeLiveInstallHost).
# Lands in dist/ All-DevOnly. Not GL-gated. DenseUint32 refused.
ADD_EXECUTABLE (world_generation_l5_ws_live_install_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_l5_ws_live_install_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_l5_ws_live_install_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_l5_ws_live_install_probe PRIVATE Tracy::TracyClient)
ENDIF()

# H0 Path-B-contínuo: Prefetch→BaseTiles then L5 on same WorldStorage (no mid-wipe).
ADD_EXECUTABLE (world_generation_prefetch_l5_continuous_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_prefetch_l5_continuous_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_prefetch_l5_continuous_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_prefetch_l5_continuous_probe PRIVATE Tracy::TracyClient)
ENDIF()

# A2 residual R1: wall-clock continuous A/B (Root liveWork). Lands in dist/ All-DevOnly.
# Cloud without assets → HARNESS_MISS_NO_ASSETS. DenseUint32 off. Does not reopen S2.
ADD_EXECUTABLE (world_generation_a2_r1_wallclock_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_a2_r1_wallclock_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_a2_r1_wallclock_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_a2_r1_wallclock_probe PRIVATE Tracy::TracyClient)
ENDIF()

# A2 residual R2: LiveTerrestrial multi-region (Root liveWork · GQ multipass drain).
# Closes Desktop HARNESS_MISS_NO_PROBE. DenseUint32 off. Does not reopen S2/R1.
ADD_EXECUTABLE (world_generation_a2_r2_terrestrial_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_a2_r2_terrestrial_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_a2_r2_terrestrial_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_a2_r2_terrestrial_probe PRIVATE Tracy::TracyClient)
ENDIF()

# A2 residual R3: Fake TTL GQ expire (+ Live tick observe). DenseUint32 off.
# Ban PrefetchPlan/S1-preview-as-Ok. Does not reopen S2/R1/R2.
ADD_EXECUTABLE (world_generation_a2_r3_ttl_gq_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_a2_r3_ttl_gq_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_a2_r3_ttl_gq_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_a2_r3_ttl_gq_probe PRIVATE Tracy::TracyClient)
ENDIF()

# A2 residual R4: Fake fairness GQ promote + multi-cohort (+ probe). DenseUint32 off.
# Ban S1-preview-alone / expiryRisk / R3-expire / Prefetch Cache. Does not reopen R3.
ADD_EXECUTABLE (world_generation_a2_r4_fairness_gq_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_a2_r4_fairness_gq_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_a2_r4_fairness_gq_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_a2_r4_fairness_gq_probe PRIVATE Tracy::TracyClient)
ENDIF()

# A2 residual R5: Path A Skip/Miss + Path B ServerTile→LiveInstall stream. DenseUint32 off.
# Ban Fake live Ok / Prefetch private-as-Ok / A1 L5 alone-as-Ok. Does not reopen R4.
ADD_EXECUTABLE (world_generation_a2_r5_servertile_live_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_a2_r5_servertile_live_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_a2_r5_servertile_live_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_a2_r5_servertile_live_probe PRIVATE Tracy::TracyClient)
ENDIF()

# A2 residual R6: PreparedSector→LivePublish→WsInstall stream (C4 prepared_stream_action).
# DenseUint32 off. Ban authorize-as-install / R2 cite-only / R5 L5-as-Prepared. Does not reopen R5.
ADD_EXECUTABLE (world_generation_a2_r6_prepared_stream_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_a2_r6_prepared_stream_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_a2_r6_prepared_stream_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_a2_r6_prepared_stream_probe PRIVATE Tracy::TracyClient)
ENDIF()

# A2-MD-VIVO OT-203 MD-01: prepared candidates → MicroDungeons level (vivo path ≠ sombra).
# DenseUint32 off. Ban prepared-only / Prefetch-skip-MD / shadow-m100 as Ok.
ADD_EXECUTABLE (world_generation_a2_md01_vivo_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_a2_md01_vivo_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_a2_md01_vivo_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_a2_md01_vivo_probe PRIVATE Tracy::TracyClient)
ENDIF()

# A2-MD-02 OT-204: tileset Root Assets / tilesetDatabase path beyond shadow fixture.
# DenseUint32 off. Ban MD-01 reopen / brushes / tip-docs.
ADD_EXECUTABLE (world_generation_a2_md02_vivo_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_a2_md02_vivo_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_a2_md02_vivo_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_a2_md02_vivo_probe PRIVATE Tracy::TracyClient)
ENDIF()

# A2-MD-03 PLENO: BindingPlan FromSeed vivo probe ≠ sombra selectedIndex.
# DenseUint32 off. Ban tip-gate reopen / FromSeed tip / SEED-STREAM / tip-docs.
ADD_EXECUTABLE (world_generation_a2_md03_vivo_probe
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_generation_a2_md03_vivo_probe.cpp)
TARGET_LINK_LIBRARIES (world_generation_a2_md03_vivo_probe PRIVATE ${STAR_EXT_LIBS})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES (world_generation_a2_md03_vivo_probe PRIVATE Tracy::TracyClient)
ENDIF()

# This benchmark is opt-in because it is a developer tool and requires game assets at runtime.
ADD_EXECUTABLE (world_benchmark EXCLUDE_FROM_ALL
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  world_benchmark.cpp)
TARGET_LINK_LIBRARIES (world_benchmark PRIVATE ${STAR_EXT_LIBS})

# This benchmark is opt-in because it is a developer tool and requires game assets at runtime.
ADD_EXECUTABLE (planet_generation_benchmark EXCLUDE_FROM_ALL
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  planet_generation_benchmark.cpp)
TARGET_LINK_LIBRARIES (planet_generation_benchmark PRIVATE ${STAR_EXT_LIBS})

# Object-library contents do not propagate link requirements to their final
# executables. These tools include instrumented star_core/star_game objects,
# so every diagnostic executable must link the Tracy client explicitly.
IF(STAR_ENABLE_TRACY)
  FOREACH(star_tracy_utility
      asset_packer asset_unpacker btree_repacker dump_versioned_json
      make_versioned_json world_benchmark planet_generation_benchmark)
    TARGET_LINK_LIBRARIES(${star_tracy_utility} PRIVATE Tracy::TracyClient)
  ENDFOREACH()
ENDIF()

#ADD_EXECUTABLE (generation_benchmark
#  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
#  generation_benchmark.cpp)
#TARGET_LINK_LIBRARIES (generation_benchmark ${STAR_EXT_LIBS})

#ADD_EXECUTABLE (dungeon_generation_benchmark
#  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
#  dungeon_generation_benchmark.cpp)
#TARGET_LINK_LIBRARIES (dungeon_generation_benchmark ${STAR_EXT_LIBS})

#ADD_EXECUTABLE (map_grep
#  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
#  map_grep.cpp)
#TARGET_LINK_LIBRARIES (map_grep ${STAR_EXT_LIBS})

#ADD_EXECUTABLE (word_count
#  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
#  word_count.cpp)
#TARGET_LINK_LIBRARIES (word_count ${STAR_EXT_LIBS})
