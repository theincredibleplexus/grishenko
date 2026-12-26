# Unit Tests for ReXGlue core components

add_executable(unit_tests
    memory/heap_allocation_test.cpp
    memory/checkpoint_test.cpp
    kernel/object_table_test.cpp
    audio/output_smoothing_test.cpp
    audio/xma_checkpoint_test.cpp
    audio/worker_rest_test.cpp
    graphics/register_restore_test.cpp
    graphics/command_idle_test.cpp
    core/cvar_test.cpp
    core/fiber_test.cpp
    core/sha256_test.cpp
    core/stream_test.cpp
    core/byte_order_test.cpp
    core/chrono_test.cpp
    core/tick_hold_test.cpp
    core/wait_gate_test.cpp
    core/ask_and_serve_test.cpp
    core/sleeping_wait_test.cpp
    core/timer_queue_test.cpp
    core/clock_hold_test.cpp
    codegen/config_test.cpp
    codegen/template_registry_test.cpp
    ppc/import_function_test.cpp
    ppc/stack_test.cpp
    system/guest_path_test.cpp
    system/function_dispatcher_test.cpp
    codegen/manifest_test.cpp
    rexglue/migration_scan_test.cpp
    rexglue/ui_test.cpp
    ui/android_back_test.cpp
    ui/touch_tap_latch_test.cpp
    input/vibration_filter_test.cpp
    input/pad_slots_test.cpp
    input/pad_bank_test.cpp
    kernel/ge_online_address_test.cpp
    kernel/ge_online_link_test.cpp
    core/guest_socket_names_test.cpp
)

target_sources(unit_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/src/rexglue/commands/migration_scan.cpp
    ${PROJECT_SOURCE_DIR}/src/rexglue/ui/ui.cpp
    ${PROJECT_SOURCE_DIR}/src/rexglue/ui/progress.cpp
)

target_include_directories(unit_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(unit_tests PRIVATE
    rexcore
    rexcodegen
    rexruntime
    Catch2::Catch2WithMain
)

# The online link test runs its own small server on this machine.
if(WIN32)
    target_link_libraries(unit_tests PRIVATE ws2_32)
endif()

# Strip Tracy/profiling instrumentation from test targets
target_compile_options(unit_tests PRIVATE
    -UTRACY_ENABLE -UREXGLUE_ENABLE_PROFILING
    -UREXGLUE_ENABLE_PERF_COUNTERS -UREXGLUE_PROFILE_GUEST_FUNCTIONS
)

set_target_properties(unit_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY $<TARGET_FILE_DIR:rexruntime>
)
if(UNIX AND NOT APPLE)
    set_target_properties(unit_tests PROPERTIES
        INSTALL_RPATH "$ORIGIN"
        BUILD_WITH_INSTALL_RPATH ON
    )
endif()

# Write-watch fault tests live in their own binary: they trigger real
# SIGSEGVs that must reach rex::arch::ExceptionHandler, whose sigaction is
# installed once per process - Catch2's per-test fatal-condition handler
# save/restore would strand them if they shared a process with other tests.
add_executable(write_watch_fault_tests
    memory/write_watch_fault_test.cpp
)

target_include_directories(write_watch_fault_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(write_watch_fault_tests PRIVATE
    rexcore
    rexruntime
    Catch2::Catch2WithMain
)

target_compile_options(write_watch_fault_tests PRIVATE
    -UTRACY_ENABLE -UREXGLUE_ENABLE_PROFILING
    -UREXGLUE_ENABLE_PERF_COUNTERS -UREXGLUE_PROFILE_GUEST_FUNCTIONS
)

set_target_properties(write_watch_fault_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY $<TARGET_FILE_DIR:rexruntime>
)
if(UNIX AND NOT APPLE)
    set_target_properties(write_watch_fault_tests PROPERTIES
        INSTALL_RPATH "$ORIGIN"
        BUILD_WITH_INSTALL_RPATH ON
    )
endif()

# Discover tests.
# PRE_TEST defers discovery from build time to ctest time: the test binaries
# currently segfault in static destructors at exit (rexcore is linked both
# directly and inside librexruntime.so), which made build-time discovery fail
# the whole build even though the tests themselves run fine.
include(Catch)
catch_discover_tests(unit_tests
    TEST_PREFIX "unit."
    DISCOVERY_MODE PRE_TEST
    PROPERTIES
        LABELS "unit"
        TIMEOUT 60
)
catch_discover_tests(write_watch_fault_tests
    TEST_PREFIX "unit."
    DISCOVERY_MODE PRE_TEST
    PROPERTIES
        LABELS "unit"
        TIMEOUT 60
)
