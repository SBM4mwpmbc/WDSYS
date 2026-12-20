# ===================================================================================
#  The Leptonica CMake configuration file
#
#             ** File generated automatically, do not modify **
#
#  Usage from an external project:
#    In your CMakeLists.txt, add these lines:
#
#    find_package(Leptonica REQUIRED)
#    target_link_libraries(MY_TARGET_NAME ${Leptonica_LIBRARIES})
#
#    This file will define the following variables:
#      - Leptonica_LIBRARIES             : The list of all imported targets for OpenCV modules.
#      - Leptonica_INCLUDE_DIRS          : The Leptonica include directories.
#      - Leptonica_VERSION               : The version of this Leptonica build: "1.88.0"
#      - Leptonica_VERSION_MAJOR         : Major version part of Leptonica_VERSION: "1"
#      - Leptonica_VERSION_MINOR         : Minor version part of Leptonica_VERSION: "88"
#      - Leptonica_VERSION_PATCH         : Patch version part of Leptonica_VERSION: "0"
#
# ===================================================================================

include(CMakeFindDependencyMacro)
if (OFF)
    find_dependency(OpenJPEG CONFIG)
endif()
if (OFF)
    find_dependency(WebP 0.5.0 CONFIG)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/LeptonicaTargets.cmake)

# ======================================================
#  Version variables:
# ======================================================

SET(Leptonica_VERSION           1.88.0)
SET(Leptonica_VERSION_MAJOR     1)
SET(Leptonica_VERSION_MINOR     88)
SET(Leptonica_VERSION_PATCH     0)

# ======================================================
# Include directories to add to the user project:
# ======================================================

# Provide the include directories to the caller
# Recover install prefix from the location of this file (supports multi-arch libdirs).
file(TO_CMAKE_PATH "${CMAKE_CURRENT_LIST_DIR}" _lept_cfg_dir)
file(TO_CMAKE_PATH "lib/cmake/leptonica" _lept_rel_cmake_dir)
string(REGEX REPLACE "/$" "" _lept_cfg_dir "${_lept_cfg_dir}")
string(REGEX REPLACE "/$" "" _lept_rel_cmake_dir "${_lept_rel_cmake_dir}")

set(_lept_suffix "/${_lept_rel_cmake_dir}")
string(LENGTH "${_lept_cfg_dir}" _lept_cfg_len)
string(LENGTH "${_lept_suffix}" _lept_suffix_len)

unset(_lept_tail)
if(_lept_cfg_len GREATER _lept_suffix_len)
  math(EXPR _lept_prefix_len "${_lept_cfg_len} - ${_lept_suffix_len}")
  string(SUBSTRING "${_lept_cfg_dir}" ${_lept_prefix_len} ${_lept_suffix_len} _lept_tail)
endif()

if(DEFINED _lept_tail AND _lept_tail STREQUAL "${_lept_suffix}")
  string(SUBSTRING "${_lept_cfg_dir}" 0 ${_lept_prefix_len} _IMPORTED_ROOT)
else()
  # Fallback to the configured prefix if the expected suffix doesn't match.
  set(_IMPORTED_ROOT "/home/sbm4/toolchains/sysroots/wdsys-aarch64-musl")
endif()

set(Leptonica_INCLUDE_DIRS "${_IMPORTED_ROOT}/include" "${_IMPORTED_ROOT}/include/leptonica")

# ====================================================================
# Link libraries:
# ====================================================================

set(Leptonica_LIBRARIES         leptonica)
