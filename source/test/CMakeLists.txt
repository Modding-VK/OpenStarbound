INCLUDE_DIRECTORIES (
    ${STAR_EXTERN_INCLUDES}
    ${STAR_CORE_INCLUDES}
    ${STAR_BASE_INCLUDES}
    ${STAR_PLATFORM_INCLUDES}
    ${STAR_GAME_INCLUDES}
  )

# Add top-level test directory so  gtest-all.cc can find its own include file
INCLUDE_DIRECTORIES (.)

SET (star_core_tests_SOURCES
      gtest/gtest-all.cc

      core_tests_main.cpp
      StarUnixIoFault.cpp

      algorithm_test.cpp
      block_allocator_test.cpp
      blocks_along_line_test.cpp
      btree_database_crash_test.cpp
      btree_database_test.cpp
      btree_test.cpp
      byte_array_test.cpp
      clock_test.cpp
      color_test.cpp
      container_test.cpp
      encode_test.cpp
      StarFileSizeLimit.hpp
      file_replace_test.cpp
      file_test.cpp
      hash_test.cpp
      host_address_test.cpp
      ref_ptr_test.cpp
      json_test.cpp
      flat_hash_test.cpp
      formatted_json_test.cpp
      line_test.cpp
      lru_cache_test.cpp
      lua_test.cpp
      lua_json_test.cpp
      math_test.cpp
      multi_table_test.cpp
      net_states_test.cpp
      ordered_map_test.cpp
      ordered_set_test.cpp
      periodic_test.cpp
      poly_test.cpp
      random_test.cpp
      random_seed_test.cpp
      rect_test.cpp
      serialization_test.cpp
      sector_send_budget_test.cpp
      static_vector_test.cpp
      small_vector_test.cpp
      sha_test.cpp
      shell_parse.cpp
      string_test.cpp
      strong_typedef_test.cpp
      thread_test.cpp
      worker_pool_test.cpp
      variant_test.cpp
      vlq_test.cpp
    )
