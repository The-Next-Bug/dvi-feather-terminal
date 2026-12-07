# The built-in CP/M disk images alone (src/disks/diskimg.cmake), without
# the firmware or the tests: scripts/disks.sh, for CI's disks job, whose
# output the other builds take as DISKIMG_DIR instead of making them each.
# DISKIMG_BANKS: the MP/M layouts (banks) to make image data for, default
# 2 (MACHINE_BANKS's default) and 7 (the PSRAM boards). The output, in
# <build>/generated: diskimg_data_mpm<banks>.c for each, mpm7/ and tunes/
# (the host tests').
cmake_minimum_required(VERSION 3.13)
project(dvt_disk_images NONE)

if(NOT DISKIMG_BANKS)
  set(DISKIMG_BANKS 2 7)
endif()
list(GET DISKIMG_BANKS 0 MACHINE_BANKS)
set(GENERATED "${CMAKE_BINARY_DIR}/generated")
set(DISKIMG_DIR "" CACHE PATH "Must stay empty here" FORCE)
include(../diskimg.cmake)
