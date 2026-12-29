cmake_minimum_required(VERSION 3.16.0 FATAL_ERROR)

# Set the project version and language
project(Starship VERSION 2.0.0 LANGUAGES C CXX ASM)
include(FetchContent)

set(NATO_PHONETIC_ALPHABET
  "Alfa" "Bravo" "Charlie" "Delta" "Echo" "Foxtrot" "Golf" "Hotel"
  "India" "Juliett" "Kilo" "Lima" "Mike" "November" "Oscar" "Papa"
  "Quebec" "Romeo" "Sierra" "Tango" "Uniform" "Victor" "Whiskey"
  "Xray" "Yankee" "Zulu"
)

# Get the patch version number from the project version
math(EXPR PATCH_INDEX "${PROJECT_VERSION_PATCH}")

# Use the patch number to select the correct word
list(GET NATO_PHONETIC_ALPHABET ${PATCH_INDEX} PROJECT_PATCH_WORD)

set(PROJECT_BUILD_NAME "Barnard ${PROJECT_PATCH_WORD}" CACHE STRING "" FORCE)
set(PROJECT_TEAM "SonicDcer & Lywx" CACHE STRING "" FORCE)

# @coop: the version above is Starship's. What people see in the details of Starship.exe and of the AppImage is this fork's
# (include/coop_version.h): 1.4, and 1, 4, 0, 0 for Windows
file(STRINGS include/coop_version.h COOP_VERSION REGEX "^#define COOP_VERSION ")
string(REGEX MATCH "[0-9]+([.][0-9]+)*" COOP_VERSION "${COOP_VERSION}")
string(REPLACE "." ";" COOP_VERSION_NUMBERS "${COOP_VERSION}.0.0.0")
list(SUBLIST COOP_VERSION_NUMBERS 0 4 COOP_VERSION_NUMBERS)
list(JOIN COOP_VERSION_NUMBERS ", " COOP_VERSION_NUMBERS)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS include/coop_version.h)

if(APPLE)
  enable_language(OBJCXX)
endif()

# Set the minimum version of CMake and the deployment target for macOS
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum OS X deployment version")

# Set the C++ standard and enable the MSVC parallel build option
set(CMAKE_CXX_STANDARD 20 CACHE STRING "The C++ standard to use")
set(CMAKE_C_STANDARD 11 CACHE STRING "The C standard to use")
#add_compile_options(-fsanitize=address)
#add_link_options(-fsanitize=address)

# Add a custom module path to locate additional CMake modules
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_SOURCE_DIR}/cmake/modules/")
set(YAML_CPP_STATIC_DEFINE ON)
add_compile_definitions(YAML_CPP_STATIC_DEFINE)

if (WIN32)
include(cmake/automate-vcpkg.cmake)
set(VCPKG_TRIPLET x64-windows-static)
set(VCPKG_TARGET_TRIPLET x64-windows-static)
vcpkg_bootstrap()
vcpkg_install_packages(zlib bzip2 libzip libpng sdl2 glew glfw3 nlohmann-json tinyxml2 spdlog libogg libvorbis openxr-loader)

set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ${PROJECT_NAME})
set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_DEBUGGER_WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

if (MSVC)
set(CPP "${CMAKE_C_COMPILER}" "/EP")
else()
set(CPP "${CMAKE_C_COMPILER}" "-E" "-P" "-Wno-trigraphs" "-x" "c")
endif()

if(IOS)
set(PLATFORM "OS64")
include(cmake/ios.toolchain.cmake)
add_compile_definitions(
    PLATFORM_IOS=1
)
set(CMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "YOUR_TEAM_ID")
set(PROJECT_ID "dev.net64.game")
endif()

################################################################################
# Set target arch type if empty. Visual studio solution generator provides it.
################################################################################
if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
    if(NOT CMAKE_VS_PLATFORM_NAME)
        set(CMAKE_VS_PLATFORM_NAME "x64")
    endif()
    message("${CMAKE_VS_PLATFORM_NAME} architecture in use")

    if(NOT ("${CMAKE_VS_PLATFORM_NAME}" STREQUAL "x64"
        OR "${CMAKE_VS_PLATFORM_NAME}" STREQUAL "Win32"))
        message(FATAL_ERROR "${CMAKE_VS_PLATFORM_NAME} arch is not supported!")
    endif()
endif()