ADD_EXECUTABLE (core_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core>
  ${star_core_tests_SOURCES})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(core_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(core_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
IF(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  TARGET_COMPILE_DEFINITIONS(core_tests PRIVATE STAR_TEST_WRAP_IO)
  TARGET_LINK_OPTIONS(core_tests PRIVATE
    -Wl,--wrap=read
    -Wl,--wrap=write)
ENDIF()
ADD_TEST (NAME core_tests WORKING_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY} COMMAND ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/core_tests)

SET (star_game_tests_SOURCES
      gtest/gtest-all.cc

      game_tests_main.cpp

      StarTestUniverse.cpp
      assets_test.cpp
      function_test.cpp
      item_test.cpp
      root_test.cpp
      server_test.cpp
      spawn_test.cpp
      stat_test.cpp
      tile_array_test.cpp
      world_geometry_test.cpp
      universe_connection_test.cpp
      weather_domain_test.cpp
      weather_test.cpp
      world_performance_slow_object_test.cpp
      sector_wire_phase_test.cpp
      sector_component_schedule_test.cpp
      sector_cross_region_batch_test.cpp
    )
ADD_EXECUTABLE (game_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  ${star_game_tests_SOURCES})
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(game_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(game_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST (NAME game_tests WORKING_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY} COMMAND ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/game_tests)

SET_TESTS_PROPERTIES(core_tests PROPERTIES
                     LABELS "NoAssets")

# Links the game objects but never creates a Root, so it runs without assets.
ADD_EXECUTABLE(entity_map_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  gtest/gtest-all.cc
  core_tests_main.cpp
  entity_map_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(entity_map_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(entity_map_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME entity_map COMMAND $<TARGET_FILE:entity_map_tests>)
SET_TESTS_PROPERTIES(entity_map PROPERTIES LABELS "NoAssets" TIMEOUT 120)

# Saved-sector read and sector writes run on the WorldStorage disk thread.
ADD_EXECUTABLE(world_storage_disk_thread_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  gtest/gtest-all.cc
  core_tests_main.cpp
  StarWorldGenerationTestDirectory.hpp
  world_storage_disk_thread_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(world_storage_disk_thread_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(world_storage_disk_thread_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME world_storage_disk_thread COMMAND $<TARGET_FILE:world_storage_disk_thread_tests>)
SET_TESTS_PROPERTIES(world_storage_disk_thread PROPERTIES LABELS "NoAssets" TIMEOUT 120)

# Real WorldStorage and region threads under a Root with first-party fixture
# files, so it needs no installed game assets.
ADD_EXECUTABLE(logical_window_preview_toggle_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  gtest/gtest-all.cc
  core_tests_main.cpp
  StarWorldGenerationTestDirectory.hpp
  logical_window_preview_toggle_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(logical_window_preview_toggle_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(logical_window_preview_toggle_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME logical_window_preview_toggle COMMAND $<TARGET_FILE:logical_window_preview_toggle_tests>)
SET_TESTS_PROPERTIES(logical_window_preview_toggle PROPERTIES LABELS "NoAssets" TIMEOUT 120)

# Real WorldServer, world thread and region threads under the same kind of Root.
ADD_EXECUTABLE(logical_window_world_actions_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  gtest/gtest-all.cc
  core_tests_main.cpp
  StarLogicalWindowTestWorld.hpp
  StarWorldGenerationTestDirectory.hpp
  logical_window_world_actions_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(logical_window_world_actions_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(logical_window_world_actions_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME logical_window_world_actions COMMAND $<TARGET_FILE:logical_window_world_actions_tests>)
SET_TESTS_PROPERTIES(logical_window_world_actions PROPERTIES LABELS "NoAssets" TIMEOUT 120)

# world.setTemplate waits for sectors. These cases hang without the mutex and
# region-thread changes.
ADD_EXECUTABLE(logical_window_settemplate_wait_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  gtest/gtest-all.cc
  core_tests_main.cpp
  StarLogicalWindowTestWorld.hpp
  StarWorldGenerationTestDirectory.hpp
  logical_window_settemplate_wait_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(logical_window_settemplate_wait_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(logical_window_settemplate_wait_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME logical_window_settemplate_wait COMMAND $<TARGET_FILE:logical_window_settemplate_wait_tests>)
SET_TESTS_PROPERTIES(logical_window_settemplate_wait PROPERTIES LABELS "NoAssets" TIMEOUT 120)

# A running UniverseServer with local clients on the same fixture files.
ADD_EXECUTABLE(universe_world_locks_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  gtest/gtest-all.cc
  core_tests_main.cpp
  StarLogicalWindowTestWorld.hpp
  StarWorldGenerationTestDirectory.hpp
  universe_world_locks_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(universe_world_locks_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(universe_world_locks_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME universe_world_locks COMMAND $<TARGET_FILE:universe_world_locks_tests>)
SET_TESTS_PROPERTIES(universe_world_locks PROPERTIES LABELS "NoAssets" TIMEOUT 300)

# Ownership and geometry contracts must be runnable without game assets or a
# mutable game Root/World. The Assets lifecycle suite supplies a configuration-
# only RootBase host and temporary first-party files, not installed game assets.
ADD_EXECUTABLE(world_generation_contract_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarWorldRegionPartition.cpp
  ../game/StarLogicalWindow.cpp
  ../game/StarLogicalSectorRuntime.cpp
  ../game/StarLogicalGenerationMetrics.cpp
  ../game/StarWorldRegionOwner.cpp
  ../game/StarWorldRegionBorder.cpp
  ../game/StarWorldRegionRuntime.cpp
  ../game/StarWorldRegionLocalState.cpp
  ../game/StarWorldRegionCheckpoint.cpp
  ../game/StarWorldRegionAuthority.cpp
  ../game/StarWorldRegionThreadStub.cpp
  ../game/StarWorldGenerationDependency.cpp
  ../game/StarWorldGenerationExecutiveShadow.cpp
  ../game/StarWorldGenerationExecutivePriority.cpp
  ../game/StarWorldGenerationExecutiveMailbox.cpp
  ../game/StarWorldGenerationExecutiveScheduler.cpp
  ../game/StarWorldGenerationPreparedSector.cpp
  ../game/StarWorldGenerationLivePublishBridge.cpp
  ../game/StarWorldGenerationLivePublishFakeStorage.cpp
  ../game/StarWorldGenerationLivePublishWorldStorage.cpp
  ../game/StarWorldGenerationLivePublishDecodeGlue.cpp
  ../game/StarWorldGenerationPrivateComputeContext.cpp
  ../game/StarWorldGenerationH1ShadowAdoption.cpp
  ../game/StarWorldGenerationResourceGovernor.cpp
  ../game/StarWorldGenerationTasks.cpp
  ../game/StarWorldGenerationCompute.cpp
  ../game/StarWorldGenerationComputeGl.cpp
  ../game/StarWorldGenerationComputePublish.cpp
  ../game/StarWorldGenerationComputeAdmission.cpp
  ../game/StarWorldGenerationComputeSectorAdopt.cpp
  ../game/StarWorldGenerationComputeRendererShare.cpp
  ../game/StarWorldGenerationComputeBaseTilesMapping.cpp
  ../game/StarWorldGenerationComputeBaseTilesMaterialize.cpp
  ../game/StarWorldGenerationComputeServerTileMaterialize.cpp
  ../game/StarWorldGenerationComputeTransportCost.cpp
  ../game/StarWorldGenerationComputeSelectionQuery.cpp
  ../game/StarWorldGenerationComputeSectorThroughput.cpp
  ../game/StarWorldGenerationComputeLiveInstall.cpp
  ../game/StarWorldGenerationComputeRuntime.cpp
  ../game/StarWorldGenerationMemory.cpp
  ../game/StarWorldGenerationPreparedSector.cpp
  ../game/StarWorldGenerationLivePublishBridge.cpp
  ../game/StarLiquidTypes.cpp
  ../game/StarWorldGenerationBaseTiles.cpp
  ../game/StarWorldGenerationCandidateSequence.cpp
  ../game/StarWorldGenerationPlanetSnapshot.cpp
  ../game/StarWorldGenerationEffectBoundary.cpp
  ../game/StarWorldGenerationStreamingScenario.cpp
  ../game/StarWorldGenerationCustomTerrain.cpp
  ../game/StarTerrainSelector.cpp
  ../game/StarWorldGenerationBlockInfoStaticInputs.cpp
  ../game/StarWorldGenerationLookupReaders.cpp
  ../game/StarWorldGenerationLookupDefaults.cpp
  ../game/StarTileDamageState.cpp
  ../game/StarWorldTiles.cpp
  ../game/StarWorldGenerationMemoryEnvelope.cpp
  ../game/StarWorldGenerationMemoryEstimate.cpp
  ../game/StarBiomePlacementSampling.cpp
  ../game/StarBiomePlacementDefaults.cpp
  ../game/StarWorldRegionCoordinator.cpp
  ../game/StarWorldRegionCrossOp.cpp
  ../game/StarWorldRegionEntityHandoff.cpp
  ../game/StarWorldRegionRecovery.cpp
  ../game/StarWorldRegionOwner.cpp
  ../game/StarWorldRegionAuthority.cpp
  ../game/StarWorldRegionAuthoritativeOps.cpp
  ../game/StarWorldRegionBorder.cpp
  ../game/StarWorldRegionLocalState.cpp
  ../game/StarWorldRegionCheckpoint.cpp
  ../game/StarWorldRegionThreadStub.cpp
  ../game/StarWorldRegionLocalShadow.cpp
  # OT-479 / #319: RegionOwnerThreadOverlay used by world_region_local_shadow_test.
  ../game/StarWorldPerformance.cpp
  ../game/StarWorldRegionRuntime.cpp
  ../game/StarWorldRegionOpsLocalShadow.cpp
  ../game/StarWorldRegionFakeJournal.cpp
  ../game/StarWorldRegionFakeStorage.cpp
  ../game/StarWorldRegionOpsM75.cpp
  ../game/StarWorldRegionOpsM100.cpp
  ../game/StarWorldRegionPersistedConfig.cpp
  world_region_persisted_config_product_contract_stub.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  world_region_partition_test.cpp
  logical_window_runtime_test.cpp
  logical_template_pool_test.cpp
  logical_generation_metrics_test.cpp
  world_region_persisted_config_test.cpp
  world_region_owner_test.cpp
  world_region_border_test.cpp
  world_region_runtime_test.cpp
  world_region_local_state_test.cpp
  world_region_checkpoint_test.cpp
  world_region_authority_test.cpp
  world_region_thread_stub_test.cpp
  world_region_cross_op_test.cpp
  world_region_entity_handoff_test.cpp
  world_region_recovery_test.cpp
  world_region_authoritative_ops_test.cpp
  world_region_local_shadow_test.cpp
  world_region_m75_test.cpp
  world_region_m100_test.cpp
  world_region_storage_load_shadow_test.cpp
  world_region_interest_streaming_harness_test.cpp
  world_region_regional_snapshot_shadow_test.cpp
  world_region_fake_world_server_thread_test.cpp
  world_region_br05_vivo_test.cpp
  world_generation_prefetch_ws_vivo_test.cpp
  world_generation_prefetch_servertile_test.cpp
  world_generation_prefetch_l5_live_install_test.cpp
  world_generation_prefetch_l5_ws_glue_test.cpp
  world_generation_prefetch_l5_continuous_test.cpp
  world_generation_l5_ws_probe_contract_test.cpp
  world_region_ops_local_shadow_test.cpp
  world_region_ops_m75_test.cpp
  world_region_ops_m100_test.cpp
  world_generation_dependency_test.cpp
  world_generation_executive_shadow_test.cpp
  world_generation_executive_priority_test.cpp
  world_generation_executive_mailbox_test.cpp
  world_generation_executive_scheduler_test.cpp
  world_generation_prepared_sector_test.cpp
  world_generation_h1_prep_product_test.cpp
  world_generation_live_publish_bridge_test.cpp
  world_generation_live_publish_fakestorage_test.cpp
  world_generation_live_publish_ws_install_test.cpp
  world_generation_live_publish_runtime_wire_test.cpp
  world_generation_live_publish_decode_glue_test.cpp
  world_generation_private_compute_context_test.cpp
  world_generation_h1_m75_shadow_test.cpp
  world_generation_h1_m100_shadow_test.cpp
  world_generation_resource_governor_test.cpp
  world_generation_pass_test.cpp
  StarWorldGenerationPassHarness.hpp
  world_generation_placement_queue_test.cpp
  world_generation_candidate_sequence_test.cpp
  world_generation_planet_snapshot_test.cpp
  world_generation_effect_boundary_test.cpp
  world_generation_effect_call_site_test.cpp
  world_generation_streaming_scenario_test.cpp
  world_generation_a2_r1_wallclock_test.cpp
  world_generation_a2_r2_terrestrial_test.cpp
  world_generation_a2_r3_ttl_gq_test.cpp
  world_generation_a2_r4_fairness_gq_test.cpp
  world_generation_a2_r5_servertile_live_test.cpp
  world_generation_a2_r6_prepared_stream_test.cpp
  world_generation_a2_md01_vivo_test.cpp
  StarWorldGenerationStreamingPassDriver.hpp
  world_generation_tasks_test.cpp
  world_generation_compute_test.cpp
  world_generation_memory_test.cpp
  world_generation_memory_envelope_test.cpp
  world_generation_memory_admission_test.cpp
  world_generation_memory_batch_test.cpp
  world_generation_memory_retry_test.cpp
  world_generation_memory_capacity_test.cpp
  world_generation_product_revision_cache_test.cpp
  world_generation_h2_ttl_product_cache_test.cpp
  world_generation_prefetch_plan_test.cpp
  world_generation_region_demand_batch_test.cpp
  world_generation_decode_promotion_test.cpp
  world_generation_hardware_selection_test.cpp
  world_generation_delivery_metrics_test.cpp
  world_generation_execution_profile_test.cpp
  world_generation_scenario_matrix_test.cpp
  world_generation_scenario_campaign_test.cpp
  world_generation_scale_evidence_test.cpp
  world_generation_world_thread_scale_test.cpp
  world_generation_adoption_gates_test.cpp
  world_generation_h5_m50_contracts_test.cpp
  world_generation_h5_m75_contracts_test.cpp
  world_generation_h5_m100_contracts_test.cpp
  world_generation_h5_mod02_content_m25_test.cpp
  world_generation_h5_val_str_bridge_m25_test.cpp
  world_generation_h5_val_live_bridge_m25_test.cpp
  world_generation_h5_td01_l5_tracy_zones_cite_m25_test.cpp
  world_generation_h5_td02_diag_cite_delivery_bridge_m25_test.cpp
  world_generation_h5_td06_ep_tracy_corr_m25_test.cpp
  world_generation_h5_td_ep_s2_stdout_ep_corr_m25_test.cpp
  world_generation_h5_td_ep_s3_stdout_ep_tracy_triple_corr_m25_test.cpp
  world_generation_h5_td03_linux_tracy_diag_ci_m25_test.cpp
  world_generation_h5_td04_csvexport_cite_m25_test.cpp
  world_generation_equivalence_version_test.cpp
  world_generation_platform_matrix_test.cpp
  world_generation_h3_clang_ci_m25_test.cpp
  world_generation_scale_metrics_test.cpp
  world_generation_h2_m75_test.cpp
  world_generation_h2_m100_test.cpp
  world_generation_h2_streaming_prefetch_test.cpp
  world_generation_base_tile_liquid_test.cpp
  world_generation_cave_liquid_plan_test.cpp
  world_generation_finalize_plan_test.cpp
  world_generation_flora_spawn_plan_test.cpp
  world_generation_replace_biome_plan_test.cpp
  world_generation_tmx_static_product_test.cpp
  world_generation_tmx_static_decode_test.cpp
  world_generation_tmx_shadow_assets_test.cpp
  world_generation_tmx_root_assets_parity_test.cpp
  world_generation_tmx_shadow_cache_test.cpp
  world_generation_tmx_binding_plan_test.cpp
  world_generation_structure_command_plan_test.cpp
  world_generation_structure_batch_staging_test.cpp
  world_generation_publication_pass_test.cpp
  world_generation_prepared_sector_test.cpp
  world_generation_live_publish_bridge_test.cpp
  world_generation_publication_live_shadow_test.cpp
  world_generation_h3_m75_test.cpp
  world_generation_h3_m100_test.cpp
  world_generation_h3_livedeferred_sandbox_test.cpp
  world_generation_h3_os_ws_scratch_test.cpp
  world_generation_shadow_db_test.cpp
  world_generation_shadow_checkpoint_test.cpp
  world_generation_shadow_unload_test.cpp
  world_generation_shadow_packet_test.cpp
  world_generation_shadow_integration_test.cpp
  world_generation_base_tiles_test.cpp
  world_generation_block_info_test.cpp
  world_generation_custom_terrain_test.cpp
  world_generation_lookup_sources_test.cpp
  world_generation_lookup_readers_test.cpp
  byte_array_test.cpp
  random_seed_test.cpp
  perlin_lifecycle_test.cpp
  world_generation_selector_snapshot_test.cpp
  world_generation_selector_context_test.cpp
  world_generation_composite_context_test.cpp
  world_generation_sector_shadow_test.cpp
  world_generation_estimate_test.cpp
  world_generation_worker_cache_test.cpp
  world_generation_buffer_test.cpp
  world_generation_distribution_test.cpp
  world_generation_planning_storage_test.cpp
  world_generation_payload_test.cpp
  world_generation_temporary_test.cpp
  world_generation_container_storage_test.cpp
  world_generation_json_storage_test.cpp
  block_allocator_exception_test.cpp
  world_region_coordinator_test.cpp
  local_world_api_test.cpp
  regional_sim_p4_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(world_generation_contract_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
  TARGET_COMPILE_DEFINITIONS(world_generation_contract_tests PRIVATE STAR_ENABLE_TRACY)
ELSE()
  TARGET_LINK_LIBRARIES(world_generation_contract_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
# Keep the value-only world-region checks independently diagnosable in CI. A
# Tracy client issue in one executable must identify its GTest suite and must
# not consume the entire Actions job timeout.
FOREACH(world_region_test_suite
    WorldRegionPartitionTest
    LogicalWindowRuntimeTest
    LogicalTemplatePoolTest
    LogicalGenerationMetricsTest
    WorldRegionOwnerTest
    WorldRegionBorderTest
    WorldRegionRuntimeTest
    WorldRegionLocalStateTest
    WorldRegionCheckpointTest
    WorldRegionAuthorityTest
    WorldRegionThreadStubTest
    WorldRegionLocalShadowTest
    WorldRegionM75Test
    WorldRegionM100Test
    WorldRegionPersistedConfigTest
    WorldGenerationDependencyTest
    WorldGenerationExecutiveShadowTest
    WorldGenerationExecutivePriorityTest
    WorldGenerationExecutiveMailboxTest
    WorldGenerationExecutiveSchedulerTest
    WorldGenerationPreparedSectorTest
    H1PrepProductTest
    WorldGenerationLivePublishBridgeTest
    WorldGenerationLivePublishFakeStorageTest
    WorldGenerationLivePublishWsInstallTest
    WorldGenerationLivePublishDecodeGlueTest
    WorldGenerationPrivateComputeContextTest
    WorldGenerationH1M75ShadowTest
    WorldGenerationH1M100ShadowTest
    WorldGenerationResourceGovernorTest
    WorldGenerationPassTest
    WorldGenerationPublicationLiveShadowTest
    WorldGenerationH3M75Test
    WorldGenerationH3M100Test
    WorldGenerationTmxBindingPlanTest
    WorldGenerationStructureCommandPlanTest
    WorldGenerationStructureBatchStagingTest
    # MD06-PASS-BUDGET · OT-209 FOREACH wire · DenseUint32 OFF
    WorldGenerationPublicationPassTest
    WorldGenerationH3LiveDeferredSandboxTest
    WorldGenerationH3OsWsScratchTest
    WorldGenerationPlacementQueueTest
    WorldGenerationCandidateSequenceTest
    WorldGenerationEffectBoundaryTest
    WorldGenerationEffectCallSiteTest
    WorldGenerationStreamingScenarioTest
    WorldGenerationA2R3TtlGqTest
    WorldGenerationA2R4FairnessGqTest
    WorldGenerationA2R5ServerTileLiveTest
    WorldGenerationA2R6PreparedStreamTest
    WorldGenerationTasksTest
    WorldGenerationComputeTest
    WorldGenerationMemoryTest
    WorldGenerationMemoryEnvelopeTest
    WorldGenerationMemoryAdmissionTest
    WorldGenerationMemoryBatchTest
    WorldGenerationMemoryRetryTest
    WorldGenerationMemoryCapacityTest
    WorldGenerationProductRevisionCacheTest
    WorldGenerationH2TtlProductCacheTest
    WorldGenerationPrefetchPlanTest
    WorldGenerationRegionDemandBatchTest
    WorldGenerationDecodePromotionTest
    WorldGenerationHardwareSelectionTest
    WorldGenerationDeliveryMetricsTest
    WorldGenerationExecutionProfileTest
    WorldGenerationScenarioMatrixTest
    WorldGenerationScenarioCampaignTest
    WorldGenerationScaleEvidenceTest
    WorldGenerationWorldThreadScaleTest
    WorldGenerationAdoptionGatesTest
    WorldGenerationH5M50ContractsTest
    WorldGenerationH5M75ContractsTest
    WorldGenerationH5M100ContractsTest
    WorldGenerationH5Mod02ContentM25Test
    WorldGenerationH5ValStrBridgeM25Test
    WorldGenerationH5ValLiveBridgeM25Test
    WorldGenerationH5Td01L5TracyZonesCiteM25Test
    WorldGenerationH5Td02DiagCiteDeliveryBridgeM25Test
    WorldGenerationH5Td06EpTracyCorrM25Test
    WorldGenerationH5TdEpS2StdoutEpCorrM25Test
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test
    WorldGenerationH5Td03LinuxTracyDiagCiM25Test
    WorldGenerationH5Td04CsvExportCiteM25Test
    WorldGenerationEquivalenceVersionTest
    WorldGenerationPlatformMatrixTest
    WorldGenerationH3ClangCiM25Test
    WorldGenerationScaleMetricsTest
    WorldGenerationH2M75Test
    WorldGenerationH2M100Test
    WorldGenerationH2StreamingPrefetchTest
    WorldGenerationBaseTileLiquidTest
    WorldGenerationBaseTilesTest
    WorldGenerationBlockInfoTest
    WorldGenerationCustomTerrainTest
    WorldGenerationBlockInfoStaticInputsTest
    WorldGenerationBaseTileInputsTest
    WorldGenerationBaseTileObservationTest
    WorldGenerationBaseTileLookupContextTest
    WorldGenerationSourceVersionTest
    WorldGenerationLookupSourcesTest
    WorldGenerationLookupReadersTest
    WorldGenerationAssetsLifecycleTest
    ByteArrayTest
    AutomaticRandomSeedTest
    PerlinLifecycleTest
    WorldGenerationSelectorSnapshotTest
    WorldGenerationSelectorContextTest
    WorldGenerationDefaultInitializationAuditTest
    WorldGenerationCompositeContextTest
    WorldGenerationEstimateTest
    WorldGenerationWorkerCacheTest
    WorldGenerationBufferTest
    WorldGenerationDistributionTest
    WorldGenerationPlanningStorageTest
    WorldGenerationPayloadTest
    WorldGenerationTemporaryTest
    WorldGenerationContainerStorageTest
    WorldGenerationJsonStorageTest
    WorldGenerationVariantJsonTest
    BlockAllocatorExceptionTest
    WorldRegionCoordinatorTest
    WorldRegionCrossOpTest
    WorldRegionEntityHandoffTest
    WorldRegionRecoveryTest
    WorldRegionAuthoritativeOpsTest
    WorldRegionOpsLocalShadowTest
    WorldRegionOpsM75Test
    WorldRegionOpsM100Test
    WorldRegionBr05VivoTest
    WorldRegionObservationTest
    LocalWorldApiTest
    RegionalSimP4Test)
  ADD_TEST(NAME world_generation_contract_${world_region_test_suite}
    COMMAND $<TARGET_FILE:world_generation_contract_tests>
      --gtest_filter=${world_region_test_suite}.*)
  SET_TESTS_PROPERTIES(world_generation_contract_${world_region_test_suite}
    PROPERTIES LABELS "NoAssets" TIMEOUT 120)
ENDFOREACH()

# Ship and custom world updates from server to client save files, and the state
# files of the server and the client. The Root uses
# first-party fixture files, so it needs no installed game assets.
ADD_EXECUTABLE(client_world_chunks_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  gtest/gtest-all.cc
  core_tests_main.cpp
  StarFileSizeLimit.hpp
  StarWorldGenerationTestDirectory.hpp
  StarTestLockedFile.hpp
  StarUnixIoFault.cpp
  client_world_chunks_test.cpp
  unsaved_files_test.cpp
  world_chunks_update_failure_test.cpp
  state_file_test.cpp
  world_file_open_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(client_world_chunks_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(client_world_chunks_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
IF(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  TARGET_COMPILE_DEFINITIONS(client_world_chunks_tests PRIVATE STAR_TEST_WRAP_IO)
  TARGET_LINK_OPTIONS(client_world_chunks_tests PRIVATE
    -Wl,--wrap=read
    -Wl,--wrap=write)
ENDIF()
ADD_TEST(NAME client_world_chunks COMMAND $<TARGET_FILE:client_world_chunks_tests>)
SET_TESTS_PROPERTIES(client_world_chunks PROPERTIES LABELS "NoAssets" TIMEOUT 120)

# Extra 1 S0 — Sector heat map flag/toggle (NoAssets; ¬sampling when OFF).
ADD_EXECUTABLE(sector_heat_map_extra_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorHeatMapExtra.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_heat_map_extra_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_heat_map_extra_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_heat_map_extra_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_heat_map_extra
  COMMAND $<TARGET_FILE:sector_heat_map_extra_tests>
    --gtest_filter=SectorHeatMapExtraTest.*)
SET_TESTS_PROPERTIES(sector_heat_map_extra PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring/Objects — etapa 4 Object M2 tick plan (NoAssets; ¬WorldServer).
ADD_EXECUTABLE(sector_object_tick_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorObjectTick.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_object_tick_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_object_tick_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_object_tick_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_object_tick
  COMMAND $<TARGET_FILE:sector_object_tick_tests>
    --gtest_filter=SectorObjectTickTest.*)
SET_TESTS_PROPERTIES(sector_object_tick PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring/Objects — etapa 5 node level read (NoAssets).
ADD_EXECUTABLE(sector_node_read_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorNodeRead.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_node_read_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_node_read_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_node_read_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_node_read
  COMMAND $<TARGET_FILE:sector_node_read_tests>
    --gtest_filter=SectorNodeReadTest.*)
SET_TESTS_PROPERTIES(sector_node_read PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# OT-502 A — late-output dirty marking + re-pass vs #331 seed (NoAssets).
ADD_EXECUTABLE(sector_late_output_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorLateOutput.cpp
  ../game/StarSectorNodeRead.cpp
  ../game/StarSectorWirePhase.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_late_output_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_late_output_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_late_output_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_late_output
  COMMAND $<TARGET_FILE:sector_late_output_tests>
    --gtest_filter=SectorLateOutputTest.*)
SET_TESTS_PROPERTIES(sector_late_output PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring/Objects — etapa 5b spawn intent queue (NoAssets).
ADD_EXECUTABLE(sector_spawn_intent_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorObjectTick.cpp
  ../game/StarSectorSpawnIntent.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_spawn_intent_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_spawn_intent_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_spawn_intent_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_spawn_intent
  COMMAND $<TARGET_FILE:sector_spawn_intent_tests>
    --gtest_filter=SectorSpawnIntentTest.*)
SET_TESTS_PROPERTIES(sector_spawn_intent PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring/Objects — etapa 6 wire binding helpers (NoAssets).
ADD_EXECUTABLE(sector_wire_binding_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorObjectTick.cpp
  ../game/StarSectorWireMutate.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_wire_binding_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_wire_binding_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_wire_binding_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_wire_binding
  COMMAND $<TARGET_FILE:sector_wire_binding_tests>
    --gtest_filter=SectorWireBindingTest.*)
SET_TESTS_PROPERTIES(sector_wire_binding PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring/Objects — etapa 12 admission + W-admit-2 harness (NoAssets).
ADD_EXECUTABLE(sector_admission_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorObjectTick.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_admission_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_admission_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_admission_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_admission_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../game/interfaces)
TARGET_COMPILE_DEFINITIONS(sector_admission_tests PRIVATE
  SECTOR_MOD_LOAD_GRAPH="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/sector_mod_load/graph.json")
ADD_TEST(NAME sector_admission
  COMMAND $<TARGET_FILE:sector_admission_tests>
    --gtest_filter=SectorAdmissionTest.*)
SET_TESTS_PROPERTIES(sector_admission PROPERTIES LABELS "NoAssets" TIMEOUT 60)
# Wiring Objects etapa 7 — SectorCall pure routing (NoAssets).
ADD_EXECUTABLE(sector_call_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorCall.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_call_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_call_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_call_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_call_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../game)
ADD_TEST(NAME sector_call
  COMMAND $<TARGET_FILE:sector_call_tests>
    --gtest_filter=SectorCallTest.*)
SET_TESTS_PROPERTIES(sector_call PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring Objects W-msg — SectorMsgBinding route gate (NoAssets; Cap KEEP off).
ADD_EXECUTABLE(sector_msg_binding_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorCall.cpp
  ../game/StarSectorMsgBinding.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_msg_binding_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_msg_binding_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_msg_binding_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_msg_binding_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../game)
ADD_TEST(NAME sector_msg_binding
  COMMAND $<TARGET_FILE:sector_msg_binding_tests>
    --gtest_filter=SectorMsgBindingTest.*)
SET_TESTS_PROPERTIES(sector_msg_binding PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring Objects etapa 8 — SectorCensus publish/query (NoAssets).
ADD_EXECUTABLE(sector_census_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorCensus.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_census_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_census_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_census_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_census_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_census
  COMMAND $<TARGET_FILE:sector_census_tests>
    --gtest_filter=SectorCensusTest.*)
SET_TESTS_PROPERTIES(sector_census PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# W-census-binder — pointer swap N-1 / publish barrier (NoAssets; Cap KEEP off; ¬WorldServer).
ADD_EXECUTABLE(sector_census_binder_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorCensus.cpp
  ../game/StarSectorCensusBinder.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_census_binder_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_census_binder_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_census_binder_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_census_binder_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_census_binder
  COMMAND $<TARGET_FILE:sector_census_binder_tests>
    --gtest_filter=SectorCensusBinderTest.*)
SET_TESTS_PROPERTIES(sector_census_binder PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# W-agenda-binder — schedule → FaseA wave (NoAssets; Cap KEEP off; ¬WorldServer).
ADD_EXECUTABLE(sector_agenda_binder_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorCall.cpp
  ../game/StarSectorComponentSchedule.cpp
  ../game/StarSectorStepDriver.cpp
  ../game/StarSectorAgendaBinder.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_agenda_binder_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_agenda_binder_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_agenda_binder_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_agenda_binder_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_agenda_binder
  COMMAND $<TARGET_FILE:sector_agenda_binder_tests>
    --gtest_filter=SectorAgendaBinderTest.*)
SET_TESTS_PROPERTIES(sector_agenda_binder PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# W-lote-binder — OutboxDump → applyBatch (NoAssets; Cap KEEP off; ¬WorldServer).
ADD_EXECUTABLE(sector_batch_binder_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorCall.cpp
  ../game/StarSectorCrossRegionBatch.cpp
  ../game/StarSectorStepDriver.cpp
  ../game/StarSectorBatchBinder.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_batch_binder_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_batch_binder_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_batch_binder_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_batch_binder_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_batch_binder
  COMMAND $<TARGET_FILE:sector_batch_binder_tests>
    --gtest_filter=SectorBatchBinderTest.*)
SET_TESTS_PROPERTIES(sector_batch_binder PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# F5c softprep DRAFT — ObjectTick binder scripts hook (NoAssets; ¬StarObject.cpp · ¬WS · ¬2x2 harness).
ADD_EXECUTABLE(sector_object_tick_binder_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorObjectTick.cpp
  ../game/StarSectorObjectTickBinder.cpp
  ../game/StarSectorNodeRead.cpp
  ../game/StarSectorStepDriver.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_object_tick_binder_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_object_tick_binder_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_object_tick_binder_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_object_tick_binder_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_object_tick_binder
  COMMAND $<TARGET_FILE:sector_object_tick_binder_tests>
    --gtest_filter=SectorObjectTickBinderTest.*)
SET_TESTS_PROPERTIES(sector_object_tick_binder PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# F5d / W-call-binder — SectorCall/msg drain on owner step (NoAssets; Cap KEEP; ¬WorldServer).
ADD_EXECUTABLE(sector_call_binder_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorCall.cpp
  ../game/StarSectorMsgBinding.cpp
  ../game/StarSectorStepDriver.cpp
  ../game/StarSectorCallBinder.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_call_binder_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_call_binder_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_call_binder_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_call_binder_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_call_binder
  COMMAND $<TARGET_FILE:sector_call_binder_tests>
    --gtest_filter=SectorCallBinderTest.*)
SET_TESTS_PROPERTIES(sector_call_binder PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# ≥10 ladder — admit vivo carga→create owner (NoAssets; ¬WS; Cap KEEP dual).
ADD_EXECUTABLE(sector_admit_vivo_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarWorldRegionPartition.cpp
  ../game/StarWorldRegionOwner.cpp
  ../game/StarWorldRegionBorder.cpp
  ../game/StarWorldRegionLocalState.cpp
  ../game/StarWorldRegionCheckpoint.cpp
  ../game/StarWorldRegionAuthority.cpp
  ../game/StarWorldRegionThreadStub.cpp
  ../game/StarWorldRegionLocalShadow.cpp
  ../game/StarWorldRegionFakeJournal.cpp
  ../game/StarWorldRegionFakeStorage.cpp
  ../game/StarWorldRegionRuntime.cpp
  ../game/StarSectorObjectTick.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_admit_vivo_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_admit_vivo_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_admit_vivo_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_admit_vivo_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../game/interfaces
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_admit_vivo
  COMMAND $<TARGET_FILE:sector_admit_vivo_tests>
    --gtest_filter=SectorAdmitVivoTest.*)
SET_TESTS_PROPERTIES(sector_admit_vivo PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# OT-456 / F4 / F5 — sector-thread harness + product LocalShadow hooks (NoAssets; Cap KEEP).
ADD_EXECUTABLE(sector_thread_2x2_harness_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarWorldRegionPartition.cpp
  ../game/StarWorldRegionOwner.cpp
  ../game/StarWorldRegionBorder.cpp
  ../game/StarWorldRegionLocalState.cpp
  ../game/StarWorldRegionCheckpoint.cpp
  ../game/StarWorldRegionAuthority.cpp
  ../game/StarWorldRegionThreadStub.cpp
  ../game/StarWorldRegionLocalShadow.cpp
  ../game/StarWorldRegionFakeJournal.cpp
  ../game/StarWorldRegionFakeStorage.cpp
  ../game/StarWorldRegionRuntime.cpp
  ../game/StarSectorCall.cpp
  ../game/StarSectorComponentSchedule.cpp
  ../game/StarSectorStepDriver.cpp
  ../game/StarSectorAgendaBinder.cpp
  ../game/StarSectorCrossRegionBatch.cpp
  ../game/StarSectorBatchBinder.cpp
  ../game/StarSectorObjectTick.cpp
  ../game/StarSectorCensus.cpp
  ../game/StarSectorCensusBinder.cpp
  ../game/StarSectorWireMutate.cpp
  ../game/StarSectorSpawnIntent.cpp
  ../game/StarSectorWirePhase.cpp
  ../game/StarSectorWirePeer.cpp
  ../game/StarSectorWireBorder.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_thread_2x2_harness_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_thread_2x2_harness_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_thread_2x2_harness_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_thread_2x2_harness_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../game/interfaces
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_thread_2x2_harness
  COMMAND $<TARGET_FILE:sector_thread_2x2_harness_tests>
    --gtest_filter=SectorThread2x2HarnessTest.*)
SET_TESTS_PROPERTIES(sector_thread_2x2_harness PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# ≥11 skip/partition + ≥13 residual heat on LocalShadow owner (NoAssets; ¬WS; ¬etapa12).
ADD_EXECUTABLE(sector_ge11_ge13_owner_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarWorldRegionPartition.cpp
  ../game/StarWorldRegionOwner.cpp
  ../game/StarWorldRegionBorder.cpp
  ../game/StarWorldRegionLocalState.cpp
  ../game/StarWorldRegionCheckpoint.cpp
  ../game/StarWorldRegionAuthority.cpp
  ../game/StarWorldRegionThreadStub.cpp
  ../game/StarWorldRegionLocalShadow.cpp
  ../game/StarWorldRegionFakeJournal.cpp
  ../game/StarWorldRegionFakeStorage.cpp
  ../game/StarWorldRegionRuntime.cpp
  ../game/StarSectorStepDriver.cpp
  ../game/StarSectorObjectTick.cpp
  ../game/StarSectorHeatMapExtra.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_ge11_ge13_owner_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_ge11_ge13_owner_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_ge11_ge13_owner_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_ge11_ge13_owner_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../game/interfaces
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_ge11_ge13_owner
  COMMAND $<TARGET_FILE:sector_ge11_ge13_owner_tests>
    --gtest_filter=SectorGe11Ge13OwnerTest.*)
SET_TESTS_PROPERTIES(sector_ge11_ge13_owner PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Etapa 12 — admitOpen vivo harness prove (NoAssets; ¬WS; dual Cap KEEP; path-free vs A3).
ADD_EXECUTABLE(sector_etapa12_admit_vivo_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarWorldRegionPartition.cpp
  ../game/StarWorldRegionOwner.cpp
  ../game/StarWorldRegionBorder.cpp
  ../game/StarWorldRegionLocalState.cpp
  ../game/StarWorldRegionCheckpoint.cpp
  ../game/StarWorldRegionAuthority.cpp
  ../game/StarWorldRegionThreadStub.cpp
  ../game/StarWorldRegionLocalShadow.cpp
  ../game/StarWorldRegionFakeJournal.cpp
  ../game/StarWorldRegionFakeStorage.cpp
  ../game/StarWorldRegionRuntime.cpp
  ../game/StarSectorStepDriver.cpp
  ../game/StarSectorObjectTick.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_etapa12_admit_vivo_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_etapa12_admit_vivo_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_etapa12_admit_vivo_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_etapa12_admit_vivo_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../game/interfaces
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_etapa12_admit_vivo
  COMMAND $<TARGET_FILE:sector_etapa12_admit_vivo_tests>
    --gtest_filter=SectorEtapa12AdmitVivoTest.*)
SET_TESTS_PROPERTIES(sector_etapa12_admit_vivo PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Objects path-vivo tipFIRE plate — JSON gates Cap KEEP + LocalShadow handoff (NoAssets).
ADD_EXECUTABLE(sector_objects_vivo_tipfire_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarWorldRegionPartition.cpp
  ../game/StarWorldRegionOwner.cpp
  ../game/StarWorldRegionBorder.cpp
  ../game/StarWorldRegionLocalState.cpp
  ../game/StarWorldRegionCheckpoint.cpp
  ../game/StarWorldRegionAuthority.cpp
  ../game/StarWorldRegionThreadStub.cpp
  ../game/StarWorldRegionLocalShadow.cpp
  ../game/StarWorldRegionFakeJournal.cpp
  ../game/StarWorldRegionFakeStorage.cpp
  ../game/StarWorldRegionRuntime.cpp
  ../game/StarSectorObjectTick.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_objects_vivo_tipfire_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_objects_vivo_tipfire_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_objects_vivo_tipfire_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_objects_vivo_tipfire_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../game/interfaces
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
ADD_TEST(NAME sector_objects_vivo_tipfire
  COMMAND $<TARGET_FILE:sector_objects_vivo_tipfire_tests>
    --gtest_filter=SectorObjectsVivoTipfireTest.*)
SET_TESTS_PROPERTIES(sector_objects_vivo_tipfire PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# W-driver — SectorStepDriver closed order (NoAssets; ¬WorldServer; Cap KEEP off).
ADD_EXECUTABLE(sector_step_driver_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorStepDriver.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_step_driver_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_step_driver_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_step_driver_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_step_driver_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../game)
ADD_TEST(NAME sector_step_driver
  COMMAND $<TARGET_FILE:sector_step_driver_tests>
    --gtest_filter=SectorStepDriver.*)
SET_TESTS_PROPERTIES(sector_step_driver PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Etapa 13 — sector phase heat API (NoAssets; OFF by default; ¬WorldServer).
ADD_EXECUTABLE(sector_heat_wire_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorHeatMapExtra.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_heat_wire_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_heat_wire_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_heat_wire_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_heat_wire
  COMMAND $<TARGET_FILE:sector_heat_wire_tests>
    --gtest_filter=SectorHeatWireTest.*)
SET_TESTS_PROPERTIES(sector_heat_wire PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Etapa 3 — SectorWireBorder decide / interest TTL (NoAssets; pure; ¬W-st).
ADD_EXECUTABLE(sector_wire_border_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorWireBorder.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_wire_border_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_wire_border_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_wire_border_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_wire_border
  COMMAND $<TARGET_FILE:sector_wire_border_tests>
    --gtest_filter=SectorWireBorderTest.*)
SET_TESTS_PROPERTIES(sector_wire_border PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Etapa 3b — WirePeer index/fill (NoAssets; includes border; ¬Object/atTile).
ADD_EXECUTABLE(sector_wire_peer_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorWireBorder.cpp
  ../game/StarSectorWirePeer.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_wire_peer_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_wire_peer_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_wire_peer_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_wire_peer
  COMMAND $<TARGET_FILE:sector_wire_peer_tests>
    --gtest_filter=SectorWirePeerTest.*)
SET_TESTS_PROPERTIES(sector_wire_peer PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring Objects Etapa 1 — SectorWireLedger pure observation (NoAssets).
ADD_EXECUTABLE(sector_wire_ledger_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorWireLedger.cpp
  ../game/StarWiring.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_wire_ledger_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_wire_ledger_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_wire_ledger_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_wire_ledger
  COMMAND $<TARGET_FILE:sector_wire_ledger_tests>
    --gtest_filter=SectorWireLedgerTest.*)
SET_TESTS_PROPERTIES(sector_wire_ledger PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# OT-527 — destroy WireEntity clears reciprocal peer links (NoAssets; header-only).
ADD_EXECUTABLE(sector_wire_destroy_disconnect_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarWiring.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_wire_destroy_disconnect_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_wire_destroy_disconnect_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_wire_destroy_disconnect_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_wire_destroy_disconnect
  COMMAND $<TARGET_FILE:sector_wire_destroy_disconnect_tests>
    --gtest_filter=SectorWireDestroyDisconnectTest.*)
SET_TESTS_PROPERTIES(sector_wire_destroy_disconnect PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# OT-528 — processExcluding same-thread bridge (NoAssets doubles).
ADD_EXECUTABLE(sector_wire_excluding_bridge_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarWiring.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_wire_excluding_bridge_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_wire_excluding_bridge_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_wire_excluding_bridge_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_wire_excluding_bridge
  COMMAND $<TARGET_FILE:sector_wire_excluding_bridge_tests>
    --gtest_filter=SectorWireExcludingBridgeTest.*)
SET_TESTS_PROPERTIES(sector_wire_excluding_bridge PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring Objects Etapa 14 — Cap KEEP / modo off oracle (NoAssets; exclusive path).
ADD_EXECUTABLE(sector_runtime_keep_oracle_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorWireLedger.cpp
  ../game/StarWiring.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_runtime_keep_oracle_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_runtime_keep_oracle_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_runtime_keep_oracle_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME sector_runtime_keep_oracle
  COMMAND $<TARGET_FILE:sector_runtime_keep_oracle_tests>
    --gtest_filter=SectorRuntimeKeepOracleTest.*)
SET_TESTS_PROPERTIES(sector_runtime_keep_oracle PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Wiring Objects etapa 11 — fixture de carga (NoAssets; compõe 7+8 + doubles 2/9/10).
# F5g dual Cap KEEP: also links StarSectorObjectTick for packaged admission/handoff defaults.
ADD_EXECUTABLE(sector_mod_load_fixture_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarSectorCall.cpp
  ../game/StarSectorCensus.cpp
  ../game/StarSectorObjectTick.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  sector_mod_load_fixture_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(sector_mod_load_fixture_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(sector_mod_load_fixture_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
TARGET_INCLUDE_DIRECTORIES(sector_mod_load_fixture_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../base)
TARGET_COMPILE_DEFINITIONS(sector_mod_load_fixture_tests PRIVATE
  SECTOR_MOD_LOAD_GRAPH="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/sector_mod_load/graph.json")
ADD_TEST(NAME sector_mod_load_fixture
  COMMAND $<TARGET_FILE:sector_mod_load_fixture_tests>
    --gtest_filter=SectorModLoadFixtureTest.*)
SET_TESTS_PROPERTIES(sector_mod_load_fixture PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Extra 8 — Google OAuth URL keeps '&' query params; opener receives the full string.
ADD_EXECUTABLE(cloud_oauth_open_url_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core>
  ../game/StarCloudOAuthPkce.cpp
  ../application/StarDesktopUrlDispatch.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  cloud_oauth_open_url_test.cpp)
TARGET_INCLUDE_DIRECTORIES(cloud_oauth_open_url_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game
  ${CMAKE_CURRENT_SOURCE_DIR}/../application)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(cloud_oauth_open_url_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(cloud_oauth_open_url_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME cloud_oauth_open_url
  COMMAND $<TARGET_FILE:cloud_oauth_open_url_tests>
    --gtest_filter=CloudOAuthOpenUrlTest.*)
SET_TESTS_PROPERTIES(cloud_oauth_open_url PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Extra 5 — Gamepad deadzone/aim helpers (NoAssets; OFF by default).
# Links Root::singletonPtr/configuration stubs — does not pull star_game/Root.
ADD_EXECUTABLE(gamepad_extra_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarGamepadExtra.cpp
  gamepad_extra_root_stub.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  gamepad_extra_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(gamepad_extra_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(gamepad_extra_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME gamepad_extra
  COMMAND $<TARGET_FILE:gamepad_extra_tests>
    --gtest_filter=GamepadExtraTest.*)
SET_TESTS_PROPERTIES(gamepad_extra PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Extra5 — controller Map glyphs catalog + Steam Deck sheet (NoAssets; OT-522).
ADD_EXECUTABLE(controller_map_extra_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarControllerMapExtra.cpp
  ../game/StarGamepadExtra.cpp
  gamepad_extra_root_stub.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  controller_map_extra_test.cpp)
TARGET_INCLUDE_DIRECTORIES(controller_map_extra_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../game)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(controller_map_extra_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(controller_map_extra_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME controller_map_extra
  COMMAND $<TARGET_FILE:controller_map_extra_tests>
    --gtest_filter=ControllerMapExtraTest.*)
SET_TESTS_PROPERTIES(controller_map_extra PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Extra 3 — Chat command autocomplete privilege filter (NoAssets).
ADD_EXECUTABLE(chat_command_autocomplete_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../frontend/StarChatCommandAutocomplete.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  chat_command_autocomplete_test.cpp)
# test/ is configured before STAR_FRONTEND_INCLUDES is set in source/CMakeLists.txt.
TARGET_INCLUDE_DIRECTORIES(chat_command_autocomplete_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../frontend)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(chat_command_autocomplete_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(chat_command_autocomplete_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME chat_command_autocomplete
  COMMAND $<TARGET_FILE:chat_command_autocomplete_tests>
    --gtest_filter=ChatCommandAutocompleteTest.*)
SET_TESTS_PROPERTIES(chat_command_autocomplete PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Admin /noclip speed parser (NoAssets).
ADD_EXECUTABLE(noclip_speed_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core>
  gtest/gtest-all.cc
  core_tests_main.cpp
  noclip_speed_test.cpp)
TARGET_INCLUDE_DIRECTORIES(noclip_speed_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../game ${CMAKE_CURRENT_SOURCE_DIR}/../core)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(noclip_speed_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(noclip_speed_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME noclip_speed
  COMMAND $<TARGET_FILE:noclip_speed_tests>
    --gtest_filter=NoclipSpeedTest.*)
SET_TESTS_PROPERTIES(noclip_speed PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Gamepad focus must be dropped before navigation uses a released widget (NoAssets).
ADD_EXECUTABLE(gamepad_focus_release_tests
  gtest/gtest-all.cc
  core_tests_main.cpp
  gamepad_focus_release_test.cpp)
TARGET_INCLUDE_DIRECTORIES(gamepad_focus_release_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../frontend)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(gamepad_focus_release_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(gamepad_focus_release_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME gamepad_focus_release
  COMMAND $<TARGET_FILE:gamepad_focus_release_tests>
    --gtest_filter=GamepadFocusReleaseTest.*)
SET_TESTS_PROPERTIES(gamepad_focus_release PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Extra Extras — worldThreading list/checkbox helpers (NoAssets).
ADD_EXECUTABLE(world_threading_extras_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core>
  gtest/gtest-all.cc
  core_tests_main.cpp
  world_threading_extras_test.cpp)
TARGET_INCLUDE_DIRECTORIES(world_threading_extras_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../frontend)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(world_threading_extras_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(world_threading_extras_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME world_threading_extras
  COMMAND $<TARGET_FILE:world_threading_extras_tests>
    --gtest_filter=WorldThreadingExtrasTest.*)
SET_TESTS_PROPERTIES(world_threading_extras PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Slice 2: pure SectorThreadTerrain budget from performanceMode and core count.
ADD_EXECUTABLE(logical_sector_performance_budget_tests
  $<TARGET_OBJECTS:star_extern>
  gtest/gtest-all.cc
  core_tests_main.cpp
  logical_sector_performance_budget_test.cpp)
TARGET_INCLUDE_DIRECTORIES(logical_sector_performance_budget_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../game)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(logical_sector_performance_budget_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(logical_sector_performance_budget_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME logical_sector_performance_budget
  COMMAND $<TARGET_FILE:logical_sector_performance_budget_tests>
    --gtest_filter=LogicalSectorPerformanceBudgetTest.*)
SET_TESTS_PROPERTIES(logical_sector_performance_budget PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Real WorldServer and region threads on first-party fixture files.
ADD_EXECUTABLE(logical_window_sector_table_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  gtest/gtest-all.cc
  core_tests_main.cpp
  StarLogicalWindowTestWorld.hpp
  StarWorldGenerationTestDirectory.hpp
  logical_window_sector_table_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(logical_window_sector_table_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(logical_window_sector_table_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME logical_window_sector_table COMMAND $<TARGET_FILE:logical_window_sector_table_tests>)
SET_TESTS_PROPERTIES(logical_window_sector_table PROPERTIES LABELS "NoAssets" TIMEOUT 120)

# Terraforming with the logical window preview.
ADD_EXECUTABLE(logical_window_terraform_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base> $<TARGET_OBJECTS:star_game>
  gtest/gtest-all.cc
  core_tests_main.cpp
  StarLogicalWindowTestWorld.hpp
  StarWorldGenerationTestDirectory.hpp
  logical_window_terraform_test.cpp)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(logical_window_terraform_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(logical_window_terraform_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME logical_window_terraform COMMAND $<TARGET_FILE:logical_window_terraform_tests>)
SET_TESTS_PROPERTIES(logical_window_terraform PROPERTIES LABELS "NoAssets" TIMEOUT 300)

# Extra 4 — Agent UI ids/protocol (NoAssets; H4 inventory scheme + MCP bridge).
# Protocol-only TU (StarAgentUi.cpp); widget walk lives in StarAgentUiWidgets.cpp.
ADD_EXECUTABLE(agent_ui_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../frontend/StarAgentUi.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  agent_ui_test.cpp)
TARGET_INCLUDE_DIRECTORIES(agent_ui_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../frontend)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(agent_ui_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(agent_ui_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME agent_ui
  COMMAND $<TARGET_FILE:agent_ui_tests>
    --gtest_filter=AgentUiTest.*)
SET_TESTS_PROPERTIES(agent_ui PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Extra 5 / OT-404 — contiguous ActionBar custom index cycle (NoAssets header math).
ADD_EXECUTABLE(actionbar_cycle_tests
  $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
  ../game/StarInventoryTypes.cpp
  gtest/gtest-all.cc
  core_tests_main.cpp
  actionbar_cycle_test.cpp)
TARGET_INCLUDE_DIRECTORIES(actionbar_cycle_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../frontend
  ${CMAKE_CURRENT_SOURCE_DIR}/../game)
IF(STAR_ENABLE_TRACY)
  TARGET_LINK_LIBRARIES(actionbar_cycle_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
ELSE()
  TARGET_LINK_LIBRARIES(actionbar_cycle_tests PRIVATE ${STAR_EXT_LIBS})
ENDIF()
ADD_TEST(NAME actionbar_cycle
  COMMAND $<TARGET_FILE:actionbar_cycle_tests>
    --gtest_filter=ActionBarCycleTest.*)
SET_TESTS_PROPERTIES(actionbar_cycle PROPERTIES LABELS "NoAssets" TIMEOUT 60)

# Full Root lifecycle, deliberately opt-in: uses real game methods plus minimal
# first-party fixture files, not an installed Starbound asset package. Section
# GC drops unrelated services; it does not substitute symbols or sanitizers.
OPTION(STAR_BUILD_ROOT_LIFECYCLE_TESTS "Build isolated real-Root lifecycle tests" OFF)
IF(STAR_BUILD_ROOT_LIFECYCLE_TESTS)
  ADD_EXECUTABLE(world_generation_root_lifecycle_tests
    $<TARGET_OBJECTS:star_extern> $<TARGET_OBJECTS:star_core> $<TARGET_OBJECTS:star_base>
    ../game/StarRoot.cpp
    ../game/StarWorldTemplateSampling.cpp
    ../game/StarWorldLayoutSampling.cpp
    ../game/StarWorldLayoutRegion.cpp
    ../game/StarWorldLayout.cpp
    ../game/StarWorldParameters.cpp
    ../game/StarSkyTypes.cpp
    ../game/StarBiomeDatabase.cpp
    ../game/StarStoredFunctions.cpp
    ../game/StarAmbient.cpp
    ../game/StarSpawnTypeDatabase.cpp
    ../game/StarBiomePlacement.cpp
    ../game/StarBiomePlacementSampling.cpp
    ../game/StarBiome.cpp
    ../game/StarParallax.cpp
    ../game/StarPlantDatabase.cpp
    ../game/StarTerrainSelector.cpp
    ../game/StarTerrainDatabase.cpp
    ../game/terrain/StarCacheSelector.cpp
    ../game/terrain/StarDisplacementSelector.cpp
    ../game/terrain/StarIslandSurfaceSelector.cpp
    ../game/terrain/StarKarstCave.cpp
    ../game/terrain/StarMaxSelector.cpp
    ../game/terrain/StarMinMaxSelector.cpp
    ../game/terrain/StarMixSelector.cpp
    ../game/terrain/StarPerlinSelector.cpp
    ../game/terrain/StarRidgeBlocksSelector.cpp
    ../game/terrain/StarRotateSelector.cpp
    ../game/terrain/StarWormCave.cpp
    ../game/terrain/StarConstantSelector.cpp
    ../game/terrain/StarFlatSurfaceSelector.cpp
    ../game/StarWorldGenerationCustomTerrain.cpp
    ../game/StarWorldGenerationBlockInfoStaticInputs.cpp
    ../game/StarWorldGenerationMemory.cpp
    ../game/StarWorldGenerationMemoryEnvelope.cpp
    ../game/StarWorldGenerationMemoryEstimate.cpp
    ../game/StarWorldGenerationBaseTiles.cpp
    ../game/StarWorldGenerationEffectBoundary.cpp
    ../game/StarWorldGenerationTasks.cpp
    ../game/StarWorldRegionPartition.cpp
    ../game/StarWorldTiles.cpp
    ../game/StarLiquidTypes.cpp
    ../game/StarDatabaseMaintenance.cpp
    ../game/StarItemDescriptor.cpp
    ../game/StarMaterialDatabase.cpp
    ../game/StarWorldGenerationLookupReaders.cpp
    ../game/StarWorldGenerationLookupDefaults.cpp
    ../game/StarBiomePlacementDefaults.cpp
    ../game/StarParticleDatabase.cpp
    ../game/StarParticle.cpp
    ../game/StarAnimation.cpp
    ../game/StarMaterialRenderProfile.cpp
    ../game/StarTileDamage.cpp
    ../game/StarTileDamageState.cpp
    ../game/StarImageMetadataDatabase.cpp
    ../game/StarCollisionBlock.cpp
    ../game/StarGameTypes.cpp
    gtest/gtest-all.cc
    core_tests_main.cpp
    StarWorldGenerationTestDirectory.hpp
    world_generation_root_lifecycle_test.cpp
    world_generation_real_block_info_test.cpp)
  IF(MSVC)
    TARGET_COMPILE_OPTIONS(world_generation_root_lifecycle_tests PRIVATE /Gy /Gw)
    TARGET_LINK_OPTIONS(world_generation_root_lifecycle_tests PRIVATE /OPT:REF)
  ELSE()
    TARGET_COMPILE_OPTIONS(world_generation_root_lifecycle_tests PRIVATE -ffunction-sections -fdata-sections)
    IF(APPLE)
      TARGET_LINK_OPTIONS(world_generation_root_lifecycle_tests PRIVATE -Wl,-dead_strip)
    ELSE()
      # The project's -rdynamic otherwise keeps every unrelated game method
      # alive. Keep DWARF/sanitizers; disable only the test's blanket export.
      TARGET_LINK_OPTIONS(world_generation_root_lifecycle_tests PRIVATE -Wl,--no-export-dynamic -Wl,--gc-sections)
    ENDIF()
  ENDIF()
  IF(STAR_ENABLE_TRACY)
    TARGET_LINK_LIBRARIES(world_generation_root_lifecycle_tests PRIVATE ${STAR_EXT_LIBS} Tracy::TracyClient)
    TARGET_COMPILE_DEFINITIONS(world_generation_root_lifecycle_tests PRIVATE STAR_ENABLE_TRACY)
  ELSE()
    TARGET_LINK_LIBRARIES(world_generation_root_lifecycle_tests PRIVATE ${STAR_EXT_LIBS})
  ENDIF()
  ADD_TEST(NAME world_generation_root_lifecycle
    COMMAND $<TARGET_FILE:world_generation_root_lifecycle_tests> --gtest_filter=WorldGenerationRootLifecycleTest.*)
  SET_TESTS_PROPERTIES(world_generation_root_lifecycle PROPERTIES LABELS "NoAssets;RootLifecycle" TIMEOUT 120)
  ADD_TEST(NAME world_generation_real_block_info
    COMMAND $<TARGET_FILE:world_generation_root_lifecycle_tests> --gtest_filter=WorldGenerationRealBlockInfoTest.*)
  SET_TESTS_PROPERTIES(world_generation_real_block_info PROPERTIES LABELS "NoAssets;RealBlockInfo" TIMEOUT 120)
ENDIF()
