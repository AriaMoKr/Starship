# Writes a header with a number that stands for the game's own sources. In a game together over the network every copy works out the whole
# game, so all of them must have been built from the same ones; the version alone doesn't tell that (CoopNet.cpp, Rules).
#   cmake -DROOT=<main folder> -DOUT=<header> -P game_sources.cmake
# The number has to be the same on every system: line ends don't count (git may change them), and the files go by their names
file(GLOB_RECURSE files RELATIVE "${ROOT}" "${ROOT}/include/*.h" "${ROOT}/src/audio/*.[ch]" "${ROOT}/src/engine/*.[ch]"
     "${ROOT}/src/overlays/*.[ch]" "${ROOT}/src/sys/*.[ch]" "${ROOT}/src/port/CoopRecord.*" "${ROOT}/src/port/net/*")
list(SORT files)
set(all "")
foreach(name IN LISTS files)
    file(READ "${ROOT}/${name}" text)
    string(REPLACE "\r" "" text "${text}")
    string(SHA256 sum "${text}")
    string(APPEND all "${name} ${sum}\n")
endforeach()
string(SHA256 sum "${all}")
string(SUBSTRING "${sum}" 0 8 sum)
list(LENGTH files count)
set(header "#pragma once\n\n// Made from ${count} files by cmake/game_sources.cmake\n#define COOP_GAME_SOURCES 0x${sum}u\n")
set(before "")
if(EXISTS "${OUT}")
    file(READ "${OUT}" before)
endif()
if(NOT before STREQUAL header) # (else everything that includes it would be built again)
    file(WRITE "${OUT}" "${header}")
endif()