################################################################################
# Global configuration types
################################################################################
if (CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
set(CMAKE_C_FLAGS_DEBUG "-g -ffast-math -DDEBUG")
set(CMAKE_CXX_FLAGS_DEBUG "-g -ffast-math -DDEBUG")
set(CMAKE_C_FLAGS_RELEASE "-O3 -ffast-math -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -ffast-math -DNDEBUG")
else()
set(CMAKE_C_FLAGS_RELEASE "-O2 -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
set(CMAKE_OBJCXX_FLAGS_RELEASE "-O2 -DNDEBUG")
endif()

# Set game compilation version
set(VERSION us)
set(USE_NETWORKING OFF)
set(SKIP_XCODE_VERSION_CHECK ON)

# Add compile definitions for the target
add_compile_definitions(
    VERSION_US=1
    ENABLE_RUMBLE=1
    F3DEX_GBI=1
    _LANGUAGE_C
    _USE_MATH_DEFINES
    CIMGUI_DEFINE_ENUMS_AND_STRUCTS
    NON_MATCHING=1
    NON_EQUIVALENT=1
	AVOID_UB=1
    GBI_FLOATS=1
)

# Find necessary libraries
if (UNIX AND NOT APPLE AND NOT ANDROID)
find_package(OpenGL REQUIRED)
# libOpenGL and libGL have the same functions, but only libGL is on every system with a desktop: without the other one (Ubuntu's
# and Debian's GNOME don't bring libopengl0) the game wouldn't start at all. libultraship links what is named here
find_library(LIBGL_ON_EVERY_DESKTOP NAMES GL)
if (LIBGL_ON_EVERY_DESKTOP)
    set(OPENGL_opengl_LIBRARY "${LIBGL_ON_EVERY_DESKTOP}" CACHE FILEPATH "libGL in place of libOpenGL" FORCE)
endif()
endif()

configure_file( ${CMAKE_CURRENT_SOURCE_DIR}/properties.h.in ${CMAKE_CURRENT_SOURCE_DIR}/properties.h @ONLY)

# Include directories
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# Collect source files to build the executable
file(GLOB_RECURSE ALL_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    # "src/assets/*.c"
    "src/audio/*.c"
    "src/audio/*.h"
    "src/engine/*.c"
    "src/engine/*.h"
    "src/libultra/io/aisetfreq.c"
    "src/libultra/gu/sqrtf.c"
    "src/libultra/gu/mtxutil.c"
    "src/libultra/gu/ortho.c"
    "src/overlays/*.c"
    "src/overlays/*.h"
    "src/port/*.h"
    "src/port/*.c"
    "src/port/*.cpp"
    "src/sys/*.c"
    "src/sys/*.h"
    "src/1FA60.c"
    "src/buffers.c"
    "src/dmatable.c"
    "src/libc_math64.c"
    "src/libc_sprintf.c"
    "Resource.rc"
)

# Exclude specific files from the ALL_FILES list
list(FILTER ALL_FILES EXCLUDE REGEX ".*.inc.c")

list(FILTER ALL_FILES EXCLUDE REGEX "src/engine/fox_colheaders.c")
list(FILTER ALL_FILES EXCLUDE REGEX "src/engine/fox_edata_info.c")
list(FILTER ALL_FILES EXCLUDE REGEX "src/engine/fox_rcp_setup.c")
list(FILTER ALL_FILES EXCLUDE REGEX "src/engine/fox_load_inits.c")
list(FILTER ALL_FILES EXCLUDE REGEX "src/overlays/ovl_ending/fox_end2_data.c")
list(FILTER ALL_FILES EXCLUDE REGEX "src/sys/sys_timer.c")
list(FILTER ALL_FILES EXCLUDE REGEX "src/sys/sys_fault.c")
list(FILTER ALL_FILES EXCLUDE REGEX "src/mods/object_ram.c")

# @coop: save states copy every variable of the game's own code; this puts them in sections of their own. (@lan: a game
# together over the network begins with them, too)
set(SAVESTATE_GAME_FILES ${ALL_FILES})
list(FILTER SAVESTATE_GAME_FILES INCLUDE REGEX "^src/(engine|overlays|sys|audio|mods|port/mods)/.*\\.c$|^src/[^/]*\\.c$")
if (MSVC)
    set_source_files_properties(${SAVESTATE_GAME_FILES} PROPERTIES
        COMPILE_OPTIONS "/FI${CMAKE_CURRENT_SOURCE_DIR}/src/port/SaveStateSections.h")
elseif (ANDROID OR (CMAKE_C_COMPILER_ID STREQUAL "Clang" AND CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    set_source_files_properties(${SAVESTATE_GAME_FILES} PROPERTIES
        COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/src/port/SaveStateSections.h")
    set(SAVESTATE_ELF_SECTIONS ON)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # GCC has nothing like it, but the usual linker can do it afterwards
    set(SAVESTATE_LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/SaveStateSections.ld")
    # (link-time optimization would put them all into files of its own)
    set_source_files_properties(${SAVESTATE_GAME_FILES} PROPERTIES COMPILE_OPTIONS "-fno-lto")
    foreach (FILE IN LISTS SAVESTATE_GAME_FILES)
        # (Ninja Multi-Config has a folder for the configuration in between)
        string(APPEND SAVESTATE_DATA "    *${PROJECT_NAME}.dir/*${FILE}.o(.data .data.rel .data.rel.local)\n")
        string(APPEND SAVESTATE_BSS "    *${PROJECT_NAME}.dir/*${FILE}.o(.bss COMMON)\n")
    endforeach()
    configure_file(src/port/SaveStateSections.ld.in "${SAVESTATE_LINKER_SCRIPT}" @ONLY)
    include(CheckCSourceCompiles)
    set(CMAKE_REQUIRED_LINK_OPTIONS "-Wl,-T,${SAVESTATE_LINKER_SCRIPT}")
    check_c_source_compiles("extern char __start_gdata[], __stop_gbss[]; int main(void) { return __start_gdata == __stop_gbss; }"
        SAVESTATE_ELF_SECTIONS)
    unset(CMAKE_REQUIRED_LINK_OPTIONS)
    if (NOT SAVESTATE_ELF_SECTIONS)
        message(WARNING "This linker can't put the game's variables in sections of their own: no save states, and no "
                        "playing over the network")
        unset(SAVESTATE_LINKER_SCRIPT)
    endif()
endif()
if (SAVESTATE_ELF_SECTIONS)
    set_source_files_properties(src/port/SaveState.cpp PROPERTIES COMPILE_DEFINITIONS STARSHIP_ELF_SECTIONS)
endif()

if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(IOS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/ios)

    set(STORYBOARD_FILE ${IOS_DIR}/Launch.storyboard)
    set(IMAGE_FILES ${IOS_DIR}/PoweredBy.png)
    set(ICON_FILES ${IOS_DIR}/Icon.png)

    list(APPEND ALL_FILES ${STORYBOARD_FILE} ${IMAGE_FILES} ${ICON_FILES})

    add_executable(${PROJECT_NAME} ${ALL_FILES})
    set_xcode_property(${PROJECT_NAME} PRODUCT_BUNDLE_IDENTIFIER ${PROJECT_ID} All)
    set_target_properties(
        ${PROJECT_NAME}
        PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${IOS_DIR}/plist.in
        RESOURCE "${IMAGE_FILES};${STORYBOARD_FILE};${ICON_FILES}"
    )
elseif (CMAKE_SYSTEM_NAME STREQUAL "Android")
    # @quest: a shared library: the app's Java part (android/) loads it and calls its SDL_main
    add_library(${PROJECT_NAME} SHARED ${ALL_FILES})
else()
    add_executable(${PROJECT_NAME} ${ALL_FILES})
endif()

# @lan: a number for the game's own sources. Copies built from others can't play together, whatever their version says (CoopNet.cpp)
file(GLOB_RECURSE COOP_GAME_FILES CONFIGURE_DEPENDS include/*.h src/audio/*.[ch] src/engine/*.[ch] src/overlays/*.[ch] src/sys/*.[ch]
     src/port/CoopRecord.* src/port/net/*)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/coop_game_sources.h"
    COMMAND ${CMAKE_COMMAND} "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/coop_game_sources.h"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/game_sources.cmake"
    DEPENDS ${COOP_GAME_FILES} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/game_sources.cmake"
    COMMENT "A number for the game's sources" VERBATIM)
target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/coop_game_sources.h")

################################################################################
# MSVC runtime library
################################################################################
if (MSVC)
  if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
	  get_property(MSVC_RUNTIME_LIBRARY_DEFAULT TARGET ${PROJECT_NAME} PROPERTY MSVC_RUNTIME_LIBRARY)
	  if("${CMAKE_VS_PLATFORM_NAME}" STREQUAL "x64")
		  string(CONCAT "MSVC_RUNTIME_LIBRARY_STR"
			  $<$<CONFIG:Debug>:
                MultiThreadedDebug
			  >
			  $<$<CONFIG:Release>:
                MultiThreaded
			  >
			  $<$<NOT:$<OR:$<CONFIG:Debug>,$<CONFIG:Release>>>:${MSVC_RUNTIME_LIBRARY_DEFAULT}>
		  )
	  elseif("${CMAKE_VS_PLATFORM_NAME}" STREQUAL "Win32")
		  string(CONCAT "MSVC_RUNTIME_LIBRARY_STR"
			  $<$<CONFIG:Debug>:
				  MultiThreadedDebug
			  >
			  $<$<CONFIG:Release>:
				  MultiThreaded
			  >
			  $<$<NOT:$<OR:$<CONFIG:Debug>,$<CONFIG:Release>>>:${MSVC_RUNTIME_LIBRARY_DEFAULT}>
		  )
	  endif()
	  set_target_properties(${PROJECT_NAME} PROPERTIES MSVC_RUNTIME_LIBRARY ${MSVC_RUNTIME_LIBRARY_STR})
  endif()
endif()

#=================== SSE2NEON ===================
# @quest: only ARM processors need it (src/audio/mixer.c). The file sometimes arrives empty, and then the mixer fails to
# compile. So it's checked, and tried again; a good one isn't downloaded a second time
set(SSE2NEON_DIR ${CMAKE_BINARY_DIR}/_deps/sse2neon)
set(SSE2NEON_SHA256 932e41317cc325846256695d2aa83812ff6b6d065c8994b73a461efaf1f10bc3)
foreach(SSE2NEON_TRY RANGE 1 4)
    set(SSE2NEON_HAVE "none")
    if(EXISTS "${SSE2NEON_DIR}/sse2neon.h")
        file(SHA256 "${SSE2NEON_DIR}/sse2neon.h" SSE2NEON_HAVE)
    endif()
    if(SSE2NEON_HAVE STREQUAL SSE2NEON_SHA256)
        break()
    endif()
    if(SSE2NEON_TRY EQUAL 4)
        if(APPLE OR CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
            message(FATAL_ERROR "Couldn't download sse2neon.h. Check the internet connection and configure again.")
        endif()
        break()
    endif()
    if(SSE2NEON_TRY GREATER 1)
        execute_process(COMMAND ${CMAKE_COMMAND} -E sleep 3)
    endif()
    file(DOWNLOAD "https://raw.githubusercontent.com/DLTcollab/sse2neon/2272251cc3ad9cba8b8c47c4065811cfb396b802/sse2neon.h" "${SSE2NEON_DIR}/sse2neon.h")
endforeach()

include_directories(${SSE2NEON_DIR})

FetchContent_Declare(
    dr_libs
    GIT_REPOSITORY https://github.com/mackron/dr_libs.git
	GIT_TAG da35f9d6c7374a95353fd1df1d394d44ab66cf01
)
FetchContent_MakeAvailable(dr_libs)

#==============================================================================#
# Libultraship Integration                                                     #
#==============================================================================#

include_directories(
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_BINARY_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/include
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/include/libultraship
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/log
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/debug
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/menu
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/utils
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/utils/binarytools
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/config
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/resource
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/resource/type
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/resource/factory
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/audio
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/window
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/window/gui
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/config
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/public
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/public/libultra
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/public/bridge
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/extern
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/extern/tinyxml2
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/libultraship/Lib/
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/libultraship/Lib/libjpeg/include/
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/libultraship/Lib/spdlog/include/
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/graphic/Fast3D/U64/PR
  ${CMAKE_CURRENT_SOURCE_DIR}/libultraship/src/graphic
  ${SDL2_INCLUDE_DIRS}
  ${GLEW_INCLUDE_DIRS}
  ${dr_libs_SOURCE_DIR}
)

# Our libultraship changes are kept as patches so the submodule can stay on the upstream commit. Each is made on top of
# the ones before it, and they are applied in this order:
#   libultraship-coop-unleashed.patch  Starship: Co-op Unleashed, exactly as in the co-op game (split screen, player
#                                      windows, post effects, lights, stereo 3D)
#   libultraship-frame-vr.patch        VR, the way Starship-VR (SgtBilko76, RionRage edition) draws it: each eye runs
#                                      the game's own frame with the eye's projection, 2D on a virtual screen; on
#                                      Direct3D 11, with the post effects and lights for each eye
#   libultraship-coop-views.patch      Aria's fixes for the players' views: anti-aliasing works in them, and OpenGL
#                                      shows them as sharp and as bright as Direct3D
#   libultraship-texture-cache.patch   libultraship's own later fix for a rare crash: a texture that was removed from
#                                      the cache was still written to, in memory that belonged to something else by then
#   libultraship-vr-menu.patch         Aria's fix for the headset's menu: it is drawn apart from the monitor's, so its
#                                      menus open, its pointer goes where the controller points, and the monitor goes on
#                                      showing the game. In VR, gamepads can't open the monitor's menu
#   libultraship-quest.patch           for the Quest 3 app: the libraries Android needs, and for OpenGL (ES) the scenery
#                                      that fades in and the lights (Starship-VR's, by RionRage). Also quicker drawing
#                                      code, for the PC too
#   libultraship-ar.patch              for AR on the Quest 3 (OpenGL ES): the game behind a window in the room, or as a
#                                      miniature with soft edges and nothing around it
#   libultraship-save-settings.patch   the settings aren't lost any more if the game or the power ends while they are saved
#   libultraship-ar-fixes.patch        AR: the miniature's ground covers nothing that belongs in front of it, and the
#                                      miniature can be seen from farther away
#   libultraship-post-effects.patch    the post effects also work when one picture fills the window (one player, versus mode)
#                                      without anti-aliasing: they need a frame of their own
#   libultraship-mobile.patch          for phones and tablets: the menu as a panel on top of the picture, in the size that a finger
#                                      needs, and the lights there too
# The last patch that is already in shows how far this libultraship got; only the ones after it are applied.
set(LUS_PATCHES
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-coop-unleashed.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-frame-vr.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-coop-views.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-texture-cache.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-vr-menu.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-quest.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-ar.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-save-settings.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-ar-fixes.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-post-effects.patch
    ${CMAKE_CURRENT_SOURCE_DIR}/patches/libultraship-mobile.patch)
list(LENGTH LUS_PATCHES LUS_PATCH_COUNT)
set(LUS_PATCHES_IN 0)
set(LUS_PATCH_INDEX ${LUS_PATCH_COUNT})
while(LUS_PATCH_INDEX GREATER 0)
    math(EXPR LUS_PATCH_INDEX "${LUS_PATCH_INDEX} - 1")
    list(GET LUS_PATCHES ${LUS_PATCH_INDEX} LUS_PATCH)
    execute_process(COMMAND git apply --reverse --check ${LUS_PATCH}
                    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/libultraship
                    RESULT_VARIABLE LUS_PATCH_ALREADY_APPLIED OUTPUT_QUIET ERROR_QUIET)
    if(LUS_PATCH_ALREADY_APPLIED EQUAL 0)
        math(EXPR LUS_PATCHES_IN "${LUS_PATCH_INDEX} + 1")
        break()
    endif()
endwhile()
set(LUS_PATCH_INDEX ${LUS_PATCHES_IN})
while(LUS_PATCH_INDEX LESS LUS_PATCH_COUNT)
    list(GET LUS_PATCHES ${LUS_PATCH_INDEX} LUS_PATCH)
    execute_process(COMMAND git apply --whitespace=nowarn ${LUS_PATCH}
                    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/libultraship
                    RESULT_VARIABLE LUS_PATCH_RESULT)
    if(NOT LUS_PATCH_RESULT EQUAL 0)
        message(FATAL_ERROR "Couldn't apply ${LUS_PATCH} to libultraship. Run "
                            "'git submodule update --init --force' and 'git -C libultraship clean -fd' "
                            "for a clean libultraship (changes of your own in it are lost), and configure again.")
    endif()
    get_filename_component(LUS_PATCH_NAME ${LUS_PATCH} NAME)
    message(STATUS "Applied ${LUS_PATCH_NAME} to libultraship")
    math(EXPR LUS_PATCH_INDEX "${LUS_PATCH_INDEX} + 1")
endwhile()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${LUS_PATCHES})

add_subdirectory(libultraship ${CMAKE_CURRENT_SOURCE_DIR}/libultraship)
add_dependencies(${PROJECT_NAME} libultraship)
target_link_libraries(${PROJECT_NAME} PRIVATE libultraship)

# VR (Windows): OpenXR on libultraship's Direct3D 11 renderer (XR_KHR_D3D11_enable). The loader is linked statically
# from vcpkg (openxr-loader), so no extra DLL ships.
if (WIN32)
    find_package(OpenXR CONFIG REQUIRED)
    target_link_libraries(${PROJECT_NAME} PRIVATE OpenXR::openxr_loader d3d11 d3dcompiler)
    target_compile_definitions(${PROJECT_NAME} PRIVATE ENABLE_VR=1)
    # @quest: the Quest's own way of drawing VR, tried on a PC. With -DUSE_OPENGLES=ON; not for playing
    option(VR_OPENGL "VR on OpenGL instead of Direct3D 11" OFF)
    if (VR_OPENGL)
        find_package(GLEW REQUIRED)
        target_link_libraries(${PROJECT_NAME} PRIVATE GLEW::GLEW opengl32)
        target_compile_definitions(${PROJECT_NAME} PRIVATE VR_OPENGL=1)
    endif()
elseif (ANDROID)
    option(ANDROID_HEADSET "The app for a headset. Off: the one for phones and tablets" ON)
    if (ANDROID_HEADSET)
        # @quest: OpenXR on OpenGL ES. The loader comes with the app's Java part (android/app/build.gradle)
        find_package(OpenXR CONFIG REQUIRED)
        target_link_libraries(${PROJECT_NAME} PRIVATE OpenXR::openxr_loader)
        target_compile_definitions(${PROJECT_NAME} PRIVATE ENABLE_VR=1)
    else()
        # @mobile: nothing of the headset's is in it, as on Linux (android/mobile/build.gradle)
        target_compile_definitions(${PROJECT_NAME} PRIVATE HANDHELD=1)
    endif()
endif()

if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        "$<$<CONFIG:Debug>:"
            "_DEBUG;"
            "_CRT_SECURE_NO_WARNINGS;"
            "ENABLE_DX11;"
        ">"
        "$<$<CONFIG:Release>:"
            "NDEBUG"
        ">"
        "INCLUDE_GAME_PRINTF;"
        "UNICODE;"
        "_UNICODE;"
        "_CRT_SECURE_NO_WARNINGS;"
        "_SILENCE_ALL_MS_EXT_DEPRECATION_WARNINGS;"
    )
    add_compile_definitions(STORMLIB_NO_AUTO_LINK)
	set(STORMLIB_NO_AUTO_LINK ON)
elseif (CMAKE_SYSTEM_NAME STREQUAL "CafeOS")
	target_compile_definitions(${PROJECT_NAME} PRIVATE
		"$<$<CONFIG:Debug>:"
			"_DEBUG"
		">"
		"$<$<CONFIG:Release>:"
			"NDEBUG"
		">"
        "SPDLOG_ACTIVE_LEVEL=3;"
		"SPDLOG_NO_THREAD_ID;"
        "SPDLOG_NO_TLS;"
		"STBI_NO_THREAD_LOCALS;"
	)
elseif ("${CMAKE_CXX_COMPILER_ID}" MATCHES "GNU|Clang|AppleClang")
	target_compile_definitions(${PROJECT_NAME} PRIVATE
		"$<$<CONFIG:Debug>:"
			"_DEBUG"
		">"
		"$<$<CONFIG:Release>:"
			"NDEBUG"
		">"
        "$<$<BOOL:${BUILD_CROWD_CONTROL}>:ENABLE_CROWD_CONTROL>"
		"SPDLOG_ACTIVE_LEVEL=0;"
		"_CONSOLE;"
		"_CRT_SECURE_NO_WARNINGS;"
		"UNICODE;"
		"_UNICODE"
	)
endif()


if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
    find_package(Ogg CONFIG REQUIRED)
    link_libraries(Ogg::ogg)

    find_package(Vorbis CONFIG REQUIRED)
    link_libraries(Vorbis::vorbisfile)
	set(ADDITIONAL_LIBRARY_DEPENDENCIES
        "$<$<BOOL:${USE_NETWORKING}>:SDL2_net::SDL2_net-static>"
        "Ogg::ogg"
        "Vorbis::vorbis"
        "Vorbis::vorbisenc"
        "Vorbis::vorbisfile"
    )
elseif(CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
    find_package(SDL2)
	find_package(Vorbis REQUIRED)
	link_libraries(Vorbis::vorbisfile)
	find_package(Ogg REQUIRED)
	link_libraries(Ogg::ogg)
    set(ADDITIONAL_LIBRARY_DEPENDENCIES
        -lglad
        SDL2::SDL2
        "Ogg::ogg"
        "Vorbis::vorbisfile"
    )
elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
    # SDL, Ogg and Vorbis are built by libultraship/cmake/dependencies/android.cmake
    set(ADDITIONAL_LIBRARY_DEPENDENCIES
        SDL2::SDL2
        ogg
        vorbis
        vorbisenc
        vorbisfile
        android
        log
        EGL
        $<$<BOOL:${ANDROID_HEADSET}>:mediandk> # @ar: the video encoder, for the live view on a tablet
    )
elseif(CMAKE_SYSTEM_NAME STREQUAL "CafeOS")
    set(ADDITIONAL_LIBRARY_DEPENDENCIES
        "$<$<CONFIG:Debug>:-Wl,--wrap=abort>"
    )
    target_include_directories(${PROJECT_NAME} PRIVATE
        ${DEVKITPRO}/portlibs/wiiu/include/
    )
else()
    find_package(Ogg REQUIRED)
    find_package(Vorbis REQUIRED)
 	set(ADDITIONAL_LIBRARY_DEPENDENCIES
        "$<$<BOOL:${USE_NETWORKING}>:SDL2_net::SDL2_net>"
        "Ogg::ogg"
        "Vorbis::vorbis"
        "Vorbis::vorbisenc"
        "Vorbis::vorbisfile"
	)
endif()

if(USE_NETWORKING)
    if(MSVC)
        vcpkg_install_packages(sdl2-net)
    endif()
    find_package(SDL2_net REQUIRED)
    include_directories(${SDL2_NET_INCLUDE_DIRS})
    target_link_libraries(${PROJECT_NAME} PRIVATE SDL2_net::SDL2_net)
    target_compile_definitions(${PROJECT_NAME} PRIVATE USE_NETWORKING)
endif()

option(USE_STANDALONE "Build as a standalone executable" OFF)
option(BUILD_STORMLIB "Build with StormLib support" OFF)

option(BUILD_SM64 "Build with Super Mario 64 support" OFF)
option(BUILD_MK64 "Build with Mario Kart 64 support" OFF)
option(BUILD_FZERO "Build with F-Zero X support" OFF)
# @coop: Torch, which reads the ROM, copied all of it for every piece that it found, and never looked at the copy. Without that, the
# game's first start takes about a quarter of the time. It makes the same files, so a Torch that can't be patched does no harm
set(TORCH_PATCH ${CMAKE_CURRENT_SOURCE_DIR}/patches/torch-rom-copy.patch)
execute_process(COMMAND git apply --reverse --check ${TORCH_PATCH}
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tools/Torch
                RESULT_VARIABLE TORCH_PATCH_ALREADY_APPLIED OUTPUT_QUIET ERROR_QUIET)
if(NOT TORCH_PATCH_ALREADY_APPLIED EQUAL 0)
    execute_process(COMMAND git apply --whitespace=nowarn ${TORCH_PATCH}
                    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tools/Torch
                    RESULT_VARIABLE TORCH_PATCH_RESULT)
    if(TORCH_PATCH_RESULT EQUAL 0)
        message(STATUS "Applied torch-rom-copy.patch to Torch")
    else()
        message(WARNING "Couldn't apply ${TORCH_PATCH} to Torch: it will read a ROM more slowly")
    endif()
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${TORCH_PATCH})
add_subdirectory(tools/Torch)
if(ANDROID)
    # Torch sets its own compile options: keep this computer's folder names out of the app here too
    target_compile_options(torch PRIVATE "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
endif()
target_link_libraries(${PROJECT_NAME} PRIVATE torch "${ADDITIONAL_LIBRARY_DEPENDENCIES}")

if(CMAKE_SYSTEM_NAME MATCHES "NintendoSwitch")

nx_generate_nacp(${PROJECT_NAME}.nacp
   NAME "${PROJECT_NAME}"
   AUTHOR "${PROJECT_TEAM}"
   VERSION "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}"
)

nx_create_nro(${PROJECT_NAME}
    NACP ${PROJECT_NAME}.nacp
    ICON ${CMAKE_CURRENT_SOURCE_DIR}/nx-logo.jpg
)

INSTALL(FILES ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.nro DESTINATION . COMPONENT ${PROJECT_NAME})
endif()

################################################################################
# Compile and link options
################################################################################
if(MSVC)
  if("${CMAKE_VS_PLATFORM_NAME}" STREQUAL "x64")
      target_compile_options(${PROJECT_NAME} PRIVATE
          $<$<CONFIG:Debug>:
              /w;
              /Od;
              /MTd
          >
          $<$<CONFIG:Release>:
              /Oi;
              /Gy;
              /W3;
              /MT
          >
          /permissive-;
          /MP;
          ${DEFAULT_CXX_DEBUG_INFORMATION_FORMAT};
          ${DEFAULT_CXX_EXCEPTION_HANDLING}
      )
      target_compile_options(${PROJECT_NAME} PRIVATE  $<$<CONFIG:Debug>:/ZI;>)
      target_compile_options(${PROJECT_NAME} PRIVATE  $<$<CONFIG:Release>:/Zi;>)
  elseif("${CMAKE_VS_PLATFORM_NAME}" STREQUAL "Win32")
      target_compile_options(${PROJECT_NAME} PRIVATE
          $<$<CONFIG:Debug>:
              /MTd
          >
          $<$<CONFIG:Release>:
              /O2;
              /Oi;
              /Gy;
              /MT
          >
          /permissive-;
          /MP;
          /w;
          ${DEFAULT_CXX_DEBUG_INFORMATION_FORMAT};
          ${DEFAULT_CXX_EXCEPTION_HANDLING}
      )
  endif()
  if("${CMAKE_VS_PLATFORM_NAME}" STREQUAL "x64")
      target_link_options(${PROJECT_NAME} PRIVATE
          $<$<CONFIG:Debug>:
              /INCREMENTAL
          >
          $<$<CONFIG:Release>:
              /OPT:REF;
              /OPT:ICF;
              /INCREMENTAL:NO;
              /FORCE:MULTIPLE
          >
          /MANIFEST:NO;
          /DEBUG;
          /SUBSYSTEM:WINDOWS
      )
  elseif("${CMAKE_VS_PLATFORM_NAME}" STREQUAL "Win32")
      target_link_options(${PROJECT_NAME} PRIVATE
          $<$<CONFIG:Debug>:
              /STACK:8777216
          >
          $<$<CONFIG:Release>:
              /OPT:REF;
              /OPT:ICF;
              /INCREMENTAL:NO;
              /FORCE:MULTIPLE
          >
          /MANIFEST:NO;
          /DEBUG;
          /SUBSYSTEM:WINDOWS
      )
  endif()

  # Remove /RTC from msvc flags
  foreach (fentry
    CMAKE_C_FLAGS
    CMAKE_CXX_FLAGS
  )
    string (REGEX REPLACE "/RTC(su|[1su])" "" ${fentry} "${${fentry}}")
  endforeach(fentry)
endif()

# @quest, @lan: the same rules as in the Windows version, which every test flies, and which has to work out the same game when
# different systems play together: a multiplication and an addition are rounded one after the other, numbers wrap around when
# they overflow, a value may be read as another type, and plain characters have a sign
set(SAME_RULES -ffp-contract=off -fwrapv -fno-strict-aliasing -fsigned-char)

if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    if (CMAKE_SYSTEM_NAME STREQUAL "Darwin" OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
        target_compile_options(${PROJECT_NAME} PRIVATE
            -Wall -Wextra -Wno-error
            -Wno-return-type
            -Wno-unused-parameter
            -Wno-unused-function
            -Wno-unused-variable
            -Wno-missing-field-initializers
            -Wno-parentheses
            -Wno-narrowing
            -Wno-missing-braces
            -Wno-int-conversion
            $<$<COMPILE_LANGUAGE:C>:
                -Werror-implicit-function-declaration
                -Wno-incompatible-pointer-types
                -fpermissive
            >
            $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>
            $<$<COMPILE_LANGUAGE:CXX>:
                -Wno-c++11-narrowing
                -Wno-deprecated-enum-enum-conversion
            >
            -pthread
            ${SAME_RULES}
        )

        target_link_options(${PROJECT_NAME} PRIVATE
            -pthread
        )
    elseif (CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
      target_compile_options(${PROJECT_NAME} PRIVATE
          -Wall -Wextra -Wno-error
          -Wno-return-type
          -Wno-unused-parameter
          -Wno-unused-function
          -Wno-unused-variable
          -Wno-missing-field-initializers
          -Wno-parentheses
          -Wno-narrowing
          -Wno-missing-braces
          -Wno-int-conversion
          $<$<COMPILE_LANGUAGE:C>:
              -Werror-implicit-function-declaration
              -Wno-incompatible-pointer-types
              -fpermissive
          >
          $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>
          $<$<COMPILE_LANGUAGE:CXX>:
              -Wno-c++11-narrowing
              -Wno-deprecated-enum-enum-conversion
          >
          -pthread
      )

      target_link_options(${PROJECT_NAME} PRIVATE
          -pthread
      )
  elseif (CMAKE_SYSTEM_NAME STREQUAL "CafeOS")
      target_compile_options(${PROJECT_NAME} PRIVATE
          -O2

          # disable some warnings to not clutter output
          -Wno-multichar
          -Wno-return-type
          -Wno-narrowing
          -Wno-switch-outside-range
          $<$<COMPILE_LANGUAGE:C>:
              -Werror-implicit-function-declaration
              -Wno-incompatible-pointer-types
              -Wno-discarded-array-qualifiers
              -Wno-discarded-qualifiers
              -Wno-int-conversion
              -Wno-builtin-declaration-mismatch
              -Wno-switch-unreachable
              -Wno-stringop-overflow
          >
      )
  else()
      if(NOT DEFINED CPU_OPTION)
        if(ANDROID)
          set(CPU_OPTION "")
        elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
          set(CPU_OPTION -msse2 -mfpmath=sse)
        elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
          set(CPU_OPTION -mcpu=native)
        endif()
      endif()

      target_compile_options(${PROJECT_NAME} PRIVATE
          -Wall -Wextra -Wno-error
          -Wno-unused-parameter
          -Wno-unused-function
          -Wno-unused-variable
          -Wno-missing-field-initializers
          -Wno-parentheses
          -Wno-narrowing
          -Wno-missing-braces
          -Wno-int-conversion
          $<$<COMPILE_LANGUAGE:C>:
              -Werror-implicit-function-declaration
              -Wno-incompatible-pointer-types
              -fpermissive
          >
          $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>
          $<$<COMPILE_LANGUAGE:CXX>:-Wno-deprecated-enum-enum-conversion>
          $<$<BOOL:${ANDROID}>:-Wno-format-security>
          -pthread
          ${CPU_OPTION}
          ${SAME_RULES}
      )

      target_link_options(${PROJECT_NAME} PRIVATE
          -pthread
          -Wl,-export-dynamic
      )
      if (SAVESTATE_LINKER_SCRIPT)
          target_link_options(${PROJECT_NAME} PRIVATE "-Wl,-T,${SAVESTATE_LINKER_SCRIPT}")
          set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS "${SAVESTATE_LINKER_SCRIPT}")
      endif()
  endif()
endif()

add_custom_command(
	TARGET ${PROJECT_NAME} POST_BUILD
	COMMENT "Copying asset yamls..."
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/config.yml" "$<TARGET_FILE_DIR:Starship>/config.yml"
	COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/" "$<TARGET_FILE_DIR:Starship>/assets/"
)

if(NOT CMAKE_SYSTEM_NAME MATCHES "NintendoSwitch|Android")
include(ExternalProject)
ExternalProject_Add(TorchExternal
	PREFIX TorchExternal
    SOURCE_DIR ${CMAKE_SOURCE_DIR}/tools/Torch
    CMAKE_ARGS -DCMAKE_INSTALL_PREFIX=${CMAKE_BINARY_DIR}/Torch
)
ExternalProject_Get_Property(TorchExternal install_dir)
if (MSVC)
  set(TORCH_EXECUTABLE ${install_dir}/src/TorchExternal-build/$<CONFIGURATION>/torch)
else()
  set(TORCH_EXECUTABLE ${install_dir}/src/TorchExternal-build/torch)
endif()
add_custom_target(
    ExtractAssets
    DEPENDS TorchExternal
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMAND ${TORCH_EXECUTABLE} o2r baserom.z64
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/sf64.o2r" "${CMAKE_BINARY_DIR}/sf64.o2r"
)

add_custom_target(
    GeneratePortO2R
    DEPENDS TorchExternal
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMAND ${TORCH_EXECUTABLE} pack port starship.o2r o2r
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/starship.o2r" "${CMAKE_BINARY_DIR}/starship.o2r"
)

find_program(CURL NAMES curl DOC "Path to the curl program.  Used to download files.")
execute_process(COMMAND ${CURL} -sSfL https://raw.githubusercontent.com/gabomdq/SDL_GameControllerDB/master/gamecontrollerdb.txt -o ${CMAKE_BINARY_DIR}/gamecontrollerdb.txt OUTPUT_VARIABLE RESULT)

if("${CMAKE_SYSTEM_NAME}" STREQUAL "Linux")
  install(FILES "${CMAKE_BINARY_DIR}/starship.o2r" DESTINATION . COMPONENT ${PROJECT_NAME})
endif()

if(CMAKE_SYSTEM_NAME MATCHES "Darwin")
add_custom_target(CreateOSXIcons
    COMMAND mkdir -p ${CMAKE_BINARY_DIR}/macosx/starship.iconset
    COMMAND sips -z 16 16     logo.png --out ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_16x16.png
    COMMAND sips -z 32 32     logo.png --out ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_16x16@2x.png
    COMMAND sips -z 32 32     logo.png --out ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_32x32.png
    COMMAND sips -z 64 64     logo.png --out ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_32x32@2x.png
    COMMAND sips -z 128 128   logo.png --out ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_128x128.png
    COMMAND sips -z 256 256   logo.png --out ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_128x128@2x.png
    COMMAND sips -z 256 256   logo.png --out ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_256x256.png
    COMMAND sips -z 512 512   logo.png --out ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_256x256@2x.png
    COMMAND sips -z 512 512   logo.png --out ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_512x512.png
    COMMAND cp                logo.png ${CMAKE_BINARY_DIR}/macosx/starship.iconset/icon_512x512@2x.png
    COMMAND iconutil -c icns -o ${CMAKE_BINARY_DIR}/macosx/starship.icns ${CMAKE_BINARY_DIR}/macosx/starship.iconset
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Creating OSX icons ..."
    )
    add_dependencies(${PROJECT_NAME} CreateOSXIcons)
    configure_file("${CMAKE_SOURCE_DIR}/Info.plist" "${CMAKE_BINARY_DIR}/Info.plist" COPYONLY)
    INSTALL(TARGETS ${PROJECT_NAME} DESTINATION ../MacOS COMPONENT Starship)
    INSTALL(FILES ${CMAKE_BINARY_DIR}/gamecontrollerdb.txt DESTINATION ../MacOS COMPONENT Starship)
    INSTALL(FILES ${CMAKE_BINARY_DIR}/starship.o2r DESTINATION ../Resources COMPONENT Starship)
    INSTALL(FILES ${CMAKE_BINARY_DIR}/config.yml DESTINATION ../Resources COMPONENT Starship)
    INSTALL(DIRECTORY ${CMAKE_BINARY_DIR}/assets/ DESTINATION ../Resources/assets COMPONENT Starship)

    # Fix bundle to include and relink all dependencies
    install(CODE "
        include(BundleUtilities)
        fixup_bundle(\"\${CMAKE_INSTALL_PREFIX}/../MacOS/Starship\" \"\" \"${dirs}\")
    ")
endif()

set_property(TARGET ${PROJECT_NAME} PROPERTY APPIMAGE_DESKTOP_FILE_TERMINAL YES)
set_property(TARGET ${PROJECT_NAME} PROPERTY APPIMAGE_DESKTOP_FILE "${CMAKE_SOURCE_DIR}/Starship.desktop")
set_property(TARGET ${PROJECT_NAME} PROPERTY APPIMAGE_ICON_FILE "${CMAKE_SOURCE_DIR}/logo.png")
endif()

if(CMAKE_SYSTEM_NAME MATCHES "Linux")
    set(CPACK_GENERATOR "External")
elseif(CMAKE_SYSTEM_NAME MATCHES "Windows|NintendoSwitch|CafeOS")
    set(CPACK_GENERATOR "ZIP")
elseif(CMAKE_SYSTEM_NAME MATCHES "Darwin")
    set(CPACK_GENERATOR "Bundle")
endif()

set(CPACK_PROJECT_CONFIG_FILE ${CMAKE_SOURCE_DIR}/cmake/configure-packaging.cmake)
include(cmake/packaging.cmake)
