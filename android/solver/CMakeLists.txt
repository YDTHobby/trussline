cmake_minimum_required(VERSION 3.16)
project(trussline_solver_seed LANGUAGES C CXX)

find_package(Threads REQUIRED)

option(TL_SOLVER_FAST_MATH "Build the seed with release-style fast math" OFF)

function(tl_apply_solver_fp_mode target_name)
    if(MSVC)
        if(TL_SOLVER_FAST_MATH)
            target_compile_options(${target_name} PRIVATE /fp:fast)
        else()
            target_compile_options(${target_name} PRIVATE /fp:strict)
        endif()
    else()
        if(TL_SOLVER_FAST_MATH)
            target_compile_options(${target_name} PRIVATE -ffast-math)
        else()
            target_compile_options(${target_name} PRIVATE -fno-fast-math -ffp-contract=off)
        endif()
    endif()
    if(TL_SOLVER_FAST_MATH)
        target_compile_definitions(${target_name} PRIVATE TL_SOLVER_FAST_MATH_BUILD=1)
    else()
        target_compile_definitions(${target_name} PRIVATE TL_SOLVER_DETERMINISTIC_BUILD=1)
    endif()
endfunction()

add_library(trussline_solver STATIC
    trussline_solver.cpp
    # Production physics-loop inertia runtime (V-47); curve-less instances are
    # pure pass-throughs, used by the kernel's hydro transcription.
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/CmdKeyInertia.cpp")
target_include_directories(trussline_solver PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(trussline_solver PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics")
target_compile_features(trussline_solver PUBLIC cxx_std_11)
if(MSVC)
    target_compile_options(trussline_solver PRIVATE /W4)
else()
    target_compile_options(trussline_solver PRIVATE -Wall -Wextra -Wpedantic)
endif()
tl_apply_solver_fp_mode(trussline_solver)

add_executable(trussline_solver_header_smoke header_smoke.c)
set_target_properties(trussline_solver_header_smoke PROPERTIES LINKER_LANGUAGE CXX)
target_link_libraries(trussline_solver_header_smoke PRIVATE trussline_solver)

add_library(trussline_tlscene STATIC tlscene_loader.cpp)
target_include_directories(trussline_tlscene PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(trussline_tlscene PUBLIC trussline_solver)

add_executable(trussline_solver_bench ../spike-b/solver_bench.cpp)
target_link_libraries(trussline_solver_bench PRIVATE trussline_solver trussline_tlscene)

add_executable(trussline_tlscene_loader_test tlscene_loader_test.cpp)
target_link_libraries(trussline_tlscene_loader_test PRIVATE trussline_tlscene)

add_executable(trussline_simdata_standalone_test simdata_standalone_test.cpp)
target_include_directories(trussline_simdata_standalone_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory")
target_compile_features(trussline_simdata_standalone_test PRIVATE cxx_std_11)

# Renderer-independent static collision-world storage (V-105–V-117). This
# keeps the million-bucket spatial hash, box/event pools, ground models, and
# collision-box/triangle transforms, queries, physical response, and point
# correction plus ray/surface-height queries compiling
# on every solver toolchain without pulling in Application.h.
add_executable(trussline_collision_world_storage_test
    collision_world_storage_test.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision/CollisionWorldStorage.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision/PrimitiveCollision.cpp")
target_compile_definitions(trussline_collision_world_storage_test PRIVATE TL_SOLVER_STANDALONE=1)
target_include_directories(trussline_collision_world_storage_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory")
target_compile_features(trussline_collision_world_storage_test PRIVATE cxx_std_11)

# The PRODUCTION force loop, compiled (not linked) without OGRE, the console,
# the game context, OpenAL or AngelScript. This library is the ROADMAP 1.2
# Step 3 gate: if it stops compiling, a solver dependency leaked back in.
add_library(trussline_forces_euler_standalone STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/Actor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/ActorForcesEuler.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/ActorManager.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/ActorSlideNode.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/SimData.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/SlideNode.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision/CollisionWorldStorage.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision/DynamicCollisions.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision/PointColDetector.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision/PrimitiveCollision.cpp")
target_compile_definitions(trussline_forces_euler_standalone PRIVATE TL_SOLVER_STANDALONE=1)
target_include_directories(trussline_forces_euler_standalone PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/audio"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gameplay"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gfx/camera"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/network"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/air"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/flex"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/water"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/resources/rig_def_fileformat"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/threadpool"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory")
target_compile_features(trussline_forces_euler_standalone PRIVATE cxx_std_11)
tl_apply_solver_fp_mode(trussline_forces_euler_standalone)

# Link probe for the production force loop: harness_forces_adapters.cpp
# provides the adapter contract, the tiny out-of-line struct members, and loud
# abort stubs for the symbols still defined application-side (see that file's
# category comments). The probe linking and running is the V-69 gate; the
# abort-stub list is the remaining relocation inventory.
add_executable(trussline_forces_euler_link_probe forces_euler_link_probe.cpp harness_forces_adapters.cpp)
target_link_libraries(trussline_forces_euler_link_probe PRIVATE
    trussline_forces_euler_standalone
    trussline_solver               # production CmdKeyInertia.cpp
    trussline_differentials_core   # production DifferentialsMath.cpp
    trussline_slide_node_math_core) # production SlideNodeMath.cpp
target_compile_definitions(trussline_forces_euler_link_probe PRIVATE
    TL_SOLVER_STANDALONE=1 TL_HARNESS_GET_ACTOR_BY_ID_STUB=1)
target_include_directories(trussline_forces_euler_link_probe PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/audio"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gameplay"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gfx/camera"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/network"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/air"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/flex"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/water"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/resources/rig_def_fileformat"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/threadpool"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory")
target_compile_features(trussline_forces_euler_link_probe PRIVATE cxx_std_11)

# PRODUCTION force loop stepped on a real vehicle (V-71): TLSCENE -> real
# Actor via harness_actor_factory -> CalcForcesEulerPrepare/Compute per
# substep -> solver_bench-compatible TLTRJ01 dump. The MSVC-vs-NDK bit
# comparison of this executable's output is the Step 3 determinism evidence.
add_executable(trussline_production_trajectory
    production_trajectory.cpp
    harness_actor_factory.cpp
    harness_forces_adapters.cpp)
target_link_libraries(trussline_production_trajectory PRIVATE
    trussline_forces_euler_standalone
    trussline_solver               # production CmdKeyInertia.cpp
    trussline_differentials_core   # production DifferentialsMath.cpp
    trussline_slide_node_math_core # production SlideNodeMath.cpp
    trussline_tlscene)
target_compile_definitions(trussline_production_trajectory PRIVATE
    TL_SOLVER_STANDALONE=1 TL_HARNESS_GET_ACTOR_BY_ID_STUB=1)
target_include_directories(trussline_production_trajectory PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/audio"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gameplay"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gfx/camera"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/network"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/air"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/flex"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/water"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/resources/rig_def_fileformat"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/threadpool"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory")
target_compile_features(trussline_production_trajectory PRIVATE cxx_std_11)

# Production ActorManager runtime gate (V-104/V-118): unlike the direct
# trajectory driver, this target pulls ActorManager.cpp from the standalone
# archive and queues its fixed-step orchestration on the real dedicated worker.
add_executable(trussline_production_manager_smoke
    production_manager_smoke.cpp
    harness_actor_factory.cpp
    harness_forces_adapters.cpp)
target_link_libraries(trussline_production_manager_smoke PRIVATE
    trussline_forces_euler_standalone
    trussline_solver
    trussline_differentials_core
    trussline_slide_node_math_core
    trussline_tlscene)
target_compile_definitions(trussline_production_manager_smoke PRIVATE TL_SOLVER_STANDALONE=1)
target_include_directories(trussline_production_manager_smoke PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/audio"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gameplay"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gfx/camera"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/network"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/air"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/flex"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/water"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/resources/rig_def_fileformat"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/threadpool"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory")
target_compile_features(trussline_production_manager_smoke PRIVATE cxx_std_11)

# Production Actor physics-resource disposal gate (V-119): constructs a real
# harness Actor, installs both point detectors plus drivetrain resources, calls
# the application-used disposal tail, and then runs the real Actor destructor.
add_executable(trussline_actor_physics_disposal_test
    actor_physics_disposal_test.cpp
    harness_actor_factory.cpp
    harness_forces_adapters.cpp)
target_link_libraries(trussline_actor_physics_disposal_test PRIVATE
    trussline_forces_euler_standalone
    trussline_solver
    trussline_differentials_core
    trussline_slide_node_math_core
    trussline_tlscene)
target_compile_definitions(trussline_actor_physics_disposal_test PRIVATE TL_SOLVER_STANDALONE=1)
target_include_directories(trussline_actor_physics_disposal_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/audio"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gameplay"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gfx/camera"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/network"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/air"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/flex"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/water"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/resources/rig_def_fileformat"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/threadpool"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory")
target_compile_features(trussline_actor_physics_disposal_test PRIVATE cxx_std_11)

# Production point/dynamic-collision runtime gate (V-116): exercises the real
# actor-owned kd tree and both intra-/inter-actor triangle response paths,
# including broadphase partner churn and cached-position refresh.
add_executable(trussline_point_collision_runtime_test
    point_collision_runtime_test.cpp
    harness_actor_factory.cpp
    harness_forces_adapters.cpp)
target_link_libraries(trussline_point_collision_runtime_test PRIVATE
    trussline_forces_euler_standalone
    trussline_solver
    trussline_differentials_core
    trussline_slide_node_math_core
    trussline_tlscene)
target_compile_definitions(trussline_point_collision_runtime_test PRIVATE TL_SOLVER_STANDALONE=1)
target_include_directories(trussline_point_collision_runtime_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/audio"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gameplay"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gfx/camera"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/network"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/air"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/flex"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/water"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/resources/rig_def_fileformat"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/threadpool"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory")
target_compile_features(trussline_point_collision_runtime_test PRIVATE cxx_std_11)

add_executable(trussline_actor_standalone_test actor_standalone_test.cpp)
target_include_directories(trussline_actor_standalone_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gameplay"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/gfx/camera"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/network"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/resources/rig_def_fileformat")
target_compile_features(trussline_actor_standalone_test PRIVATE cxx_std_11)

add_executable(trussline_sim_value_types_test sim_value_types_test.cpp)
target_include_directories(trussline_sim_value_types_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils")
target_include_directories(trussline_sim_value_types_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics")
target_compile_features(trussline_sim_value_types_test PRIVATE cxx_std_11)

add_executable(trussline_physics_step_scheduler_test physics_step_scheduler_test.cpp)
target_include_directories(trussline_physics_step_scheduler_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics")
target_compile_features(trussline_physics_step_scheduler_test PRIVATE cxx_std_11)

add_library(trussline_differentials_core STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/DifferentialsMath.cpp")
target_include_directories(trussline_differentials_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics")
target_compile_features(trussline_differentials_core PUBLIC cxx_std_11)

add_library(trussline_slide_node_math_core STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/SlideNodeMath.cpp")
target_include_directories(trussline_slide_node_math_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils")
target_compile_features(trussline_slide_node_math_core PUBLIC cxx_std_11)

add_library(trussline_cmd_key_inertia_core STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/CmdKeyInertia.cpp")
target_include_directories(trussline_cmd_key_inertia_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics")
target_compile_features(trussline_cmd_key_inertia_core PUBLIC cxx_std_11)

add_executable(trussline_cmd_key_inertia_test cmd_key_inertia_test.cpp)
target_link_libraries(trussline_cmd_key_inertia_test PRIVATE trussline_cmd_key_inertia_core)

add_executable(trussline_triangle_transform_test triangle_transform_test.cpp)
target_include_directories(trussline_triangle_transform_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision")
target_compile_features(trussline_triangle_transform_test PRIVATE cxx_std_11)

add_executable(trussline_slide_node_math_test slide_node_math_test.cpp)
target_link_libraries(trussline_slide_node_math_test PRIVATE trussline_slide_node_math_core)

add_executable(trussline_differentials_test differentials_test.cpp)
target_link_libraries(trussline_differentials_test PRIVATE trussline_differentials_core)

add_executable(trussline_thread_pool_test thread_pool_test.cpp)
target_include_directories(trussline_thread_pool_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/threadpool")
target_compile_features(trussline_thread_pool_test PRIVATE cxx_std_11)
target_link_libraries(trussline_thread_pool_test PRIVATE Threads::Threads)

add_executable(trussline_ref_counting_ptr_test ref_counting_ptr_test.cpp)
target_include_directories(trussline_ref_counting_ptr_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/utils/memory"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../source/main/physics/collision")
target_compile_features(trussline_ref_counting_ptr_test PRIVATE cxx_std_11)

enable_testing()
add_test(NAME solver_c_header_smoke COMMAND trussline_solver_header_smoke)
add_test(NAME solver_api_smoke COMMAND trussline_solver_bench 20 --smoke)
add_test(NAME solver_sim_value_types COMMAND trussline_sim_value_types_test)
add_test(NAME solver_physics_step_scheduler COMMAND trussline_physics_step_scheduler_test)
add_test(NAME solver_simdata_standalone COMMAND trussline_simdata_standalone_test)
add_test(NAME solver_collision_world_storage COMMAND trussline_collision_world_storage_test)
add_test(NAME solver_actor_standalone COMMAND trussline_actor_standalone_test)
add_test(NAME solver_forces_euler_link COMMAND trussline_forces_euler_link_probe)
add_test(NAME solver_differentials COMMAND trussline_differentials_test)
add_test(NAME solver_thread_pool COMMAND trussline_thread_pool_test)
add_test(NAME solver_ref_counting_ptr COMMAND trussline_ref_counting_ptr_test)
add_test(NAME solver_slide_node_math COMMAND trussline_slide_node_math_test)
add_test(NAME solver_cmd_key_inertia COMMAND trussline_cmd_key_inertia_test)
add_test(NAME solver_triangle_transform COMMAND trussline_triangle_transform_test)
add_test(NAME solver_tlscene_loader COMMAND trussline_tlscene_loader_test)
add_test(NAME solver_production_wheels COMMAND trussline_production_trajectory --wheel-smoke)
add_test(NAME solver_production_manager COMMAND trussline_production_manager_smoke)
add_test(NAME solver_actor_physics_disposal COMMAND trussline_actor_physics_disposal_test)
add_test(NAME solver_point_collision_runtime COMMAND trussline_point_collision_runtime_test)
# Steps the production loop on the exported Daf scene when the (uncommitted,
# R-21) scene file is present; quietly absent otherwise so hermetic checkouts
# still pass the suite.
set(TL_DAF_SCENE "${CMAKE_CURRENT_SOURCE_DIR}/../../build-ogre14/bin/scenes/daf4-b6b0UID-semi.truck-1.tlscene")
if(EXISTS "${TL_DAF_SCENE}")
    add_test(NAME solver_production_trajectory
        COMMAND trussline_production_trajectory --trajectory 200
                "${CMAKE_CURRENT_BINARY_DIR}/production_trajectory_test.bin"
                "${TL_DAF_SCENE}" steer)
endif()
add_test(NAME solver_dependency_boundary
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/dependency_boundary_test.cmake")
