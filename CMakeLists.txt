cmake_minimum_required(VERSION 3.20)
project(obs-3d-model-source VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT DEFINED OBS_SDK_ROOT)
  message(FATAL_ERROR "OBS_SDK_ROOT must point to the OBS 28 install directory.")
endif()

find_path(OBS_INCLUDE_DIR obs-module.h
  HINTS "${OBS_SDK_ROOT}/include" "${OBS_SDK_ROOT}/include/obs"
  PATH_SUFFIXES libobs obs)
find_library(OBS_LIBOBS_LIBRARY NAMES libobs obs
  HINTS "${OBS_SDK_ROOT}/lib" "${OBS_SDK_ROOT}/lib64" "${OBS_SDK_ROOT}/bin/64bit")
if(NOT OBS_INCLUDE_DIR OR NOT OBS_LIBOBS_LIBRARY)
  message(FATAL_ERROR "Could not locate OBS 28 headers/libobs under OBS_SDK_ROOT=${OBS_SDK_ROOT}")
endif()

add_library(obs-3d-model-source MODULE src/plugin-main.cpp src/obj-loader.cpp)
target_include_directories(obs-3d-model-source PRIVATE "${OBS_INCLUDE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(obs-3d-model-source PRIVATE "${OBS_LIBOBS_LIBRARY}")
target_compile_definitions(obs-3d-model-source PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
set_target_properties(obs-3d-model-source PROPERTIES PREFIX "" OUTPUT_NAME "obs-3d-model-source" SUFFIX ".dll")

install(TARGETS obs-3d-model-source RUNTIME DESTINATION "obs-plugins/64bit")
install(FILES data/effects/model.effect DESTINATION "data/obs-plugins/obs-3d-model-source/effects")
