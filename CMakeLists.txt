cmake_minimum_required(VERSION 3.25)
project(MGA2Recomp VERSION 0.2.0 LANGUAGES C CXX)
# What players see. The number above is raised for every release, and is the MSI's version.
set(MGA2_VERSION_NAME "${PROJECT_VERSION}-beta")

# The build for players: mga2.exe without any of the game's code, which the install assistant
# builds on the player's PC (docs/INSTALL_ASSISTANT.md). It needs no disc and no generated code.
option(MGA2_PLAYER_RUNTIME "Build mga2.exe for the install assistant" OFF)
if(MGA2_PLAYER_RUNTIME)
  set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
endif()

set(MGA2_GEN_DIR "${CMAKE_SOURCE_DIR}/build/mga2/gen" CACHE PATH
    "Directory written by tools/mga2/gen.py")
set(PSP_RECOMP_DIR "${CMAKE_SOURCE_DIR}/../psp-recomp" CACHE PATH
    "PSP recompiler/runtime checkout")
option(MGA2_ENABLE_D3D12 "Build the SDL3/D3D12 renderer" ON)
option(MGA2_ENABLE_VULKAN "Build the SDL3/Vulkan renderer" ON)
option(MGA2_FETCH_SDL3
       "Download the pinned SDL3 development package when it is not installed"
       ON)
option(MGA2_ENABLE_INSTRUCTION_TRACE "Keep instruction trace hooks" OFF)
option(MGA2_ALLOW_UNSUPPORTED_TOOLKIT
       "Allow a modified or unpinned psp-recomp toolkit for development" OFF)

if(NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/recomp.h")
  message(FATAL_ERROR "PSP_RECOMP_DIR is not a psp-recomp checkout")
endif()
if(NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/display_state.c" OR
   NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/display_state.h" OR
   NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/perf_stats.c" OR
   NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/perf_stats.h" OR
   NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/ge_patch_math.h" OR
   NOT EXISTS "${PSP_RECOMP_DIR}/tools/tests/ge_patch_math_test.c")
  message(FATAL_ERROR
    "Metal Gear Acid 2 requires the matching psp-recomp runtime checkout")
endif()
if(MGA2_ENABLE_D3D12 OR MGA2_ENABLE_VULKAN)
  if(NOT WIN32)
    message(FATAL_ERROR "The SDL3 hardware renderers currently require Windows")
  endif()
  if(NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/texture_scaler.cpp" OR
     NOT EXISTS "${PSP_RECOMP_DIR}/third_party/xbrz/xbrz.cpp")
    message(FATAL_ERROR
    "Hardware rendering requires the psp-recomp commit pinned in config/mga2.toml")
  endif()
  if(MGA2_ENABLE_D3D12 AND
     NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/gpu_d3d12/smaa.cpp")
    message(FATAL_ERROR
      "D3D12 rendering requires the psp-recomp commit pinned in config/mga2.toml")
  endif()
  find_package(SDL3 CONFIG QUIET COMPONENTS SDL3-shared)
  if(NOT SDL3_FOUND)
    if(NOT MGA2_FETCH_SDL3)
      message(FATAL_ERROR
        "SDL3 was not found. Set SDL3_DIR or enable MGA2_FETCH_SDL3.")
    endif()
    include(FetchContent)
    FetchContent_Declare(mga2_sdl3
      URL
        "https://github.com/libsdl-org/SDL/releases/download/release-3.2.20/SDL3-devel-3.2.20-VC.zip"
      URL_HASH
        "SHA256=33968846724F8B68D58AD0B42274E00E845FB4B35C0AC88CEDBE023A755116D4"
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_GetProperties(mga2_sdl3)
    if(NOT mga2_sdl3_POPULATED)
      if(POLICY CMP0169)
        cmake_policy(PUSH)
        cmake_policy(SET CMP0169 OLD)
      endif()
      FetchContent_Populate(mga2_sdl3)
      if(POLICY CMP0169)
        cmake_policy(POP)
      endif()
    endif()
    find_path(MGA2_SDL3_CONFIG_DIR SDL3Config.cmake
      PATHS
        "${mga2_sdl3_SOURCE_DIR}/cmake"
        "${mga2_sdl3_SOURCE_DIR}/SDL3-3.2.20/cmake"
      NO_DEFAULT_PATH)
    if(NOT MGA2_SDL3_CONFIG_DIR)
      message(FATAL_ERROR
        "The pinned SDL3 package did not contain SDL3Config.cmake")
    endif()
    set(SDL3_DIR "${MGA2_SDL3_CONFIG_DIR}" CACHE PATH
        "Directory containing SDL3Config.cmake" FORCE)
    find_package(SDL3 CONFIG REQUIRED COMPONENTS SDL3-shared)
  endif()
endif()
if(MGA2_ENABLE_VULKAN)
  if(NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/gpu_sdl3vk/shader_state.c" OR
     NOT EXISTS "${PSP_RECOMP_DIR}/src/rt/gpu_sdl3vk/shader_state.h")
    message(FATAL_ERROR
      "Vulkan rendering requires the matching psp-recomp shader-state runtime")
  endif()
  if(WIN32 AND NOT DEFINED Vulkan_ROOT AND "$ENV{VULKAN_SDK}" STREQUAL "")
    file(GLOB MGA2_VULKAN_SDKS LIST_DIRECTORIES TRUE "C:/VulkanSDK/*")
    list(SORT MGA2_VULKAN_SDKS COMPARE NATURAL ORDER DESCENDING)
    foreach(MGA2_VULKAN_SDK IN LISTS MGA2_VULKAN_SDKS)
      if(EXISTS "${MGA2_VULKAN_SDK}/Include/vulkan/vulkan.h")
        set(Vulkan_ROOT "${MGA2_VULKAN_SDK}")
        message(STATUS "Using Vulkan SDK ${Vulkan_ROOT}")
        break()
      endif()
    endforeach()
  endif()
  find_package(Vulkan REQUIRED)
endif()
if(CMAKE_C_COMPILER_ID STREQUAL "MSVC")
  message(FATAL_ERROR "Generated GNU C requires clang-cl, not MSVC cl")
endif()
if(CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
  get_filename_component(MGA2_CLANG_BIN_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
  set(MGA2_LLVM_LIB "${MGA2_CLANG_BIN_DIR}/llvm-lib.exe")
  if(NOT EXISTS "${MGA2_LLVM_LIB}")
    message(FATAL_ERROR "llvm-lib.exe was not found beside clang-cl")
  endif()
  set(CMAKE_AR "${MGA2_LLVM_LIB}")
  set(MGA2_FP_FLAGS /fp:precise /clang:-ffp-contract=off
                    /clang:-fno-strict-aliasing)
else()
  set(MGA2_FP_FLAGS -ffp-contract=off -fno-strict-aliasing)
endif()

if(NOT MGA2_PLAYER_RUNTIME)
  set(MGA2_GEN_MANIFEST "${MGA2_GEN_DIR}/mga2_generated_sources.txt")
  include("${CMAKE_SOURCE_DIR}/cmake/GeneratedSources.cmake")
  mga2_read_generated_sources("${MGA2_GEN_DIR}" MGA2_GEN_SRCS)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
               "${MGA2_GEN_MANIFEST}")
endif()
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(MGA2_TOOLKIT_CHECK
    "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/mga2/toolkit_identity.py"
    --toolkit "${PSP_RECOMP_DIR}"
    --config "${CMAKE_SOURCE_DIR}/config/mga2.toml")
if(NOT MGA2_PLAYER_RUNTIME)
  list(APPEND MGA2_TOOLKIT_CHECK --manifest "${MGA2_GEN_DIR}/mga2_toolkit_identity.json")
endif()
if(MGA2_ALLOW_UNSUPPORTED_TOOLKIT)
  list(APPEND MGA2_TOOLKIT_CHECK --allow-unsupported-toolkit)
endif()
execute_process(COMMAND ${MGA2_TOOLKIT_CHECK} RESULT_VARIABLE MGA2_TOOLKIT_RESULT)
if(NOT MGA2_TOOLKIT_RESULT STREQUAL "0")
  message(FATAL_ERROR "psp-recomp identity verification failed.")
endif()
list(LENGTH MGA2_GEN_SRCS MGA2_GEN_COUNT)
message(STATUS "MGA2 generated translation units: ${MGA2_GEN_COUNT}")

set(MGA2_RUNTIME_INPUTS "${CMAKE_SOURCE_DIR}/tools/mga2/runtime")
set(MGA2_RUNTIME_OVERLAY "${CMAKE_BINARY_DIR}/mga2-runtime-overlay")
set(MGA2_RUNTIME_PREPARE
    "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/mga2/prepare_runtime.py"
    --toolkit "${PSP_RECOMP_DIR}"
    --overlay "${MGA2_RUNTIME_OVERLAY}"
    --patch "${MGA2_RUNTIME_INPUTS}/outline.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/cards.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/launcher.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/startup.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/audio.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/input.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/graphics.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/audio-buffer.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/pointer.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/interpreter.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/material.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/controls.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/threads.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/overlay.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/icons.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/camera.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/options.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/crash.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/hurry.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/hud.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/pad.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/rumble.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/hud-more.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/smooth-picture.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/hud-places.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/timeslice.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/texture-export.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/films.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/typing.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/autosave.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/deck.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/skip-scene.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/smooth-text.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/text-entry.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/ultrawide.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/stopping.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/picture-fit.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/film-speed.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/film-mission.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/film-upload.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/film-awake.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/new-settings.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/away.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/first-game.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/sprite-edges.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/sound-filter.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/controls-menus.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/controls-map.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/unseen.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/full-picture.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/patch-index.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/kept-surfaces.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/renderer-start.patch"
    --patch "${MGA2_RUNTIME_INPUTS}/settings-mistakes.patch"
    --shaders "${MGA2_RUNTIME_INPUTS}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/tools/mga2/prepare_runtime.py"
  "${MGA2_RUNTIME_INPUTS}/outline.patch"
  "${MGA2_RUNTIME_INPUTS}/cards.patch"
  "${MGA2_RUNTIME_INPUTS}/launcher.patch"
  "${MGA2_RUNTIME_INPUTS}/startup.patch"
  "${MGA2_RUNTIME_INPUTS}/audio.patch"
  "${MGA2_RUNTIME_INPUTS}/input.patch"
  "${MGA2_RUNTIME_INPUTS}/graphics.patch"
  "${MGA2_RUNTIME_INPUTS}/audio-buffer.patch"
  "${MGA2_RUNTIME_INPUTS}/pointer.patch"
  "${MGA2_RUNTIME_INPUTS}/interpreter.patch"
  "${MGA2_RUNTIME_INPUTS}/material.patch"
  "${MGA2_RUNTIME_INPUTS}/controls.patch"
  "${MGA2_RUNTIME_INPUTS}/threads.patch"
  "${MGA2_RUNTIME_INPUTS}/overlay.patch"
  "${MGA2_RUNTIME_INPUTS}/icons.patch"
  "${MGA2_RUNTIME_INPUTS}/camera.patch"
  "${MGA2_RUNTIME_INPUTS}/options.patch"
  "${MGA2_RUNTIME_INPUTS}/crash.patch"
  "${MGA2_RUNTIME_INPUTS}/hurry.patch"
  "${MGA2_RUNTIME_INPUTS}/hud.patch"
  "${MGA2_RUNTIME_INPUTS}/pad.patch"
  "${MGA2_RUNTIME_INPUTS}/rumble.patch"
  "${MGA2_RUNTIME_INPUTS}/hud-more.patch"
  "${MGA2_RUNTIME_INPUTS}/smooth-picture.patch"
  "${MGA2_RUNTIME_INPUTS}/hud-places.patch"
  "${MGA2_RUNTIME_INPUTS}/timeslice.patch"
  "${MGA2_RUNTIME_INPUTS}/texture-export.patch"
  "${MGA2_RUNTIME_INPUTS}/films.patch"
  "${MGA2_RUNTIME_INPUTS}/typing.patch"
  "${MGA2_RUNTIME_INPUTS}/autosave.patch"
  "${MGA2_RUNTIME_INPUTS}/deck.patch"
  "${MGA2_RUNTIME_INPUTS}/skip-scene.patch"
  "${MGA2_RUNTIME_INPUTS}/smooth-text.patch"
  "${MGA2_RUNTIME_INPUTS}/text-entry.patch"
  "${MGA2_RUNTIME_INPUTS}/ultrawide.patch"
  "${MGA2_RUNTIME_INPUTS}/stopping.patch"
  "${MGA2_RUNTIME_INPUTS}/picture-fit.patch"
  "${MGA2_RUNTIME_INPUTS}/film-speed.patch"
  "${MGA2_RUNTIME_INPUTS}/film-mission.patch"
  "${MGA2_RUNTIME_INPUTS}/film-upload.patch"
  "${MGA2_RUNTIME_INPUTS}/film-awake.patch"
  "${MGA2_RUNTIME_INPUTS}/new-settings.patch"
  "${MGA2_RUNTIME_INPUTS}/away.patch"
  "${MGA2_RUNTIME_INPUTS}/first-game.patch"
  "${MGA2_RUNTIME_INPUTS}/sprite-edges.patch"
  "${CMAKE_SOURCE_DIR}/tools/mga2/wrap_functions.py"
  "${MGA2_RUNTIME_INPUTS}/sound-filter.patch"
  "${MGA2_RUNTIME_INPUTS}/controls-menus.patch"
  "${MGA2_RUNTIME_INPUTS}/controls-map.patch"
  "${MGA2_RUNTIME_INPUTS}/unseen.patch"
  "${MGA2_RUNTIME_INPUTS}/full-picture.patch"
  "${MGA2_RUNTIME_INPUTS}/patch-index.patch"
  "${MGA2_RUNTIME_INPUTS}/kept-surfaces.patch"
  "${MGA2_RUNTIME_INPUTS}/renderer-start.patch"
  "${MGA2_RUNTIME_INPUTS}/settings-mistakes.patch"
  "${MGA2_RUNTIME_INPUTS}/psp_ps.inc"
  "${MGA2_RUNTIME_INPUTS}/psp_ps_direct.inc"
  "${MGA2_RUNTIME_INPUTS}/psp_frag.inc")
execute_process(
  COMMAND ${MGA2_RUNTIME_PREPARE}
  RESULT_VARIABLE MGA2_RUNTIME_RESULT)
if(NOT MGA2_RUNTIME_RESULT STREQUAL "0")
  message(FATAL_ERROR "Could not prepare the title runtime overlay.")
endif()

add_custom_target(mga2_verify_toolkit
  COMMAND ${MGA2_TOOLKIT_CHECK}
  COMMAND ${MGA2_RUNTIME_PREPARE} --verify
  COMMENT "Verifying psp-recomp toolkit identity"
  VERBATIM)
if(NOT MGA2_PLAYER_RUNTIME)
# Some of the game's functions have replacements: save_words.c, and wide_scene.c with the game's code.
set(MGA2_WRAP_WITH "${CMAKE_SOURCE_DIR}/tools/mga2/wide_scene.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MGA2_WRAP_WITH}")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/mga2/wrap_functions.py"
          --gen "${MGA2_GEN_DIR}" --out "${CMAKE_BINARY_DIR}/mga2-wrapped"
          --with "${MGA2_WRAP_WITH}" ${MGA2_WITH_EXTRA_FUNCTIONS}
  OUTPUT_VARIABLE MGA2_WRAPPED
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE MGA2_WRAP_RESULT)
if(NOT MGA2_WRAP_RESULT STREQUAL "0")
  message(FATAL_ERROR "Could not wrap the game's functions.")
endif()
string(REPLACE "\n" ";" MGA2_WRAPPED "${MGA2_WRAPPED}")
foreach(MGA2_WRAP IN LISTS MGA2_WRAPPED)
  string(REPLACE "|" ";" MGA2_WRAP "${MGA2_WRAP}")
  list(GET MGA2_WRAP 0 MGA2_WRAP_NAME)
  list(GET MGA2_WRAP 1 MGA2_WRAP_COPY)
  list(REMOVE_ITEM MGA2_GEN_SRCS "${MGA2_GEN_DIR}/${MGA2_WRAP_NAME}")
  list(APPEND MGA2_GEN_SRCS "${MGA2_WRAP_COPY}")
endforeach()
add_library(mga2_game STATIC ${MGA2_GEN_SRCS} tools/mga2/stage_code.c
  tools/mga2/wide_scene.c)
add_dependencies(mga2_game mga2_verify_toolkit)
target_include_directories(mga2_game PRIVATE
  "${PSP_RECOMP_DIR}/src/rt" "${MGA2_GEN_DIR}" "${CMAKE_SOURCE_DIR}/tools/mga2")
target_compile_definitions(mga2_game PRIVATE
  "SR_ENABLE_INSTRUCTION_TRACE=$<BOOL:${MGA2_ENABLE_INSTRUCTION_TRACE}>")
if(CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
  target_compile_options(mga2_game PRIVATE /W3 ${MGA2_FP_FLAGS}
    "$<$<CONFIG:Release>:/O2>")
else()
  target_compile_options(mga2_game PRIVATE -Wall -Wno-unused-label
    ${MGA2_FP_FLAGS} "$<$<CONFIG:Release>:-O2>")
endif()
endif()

set(RT "${MGA2_RUNTIME_OVERLAY}/src/rt")
set(MGA2_RUNTIME_TESTS "${MGA2_RUNTIME_OVERLAY}/tools/tests")
set(AT3 "${PSP_RECOMP_DIR}/third_party/at3_standalone")
add_library(mga2_at3 STATIC
  ${AT3}/atrac.cpp
  ${AT3}/atrac3.cpp
  ${AT3}/atrac3plus.cpp
  ${AT3}/atrac3plusdec.cpp
  ${AT3}/atrac3plusdsp.cpp
  ${AT3}/get_bits.cpp
  ${AT3}/compat.cpp
  ${AT3}/fft.cpp
  ${AT3}/mem.cpp
  ${RT}/atrac_decode.cpp)
target_include_directories(mga2_at3 PRIVATE "${AT3}" "${RT}")
target_compile_features(mga2_at3 PRIVATE cxx_std_17)
target_compile_options(mga2_at3 PRIVATE ${MGA2_FP_FLAGS})

set(SAVEDATA_CRYPTO "${PSP_RECOMP_DIR}/third_party/ppsspp_savedata")
add_library(mga2_savedata_crypto STATIC
  ${SAVEDATA_CRYPTO}/AES.c
  ${SAVEDATA_CRYPTO}/SHA1.c
  ${SAVEDATA_CRYPTO}/bn.c
  ${SAVEDATA_CRYPTO}/ec.c
  ${SAVEDATA_CRYPTO}/kirk_engine.c
  ${SAVEDATA_CRYPTO}/chnnlsv.cpp
  ${RT}/savedata_crypto.cpp)
target_include_directories(mga2_savedata_crypto PRIVATE
  "${SAVEDATA_CRYPTO}" "${RT}")
target_compile_features(mga2_savedata_crypto PRIVATE cxx_std_17)
if(MSVC)
  target_compile_options(mga2_savedata_crypto PRIVATE /W1)
else()
  target_compile_options(mga2_savedata_crypto PRIVATE
    -Wno-unused-parameter -Wno-unused-const-variable)
endif()

set(MGA2_RUNTIME_SRCS
  ${RT}/recomp.c
  ${RT}/display_state.c
  ${RT}/dispatch_table.c
  ${RT}/fpu_mode.c
  ${RT}/fps_counter.c
  ${RT}/interp_runtime.cpp
  ${MGA2_RUNTIME_OVERLAY}/src/ref/interp.cpp
  ${RT}/module.c
  ${RT}/vfpu_interp.c
  ${RT}/vfpu_asin.c
  ${RT}/perf_stats.c
  ${RT}/hle.c
  ${RT}/memstick_state.c
  ${RT}/net.c
  ${RT}/kmem.c
  ${RT}/intr.c
  ${RT}/gelist.c
  ${RT}/callback.c
  ${RT}/sched.c
  ${RT}/iso.c
  ${RT}/mpeg.c
  ${RT}/pgf.c
  ${RT}/gui.c
  ${RT}/settings_path.c
  ${RT}/graphics_config.c
  ${RT}/graphics_settings.c
  ${RT}/input_config.c
  ${RT}/input_settings.c
  ${RT}/kzl_twinstick.c
  ${RT}/startup_check.c
  ${RT}/audio_mixer.c
  ${RT}/audio_xaudio2.cpp
  ${RT}/sas_reverb.c
  ${RT}/h264_mf.c
  ${RT}/savedata.c
  ${RT}/ge.c)
if(MGA2_ENABLE_D3D12)
  list(APPEND MGA2_RUNTIME_SRCS
    ${RT}/gpu_d3d12/device.cpp
    ${RT}/gpu_d3d12/framebuffer.cpp
    ${RT}/gpu_d3d12/framebuffer_key.cpp
    ${RT}/gpu_d3d12/pipeline.cpp
    ${RT}/gpu_d3d12/pipeline_key.cpp
    ${RT}/gpu_d3d12/present.cpp
    ${RT}/gpu_d3d12/present_layout.cpp
    ${RT}/gpu_d3d12/smaa.cpp
    ${RT}/gpu_d3d12/shader_state.cpp
    ${RT}/gpu_d3d12/texture.cpp
    ${RT}/gpu_d3d12/texture_key.cpp
    ${RT}/gpu_d3d12/vertex.cpp)
endif()
if(MGA2_ENABLE_VULKAN)
  list(APPEND MGA2_RUNTIME_SRCS
    ${RT}/gpu_sdl3vk/sdl3vk.c
    ${RT}/gpu_sdl3vk/ge_gpu.c
    ${RT}/gpu_sdl3vk/shader_state.c)
endif()
list(APPEND MGA2_RUNTIME_SRCS
  ${RT}/texture_scaler.cpp
  ${PSP_RECOMP_DIR}/third_party/xbrz/xbrz.cpp)

if(MGA2_PLAYER_RUNTIME)
  set(MGA2_GAME_CODE_SRCS
    tools/mga2/player/player_main.c
    tools/mga2/player/game_library.c
    tools/mga2/player/runtime_exports.def)
else()
  set(MGA2_GAME_CODE_SRCS tools/mga2/module_policy.c)
endif()
add_executable(mga2_driver
  ${RT}/driver.c
  tools/mga2/easy_start.c
  ${MGA2_GAME_CODE_SRCS}
  tools/mga2/outline_policy.c
  tools/mga2/card_mods.cpp
  tools/mga2/card_words.c
  tools/mga2/smooth_text.c
  tools/mga2/button_icons.c
  tools/mga2/menu_pointer.c
  tools/mga2/map_pointer.c
  tools/mga2/map_marks.c
  tools/mga2/free_camera.c
  tools/mga2/save_picker.c
  tools/mga2/options_menu.c
  tools/mga2/music_export.c
  tools/mga2/texture_export.c
  tools/mga2/film_mod.c
  tools/mga2/crash_report.c
  tools/mga2/renderer_start.c
  tools/mga2/link_notice.c
  tools/mga2/deck_lesson.c
  tools/mga2/quit_game.c
  tools/mga2/title_screen.c
  tools/mga2/first_game.c
  tools/mga2/solid_eye.c
  tools/mga2/training_save.c
  tools/mga2/calm_arrow.c
  tools/mga2/film_stop.c
  tools/mga2/letters.c
  tools/mga2/text_entry.c
  tools/mga2/save_words.c
  tools/mga2/skip_scene.c
  tools/mga2/hud_parts.c
  tools/mga2/hud_place.c
  tools/mga2/hud_edit.c
  tools/mga2/ultrawide.c
  tools/mga2/deck_find.c
  tools/mga2/autosave.c
  tools/mga2/rumble.c
  tools/mga2/picture_filter.c
  tools/mga2/card_labels.c
  tools/mga2/ui.c
  ${MGA2_RUNTIME_SRCS})
add_dependencies(mga2_driver mga2_verify_toolkit)
target_include_directories(mga2_driver PRIVATE
  "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
target_compile_features(mga2_driver PRIVATE cxx_std_17)
if(CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
  target_compile_options(mga2_driver PRIVATE ${MGA2_FP_FLAGS}
    "$<$<CONFIG:Release>:/O2>")
else()
  target_compile_options(mga2_driver PRIVATE ${MGA2_FP_FLAGS}
    "$<$<CONFIG:Release>:-O2>")
endif()
target_compile_definitions(mga2_driver PRIVATE
  _CRT_SECURE_NO_WARNINGS
  MGA2_VERSION="${MGA2_VERSION_NAME}"
  SR_GAME_TITLE="Metal Gear Acid 2"
  SR_EXPECTED_ISO_SIZE=917307392
  SR_EXPECTED_ISO_SHA1="87cebe80a93c4231bdbab26ad630c6d8e2fddab5"
  SR_BOOT_ARG="disc0:/PSP_GAME/SYSDIR/EBOOT.BIN"
  SR_BOOT_NEXT_UID=0x114u
  SR_CONFIG_BOOT_IMAGE="mga2_image.bin"
  SR_CONFIG_BOOT_BASE=0x08804000u
  SR_CONFIG_BOOT_ENTRY=0x08804128u
  SR_MODULE_START_UID=0x113u
  SR_MODULE_START_PRIORITY=0x20u
  SR_MODULE_START_STACK_SIZE=0x40000u
  SR_MODULE_START_ATTR=0u
  SR_MODULE_POLICY_INIT=sr_mga2_register_module_policy
  SR_INITIAL_GE_LIST_ID=0
  SR_SKIP_STARTUP_PRESENT=4000u
  SR_SKIP_STARTUP_INPUT_START=60u
  SR_SKIP_STARTUP_INPUT_END=4000u
  SR_SKIP_STARTUP_INPUT_PERIOD=60u
  SR_SKIP_STARTUP_INPUT_WIDTH=4u
  SR_SKIP_STARTUP_INPUT_MASK=0x0008u
  SR_MENU_MOUSE_DEFAULTS=1
  SR_MENU_POINTER=mga2_menu_pointer
  SR_SAVE_PICKER="ULUS10077"
  SR_SAVE_AUTO="AUTO"
  SR_SAVE_FAILED=mga2_save_failed
  SR_SAVE_GIVEN=mga2_first_game_save
  SR_STOPPED=mga2_stopped
  SR_STARTUP_OVER=mga2_startup_over
  SR_PRESENT_OVERLAY=mga2_ui_present
  SR_GAME_BUTTONS=mga2_game_buttons
  SR_GE_MARKER=mga2_hud_marker
  SR_GE_POINT=mga2_hud_point
  SR_WIDE_PICTURE=1
  SR_ENABLE_KZL_TWIN_STICK=0)
if(CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
  target_compile_options(mga2_driver PRIVATE /clang:-Wno-macro-redefined)
endif()
if(CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
  target_link_options(mga2_driver PRIVATE "/MAP:$<TARGET_FILE_DIR:mga2_driver>/mga2.map")
endif()
if(MGA2_PLAYER_RUNTIME)
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/mga2/player/game_version.py"
      --toolkit "${PSP_RECOMP_DIR}" ${MGA2_WITH_EXTRA_FUNCTIONS}
    OUTPUT_VARIABLE MGA2_GAME_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/mga2/player/game_version.py"
      --toolkit "${PSP_RECOMP_DIR}" --files
    OUTPUT_VARIABLE MGA2_GAME_VERSION_FILES OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
  string(REPLACE "\n" ";" MGA2_GAME_VERSION_FILES "${MGA2_GAME_VERSION_FILES}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${MGA2_GAME_VERSION_FILES})
  set_source_files_properties(tools/mga2/player/game_library.c PROPERTIES
    COMPILE_DEFINITIONS "MGA2_GAME_VERSION=\"${MGA2_GAME_VERSION}\"")
  set_source_files_properties(${RT}/driver.c PROPERTIES
    COMPILE_DEFINITIONS "main=mga2_driver_main")
  target_sources(mga2_driver PRIVATE tools/mga2/player/mga2.manifest)
  foreach(MGA2_FILE IN ITEMS mga2 setup)
    set(MGA2_FILE_NAME "mga2.exe")
    set(MGA2_FILE_ABOUT "Metal Gear Acid 2 Recomp")
    if(MGA2_FILE STREQUAL "setup")
      set(MGA2_FILE_NAME "MetalGearAcid2-Setup.exe")
      set(MGA2_FILE_ABOUT "Metal Gear Acid 2 install assistant")
    endif()
    configure_file(tools/mga2/player/version.rc.in "${CMAKE_BINARY_DIR}/${MGA2_FILE}_version.rc" @ONLY)
  endforeach()
  target_sources(mga2_driver PRIVATE "${CMAKE_BINARY_DIR}/mga2_version.rc")
  # CMake only uses a .def file it finds in the sources for libraries.
  set(MGA2_EXPORTS "/DEF:${CMAKE_SOURCE_DIR}/tools/mga2/player/runtime_exports.def")
  target_link_options(mga2_driver PRIVATE
    /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup ${MGA2_EXPORTS})
else()
  target_link_libraries(mga2_driver PRIVATE mga2_game)
endif()
target_link_libraries(mga2_driver PRIVATE
  mga2_at3 mga2_savedata_crypto
  mfplat mfuuid gdi32 user32 dinput8 dxguid ole32 windowscodecs winmm xaudio2 bcrypt)
if(MGA2_ENABLE_D3D12)
  target_compile_definitions(mga2_driver PRIVATE SR_D3D12)
  target_link_libraries(mga2_driver PRIVATE SDL3::SDL3 d3d12 dxgi)
endif()
if(MGA2_ENABLE_VULKAN)
  target_compile_definitions(mga2_driver PRIVATE SR_SDL3VK)
  target_link_libraries(mga2_driver PRIVATE SDL3::SDL3 Vulkan::Vulkan delayimp)
  # Only a graphics driver brings vulkan-1.dll: without this, Windows refuses to start the game on
  # a PC that has none, whichever renderer is chosen.
  set(MGA2_VULKAN_LATE "/DELAYLOAD:vulkan-1.dll")
  target_link_options(mga2_driver PRIVATE "${MGA2_VULKAN_LATE}")
endif()
if(MGA2_ENABLE_D3D12 OR MGA2_ENABLE_VULKAN)
  add_custom_command(TARGET mga2_driver POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared>
            $<TARGET_FILE_DIR:mga2_driver>)
endif()
set_target_properties(mga2_driver PROPERTIES OUTPUT_NAME mga2)
if(NOT MGA2_PLAYER_RUNTIME)
  add_custom_command(TARGET mga2_driver POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MGA2_GEN_DIR}/mga2_image.bin"
            "$<TARGET_FILE_DIR:mga2_driver>/mga2_image.bin")
endif()
add_custom_command(TARGET mga2_driver POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${PSP_RECOMP_DIR}/assets"
          "$<TARGET_FILE_DIR:mga2_driver>/assets")

if(MGA2_PLAYER_RUNTIME)
  add_executable(mga2_setup WIN32 EXCLUDE_FROM_ALL
    tools/mga2/player/setup.c tools/mga2/player/unlzma.c tools/mga2/player/setup.manifest
    "${CMAKE_BINARY_DIR}/setup_version.rc")
  target_compile_definitions(mga2_setup PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS
    MGA2_VERSION="${MGA2_VERSION_NAME}")
  target_link_libraries(mga2_setup PRIVATE comctl32 gdi32 ole32 shell32 shlwapi user32 uuid)
endif()

include(CTest)
if(BUILD_TESTING)
  # The game driven by a script, one frame at a time (tools/mga2/tests/remote_control.c).
  get_target_property(MGA2_DRIVER_DEFINITIONS mga2_driver COMPILE_DEFINITIONS)
  get_target_property(MGA2_DRIVER_LIBRARIES mga2_driver LINK_LIBRARIES)
  get_target_property(MGA2_DRIVER_SOURCES mga2_driver SOURCES)
  get_target_property(MGA2_DRIVER_OPTIONS mga2_driver COMPILE_OPTIONS)
  list(TRANSFORM MGA2_DRIVER_DEFINITIONS
    REPLACE "^SR_MENU_POINTER=.*" "SR_MENU_POINTER=mga2_remote_pointer")
  list(FILTER MGA2_DRIVER_DEFINITIONS EXCLUDE REGEX "^SR_SOUND_FILTER=")
  list(APPEND MGA2_DRIVER_DEFINITIONS SR_SOUND_FILTER=mga2_remote_sound)
  add_executable(mga2_remote EXCLUDE_FROM_ALL
    ${MGA2_DRIVER_SOURCES} tools/mga2/tests/remote_control.c)
  add_dependencies(mga2_remote mga2_verify_toolkit)
  target_include_directories(mga2_remote PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_features(mga2_remote PRIVATE cxx_std_17)
  target_compile_options(mga2_remote PRIVATE ${MGA2_DRIVER_OPTIONS})
  target_compile_definitions(mga2_remote PRIVATE ${MGA2_DRIVER_DEFINITIONS})
  target_link_libraries(mga2_remote PRIVATE ${MGA2_DRIVER_LIBRARIES})
  target_link_options(mga2_remote PRIVATE ${MGA2_EXPORTS} ${MGA2_VULKAN_LATE})

  add_executable(mga2_card_mods_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/card_mods_test.cpp
    tools/mga2/card_mods.cpp
    tools/mga2/card_words.c
    tools/mga2/smooth_text.c
    ${RT}/texture_scaler.cpp
    ${PSP_RECOMP_DIR}/third_party/xbrz/xbrz.cpp
    ${RT}/settings_path.c)
  add_dependencies(mga2_card_mods_tests mga2_verify_toolkit)
  target_include_directories(mga2_card_mods_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_card_mods_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_features(mga2_card_mods_tests PRIVATE cxx_std_17)
  target_link_libraries(mga2_card_mods_tests PRIVATE ole32 windowscodecs)
  add_test(NAME mga2_card_mods
    COMMAND "${CMAKE_COMMAND}" -E env
      "MGA2_CARD_TEST_EXE=$<TARGET_FILE:mga2_card_mods_tests>"
      "${Python3_EXECUTABLE}" -m unittest tools.mga2.tests.test_card_mods_native)
  set_tests_properties(mga2_card_mods PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

  add_executable(mga2_atrac_stream_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/atrac_stream_test.c)
  add_dependencies(mga2_atrac_stream_tests mga2_verify_toolkit)
  target_include_directories(mga2_atrac_stream_tests PRIVATE "${RT}")
  add_test(NAME mga2_atrac_stream COMMAND mga2_atrac_stream_tests)

  add_executable(mga2_audio_buffer_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/audio_buffer_test.c
    ${RT}/audio_mixer.c)
  add_dependencies(mga2_audio_buffer_tests mga2_verify_toolkit)
  target_include_directories(mga2_audio_buffer_tests PRIVATE "${RT}")
  add_test(NAME mga2_audio_buffer COMMAND mga2_audio_buffer_tests)

  add_executable(mga2_ultrawide_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/ultrawide_test.c
    tools/mga2/ultrawide.c
    tools/mga2/wide_scene.c)
  add_dependencies(mga2_ultrawide_tests mga2_verify_toolkit)
  target_include_directories(mga2_ultrawide_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_ultrawide_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_ultrawide COMMAND mga2_ultrawide_tests)

  add_executable(mga2_menu_pointer_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/menu_pointer_test.c
    tools/mga2/menu_pointer.c
    tools/mga2/map_pointer.c
    tools/mga2/title_screen.c
    tools/mga2/letters.c
    tools/mga2/free_camera.c
    ${RT}/input_config.c
    ${RT}/settings_path.c)
  add_dependencies(mga2_menu_pointer_tests mga2_verify_toolkit)
  target_include_directories(mga2_menu_pointer_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_menu_pointer_tests PRIVATE
    _CRT_SECURE_NO_WARNINGS SR_MENU_MOUSE_DEFAULTS=1
    SR_MENU_POINTER=mga2_menu_pointer SR_ENABLE_KZL_TWIN_STICK=0)
  add_test(NAME mga2_menu_pointer COMMAND mga2_menu_pointer_tests)

  add_executable(mga2_button_icons_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/button_icons_test.c
    tools/mga2/button_icons.c
    ${RT}/input_config.c
    ${RT}/settings_path.c)
  add_dependencies(mga2_button_icons_tests mga2_verify_toolkit)
  target_include_directories(mga2_button_icons_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_button_icons_tests PRIVATE
    _CRT_SECURE_NO_WARNINGS SR_MENU_MOUSE_DEFAULTS=1 SR_ENABLE_KZL_TWIN_STICK=0)
  target_link_libraries(mga2_button_icons_tests PRIVATE gdi32)
  add_test(NAME mga2_button_icons COMMAND mga2_button_icons_tests)

  add_executable(mga2_ui_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/ui_test.c
    tools/mga2/save_picker.c
    tools/mga2/options_menu.c
    tools/mga2/link_notice.c
    tools/mga2/deck_lesson.c
    tools/mga2/quit_game.c
    tools/mga2/solid_eye.c
    tools/mga2/training_save.c
    tools/mga2/calm_arrow.c
    tools/mga2/film_stop.c
    tools/mga2/title_screen.c
    tools/mga2/letters.c
    tools/mga2/text_entry.c
    tools/mga2/first_game.c
    tools/mga2/save_words.c
    tools/mga2/skip_scene.c
    tools/mga2/smooth_text.c
    tools/mga2/hud_place.c
    tools/mga2/hud_edit.c
    tools/mga2/deck_find.c
    tools/mga2/autosave.c
    tools/mga2/card_labels.c
    tools/mga2/ui.c
    tools/mga2/renderer_start.c
    tools/mga2/crash_report.c
    ${RT}/graphics_config.c
    ${RT}/input_config.c
    ${RT}/settings_path.c)
  add_dependencies(mga2_ui_tests mga2_verify_toolkit)
  target_include_directories(mga2_ui_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_ui_tests PRIVATE
    _CRT_SECURE_NO_WARNINGS SR_MENU_MOUSE_DEFAULTS=1 SR_ENABLE_KZL_TWIN_STICK=0
    SR_SAVE_AUTO="AUTO")
  target_link_libraries(mga2_ui_tests PRIVATE gdi32)
  add_test(NAME mga2_ui COMMAND mga2_ui_tests)

  add_executable(mga2_music_export_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/music_export_test.c
    tools/mga2/music_export.c)
  add_dependencies(mga2_music_export_tests mga2_verify_toolkit)
  target_include_directories(mga2_music_export_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_music_export_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_music_export COMMAND mga2_music_export_tests)

  add_executable(mga2_texture_export_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/texture_export_test.c
    tools/mga2/texture_export.c
    tools/mga2/card_mods.cpp
    tools/mga2/card_words.c
    tools/mga2/smooth_text.c
    ${RT}/texture_scaler.cpp
    ${PSP_RECOMP_DIR}/third_party/xbrz/xbrz.cpp
    ${RT}/settings_path.c)
  add_dependencies(mga2_texture_export_tests mga2_verify_toolkit)
  target_include_directories(mga2_texture_export_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_texture_export_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_features(mga2_texture_export_tests PRIVATE cxx_std_17)
  target_link_libraries(mga2_texture_export_tests PRIVATE ole32 windowscodecs)
  add_test(NAME mga2_texture_export
    COMMAND "${CMAKE_COMMAND}" -E env
      "MGA2_TEXTURE_TEST_EXE=$<TARGET_FILE:mga2_texture_export_tests>"
      "${Python3_EXECUTABLE}" -m unittest tools.mga2.tests.test_texture_export_native)
  set_tests_properties(mga2_texture_export PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

  add_executable(mga2_easy_start_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/easy_start_test.c
    tools/mga2/easy_start.c)
  add_dependencies(mga2_easy_start_tests mga2_verify_toolkit)
  target_include_directories(mga2_easy_start_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_easy_start_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_easy_start COMMAND mga2_easy_start_tests)

  add_executable(mga2_crash_report_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/crash_report_test.c
    tools/mga2/crash_report.c)
  target_include_directories(mga2_crash_report_tests PRIVATE "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_crash_report_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_crash_report COMMAND mga2_crash_report_tests)

  add_executable(mga2_renderer_start_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/renderer_start_test.c
    tools/mga2/renderer_start.c
    tools/mga2/crash_report.c)
  target_include_directories(mga2_renderer_start_tests PRIVATE "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_renderer_start_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_renderer_start COMMAND mga2_renderer_start_tests)

  add_executable(mga2_hud_parts_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/hud_parts_test.c
    tools/mga2/hud_parts.c)
  target_include_directories(mga2_hud_parts_tests PRIVATE "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_hud_parts_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_hud_parts COMMAND mga2_hud_parts_tests)

  add_executable(mga2_hud_place_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/hud_place_test.c
    tools/mga2/hud_place.c)
  add_dependencies(mga2_hud_place_tests mga2_verify_toolkit)
  target_include_directories(mga2_hud_place_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_hud_place_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_hud_place COMMAND mga2_hud_place_tests)

  add_executable(mga2_stage_code_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/stage_code_test.c
    tools/mga2/stage_code.c)
  add_dependencies(mga2_stage_code_tests mga2_verify_toolkit)
  target_include_directories(mga2_stage_code_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_stage_code_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_stage_code COMMAND mga2_stage_code_tests)

  add_executable(mga2_film_mod_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/film_mod_test.c
    tools/mga2/film_mod.c)
  add_dependencies(mga2_film_mod_tests mga2_verify_toolkit)
  target_include_directories(mga2_film_mod_tests PRIVATE "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_film_mod_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(mga2_film_mod_tests PRIVATE mfplat mfuuid ole32)
  add_test(NAME mga2_film_mod COMMAND mga2_film_mod_tests)

  add_executable(mga2_picture_filter_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/picture_filter_test.c
    tools/mga2/picture_filter.c)
  target_include_directories(mga2_picture_filter_tests PRIVATE "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_picture_filter_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_picture_filter COMMAND mga2_picture_filter_tests)

  add_executable(mga2_card_words_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/card_words_test.c
    tools/mga2/card_words.c)
  target_include_directories(mga2_card_words_tests PRIVATE "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_card_words_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_card_words COMMAND mga2_card_words_tests)

  add_executable(mga2_smooth_text_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/smooth_text_test.c
    tools/mga2/smooth_text.c)
  add_dependencies(mga2_smooth_text_tests mga2_verify_toolkit)
  target_include_directories(mga2_smooth_text_tests PRIVATE "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_smooth_text_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_smooth_text COMMAND mga2_smooth_text_tests)

  add_executable(mga2_rumble_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/rumble_test.c
    tools/mga2/rumble.c)
  add_dependencies(mga2_rumble_tests mga2_verify_toolkit)
  target_include_directories(mga2_rumble_tests PRIVATE "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_rumble_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_rumble COMMAND mga2_rumble_tests)

  add_executable(mga2_interpreter_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/interpreter_test.cpp
    "${MGA2_RUNTIME_OVERLAY}/src/ref/interp.cpp")
  add_dependencies(mga2_interpreter_tests mga2_verify_toolkit)
  target_include_directories(mga2_interpreter_tests PRIVATE
    "${MGA2_RUNTIME_OVERLAY}/src/ref")
  add_test(NAME mga2_interpreter COMMAND mga2_interpreter_tests)

  add_executable(mga2_material_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/material_test.c
    tools/mga2/outline_policy.c
    ${RT}/ge.c)
  add_dependencies(mga2_material_tests mga2_verify_toolkit)
  target_include_directories(mga2_material_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_definitions(mga2_material_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_options(mga2_material_tests PRIVATE ${MGA2_FP_FLAGS})
  add_test(NAME mga2_material COMMAND mga2_material_tests)

  add_executable(mga2_mouse_input_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/mouse_input_test.c
    ${RT}/input_config.c
    ${RT}/settings_path.c)
  target_include_directories(mga2_mouse_input_tests PRIVATE "${RT}")
  target_compile_definitions(mga2_mouse_input_tests PRIVATE
    _CRT_SECURE_NO_WARNINGS SR_MENU_MOUSE_DEFAULTS=1 SR_ENABLE_KZL_TWIN_STICK=0)
  add_test(NAME mga2_mouse_input COMMAND mga2_mouse_input_tests)

  add_executable(mga2_input_config_tests EXCLUDE_FROM_ALL
    ${MGA2_RUNTIME_TESTS}/input_config_test.c
    ${RT}/input_config.c
    ${RT}/settings_path.c)
  target_include_directories(mga2_input_config_tests PRIVATE "${RT}")
  target_compile_definitions(mga2_input_config_tests PRIVATE
    _CRT_SECURE_NO_WARNINGS)
  add_test(NAME mga2_input_config COMMAND mga2_input_config_tests)

  add_executable(mga2_settings_mistakes_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/settings_mistakes_test.c
    ${RT}/graphics_config.c
    ${RT}/input_config.c
    ${RT}/settings_path.c)
  add_dependencies(mga2_settings_mistakes_tests mga2_verify_toolkit)
  target_include_directories(mga2_settings_mistakes_tests PRIVATE "${RT}")
  target_compile_definitions(mga2_settings_mistakes_tests PRIVATE
    _CRT_SECURE_NO_WARNINGS SR_MENU_MOUSE_DEFAULTS=1 SR_ENABLE_KZL_TWIN_STICK=0)
  add_test(NAME mga2_settings_mistakes COMMAND mga2_settings_mistakes_tests)

  if(MGA2_ENABLE_D3D12 OR MGA2_ENABLE_VULKAN)
    add_executable(mga2_gamepad_tests EXCLUDE_FROM_ALL
      tools/mga2/tests/gamepad_test.c
      ${RT}/input_config.c
      ${RT}/settings_path.c)
    add_dependencies(mga2_gamepad_tests mga2_verify_toolkit)
    target_include_directories(mga2_gamepad_tests PRIVATE "${RT}")
    target_compile_definitions(mga2_gamepad_tests PRIVATE
      _CRT_SECURE_NO_WARNINGS SR_MENU_MOUSE_DEFAULTS=1 SR_ENABLE_KZL_TWIN_STICK=0)
    target_link_libraries(mga2_gamepad_tests PRIVATE SDL3::SDL3 user32)
    add_custom_command(TARGET mga2_gamepad_tests POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:mga2_gamepad_tests>)
    add_test(NAME mga2_gamepad COMMAND mga2_gamepad_tests)
  endif()

  add_executable(mga2_display_state_tests EXCLUDE_FROM_ALL
    ${MGA2_RUNTIME_TESTS}/display_state_test.c
    ${RT}/display_state.c)
  target_include_directories(mga2_display_state_tests PRIVATE "${RT}")
  target_compile_options(mga2_display_state_tests PRIVATE ${MGA2_FP_FLAGS})
  add_test(NAME mga2_display_state COMMAND mga2_display_state_tests)

  add_executable(mga2_perf_stats_tests EXCLUDE_FROM_ALL
    ${MGA2_RUNTIME_TESTS}/perf_stats_test.c
    ${RT}/perf_stats.c)
  target_include_directories(mga2_perf_stats_tests PRIVATE "${RT}")
  target_compile_options(mga2_perf_stats_tests PRIVATE ${MGA2_FP_FLAGS})
  add_test(NAME mga2_perf_stats COMMAND mga2_perf_stats_tests)

  add_executable(mga2_ge_patch_math_tests EXCLUDE_FROM_ALL
    ${MGA2_RUNTIME_TESTS}/ge_patch_math_test.c)
  target_include_directories(mga2_ge_patch_math_tests PRIVATE "${RT}")
  target_compile_options(mga2_ge_patch_math_tests PRIVATE ${MGA2_FP_FLAGS})
  add_test(NAME mga2_ge_patch_math COMMAND mga2_ge_patch_math_tests)

  add_executable(mga2_graphics_config_tests EXCLUDE_FROM_ALL
    ${MGA2_RUNTIME_TESTS}/graphics_config_test.c
    ${RT}/graphics_config.c
    ${RT}/settings_path.c)
  target_include_directories(mga2_graphics_config_tests PRIVATE "${RT}")
  target_compile_definitions(mga2_graphics_config_tests PRIVATE
    _CRT_SECURE_NO_WARNINGS)
  target_compile_options(mga2_graphics_config_tests PRIVATE ${MGA2_FP_FLAGS})
  add_test(NAME mga2_graphics_config COMMAND mga2_graphics_config_tests)

  add_executable(mga2_outline_config_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/outline_config_test.c
    ${RT}/graphics_config.c
    ${RT}/settings_path.c)
  target_include_directories(mga2_outline_config_tests PRIVATE "${RT}")
  target_compile_definitions(mga2_outline_config_tests PRIVATE
    _CRT_SECURE_NO_WARNINGS)
  target_compile_options(mga2_outline_config_tests PRIVATE ${MGA2_FP_FLAGS})
  add_test(NAME mga2_outline_config COMMAND mga2_outline_config_tests)

  add_executable(mga2_outline_policy_tests EXCLUDE_FROM_ALL
    tools/mga2/tests/outline_policy_test.c
    tools/mga2/outline_policy.c)
  target_include_directories(mga2_outline_policy_tests PRIVATE
    "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
  target_compile_options(mga2_outline_policy_tests PRIVATE ${MGA2_FP_FLAGS})
  add_test(NAME mga2_outline_policy COMMAND mga2_outline_policy_tests)

  if(WIN32)
    add_executable(mga2_outline_software_ui_host EXCLUDE_FROM_ALL
      tools/mga2/tests/outline_software_ui_host.c
      ${RT}/graphics_settings.c
      ${RT}/graphics_config.c
      ${RT}/settings_path.c)
    target_include_directories(mga2_outline_software_ui_host PRIVATE "${RT}")
    target_compile_definitions(mga2_outline_software_ui_host PRIVATE
      _CRT_SECURE_NO_WARNINGS SR_SKIP_STARTUP_PRESENT=4000u)
    target_compile_options(mga2_outline_software_ui_host PRIVATE ${MGA2_FP_FLAGS})
    target_link_libraries(mga2_outline_software_ui_host PRIVATE user32 gdi32)
  endif()

  if(MGA2_ENABLE_D3D12 OR MGA2_ENABLE_VULKAN)
    add_executable(mga2_texture_scaler_tests EXCLUDE_FROM_ALL
      ${MGA2_RUNTIME_TESTS}/texture_scaler_test.cpp
      ${RT}/texture_scaler.cpp
      ${PSP_RECOMP_DIR}/third_party/xbrz/xbrz.cpp)
    target_include_directories(mga2_texture_scaler_tests PRIVATE "${RT}")
    target_compile_features(mga2_texture_scaler_tests PRIVATE cxx_std_17)
    target_compile_options(mga2_texture_scaler_tests PRIVATE ${MGA2_FP_FLAGS})
    add_test(NAME mga2_texture_scaler COMMAND mga2_texture_scaler_tests)
  endif()

  if(MGA2_ENABLE_D3D12)
    add_executable(mga2_d3d12_vertex_tests EXCLUDE_FROM_ALL
      ${MGA2_RUNTIME_TESTS}/d3d12_vertex_test.cpp
      ${RT}/gpu_d3d12/vertex.cpp
      ${RT}/gpu_d3d12/framebuffer_key.cpp
      ${RT}/gpu_d3d12/pipeline_key.cpp
      ${RT}/gpu_d3d12/shader_state.cpp
      ${RT}/gpu_d3d12/present_layout.cpp
      ${RT}/gpu_d3d12/texture_key.cpp)
    target_include_directories(mga2_d3d12_vertex_tests PRIVATE "${RT}")
    target_compile_definitions(mga2_d3d12_vertex_tests PRIVATE
      _CRT_SECURE_NO_WARNINGS)
    target_compile_features(mga2_d3d12_vertex_tests PRIVATE cxx_std_17)
    target_compile_options(mga2_d3d12_vertex_tests PRIVATE ${MGA2_FP_FLAGS})
    add_test(NAME mga2_d3d12_vertex COMMAND mga2_d3d12_vertex_tests)
  endif()

  if(MGA2_ENABLE_VULKAN)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(mga2_vulkan_shader_state_tests EXCLUDE_FROM_ALL
      ${MGA2_RUNTIME_TESTS}/vulkan_shader_state_test.c
      tools/mga2/outline_policy.c
      ${RT}/gpu_sdl3vk/shader_state.c)
    target_include_directories(mga2_vulkan_shader_state_tests PRIVATE
      "${RT}" "${CMAKE_SOURCE_DIR}/tools/mga2")
    target_compile_options(mga2_vulkan_shader_state_tests PRIVATE
      ${MGA2_FP_FLAGS})
    add_test(NAME mga2_vulkan_shader_state
      COMMAND mga2_vulkan_shader_state_tests)
    add_test(NAME mga2_vulkan_validator
      COMMAND ${Python3_EXECUTABLE} -m unittest
        tools.mga2.tests.test_validate_vulkan)
    set_tests_properties(mga2_vulkan_validator PROPERTIES
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
  endif()
  foreach(test_target IN ITEMS
      mga2_display_state_tests mga2_perf_stats_tests mga2_ge_patch_math_tests
      mga2_graphics_config_tests mga2_outline_config_tests mga2_outline_policy_tests
      mga2_outline_software_ui_host
      mga2_texture_scaler_tests mga2_d3d12_vertex_tests mga2_vulkan_shader_state_tests)
    if(TARGET ${test_target})
      add_dependencies(${test_target} mga2_verify_toolkit)
    endif()
  endforeach()
endif()
