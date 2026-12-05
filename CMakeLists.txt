cmake_minimum_required(VERSION 3.20)
project(obs-3d-model-source LANGUAGES CXX)

set(PLUGIN_BUILD_VERSION "0.1.0-dev" CACHE STRING "Unique plugin build version")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT DEFINED OBS_SDK_ROOT)
  message(FATAL_ERROR "OBS_SDK_ROOT must point to the OBS Studio 28 source checkout.")
endif()

# OBS 28's Windows CI install excludes development headers from the default
# install component. Use the checked-out OBS source headers plus generated
# configuration headers, and link against the import library produced by OBS.
set(OBS_SOURCE_INCLUDE_DIR "${OBS_SDK_ROOT}/libobs")
set(OBS_FRONTEND_API_INCLUDE_DIR "${OBS_SDK_ROOT}/UI/obs-frontend-api")
set(OBS_GENERATED_INCLUDE_DIR "${OBS_SDK_ROOT}/build64/config")
if(NOT EXISTS "${OBS_SOURCE_INCLUDE_DIR}/obs-module.h")
  message(FATAL_ERROR "OBS headers not found at ${OBS_SOURCE_INCLUDE_DIR}")
endif()
if(NOT EXISTS "${OBS_GENERATED_INCLUDE_DIR}/obsconfig.h")
  message(FATAL_ERROR "Generated OBS headers not found at ${OBS_GENERATED_INCLUDE_DIR}")
endif()
if(NOT EXISTS "${OBS_FRONTEND_API_INCLUDE_DIR}/obs-frontend-api.h")
  message(FATAL_ERROR "OBS frontend API header not found at ${OBS_FRONTEND_API_INCLUDE_DIR}")
endif()

find_library(OBS_LIBOBS_LIBRARY NAMES obs libobs
  HINTS
    "${OBS_SDK_ROOT}/build64/install/bin/64bit"
    "${OBS_SDK_ROOT}/build64/libobs/Release")
if(NOT OBS_LIBOBS_LIBRARY)
  message(FATAL_ERROR "Could not locate OBS 28 obs.lib under ${OBS_SDK_ROOT}/build64")
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets)

find_library(OBS_FRONTEND_API_LIBRARY NAMES obs-frontend-api
  HINTS
    "${OBS_SDK_ROOT}/build64/UI/obs-frontend-api/Release"
    "${OBS_SDK_ROOT}/build64/UI/obs-frontend-api"
    "${OBS_SDK_ROOT}/build64/install/bin/64bit"
    "${OBS_SDK_ROOT}/build64/install/lib")
if(NOT OBS_FRONTEND_API_LIBRARY)
  message(FATAL_ERROR "Could not locate OBS 28 obs-frontend-api.lib under ${OBS_SDK_ROOT}/build64")
endif()

add_library(obs-3d-model-source MODULE src/plugin-main.cpp src/obj-loader.cpp)
target_include_directories(obs-3d-model-source PRIVATE
  "${OBS_SOURCE_INCLUDE_DIR}"
  "${OBS_FRONTEND_API_INCLUDE_DIR}"
  "${OBS_GENERATED_INCLUDE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(obs-3d-model-source PRIVATE
  "${OBS_LIBOBS_LIBRARY}"
  "${OBS_FRONTEND_API_LIBRARY}"
  Qt6::Widgets)
target_compile_definitions(obs-3d-model-source PRIVATE
  WIN32_LEAN_AND_MEAN NOMINMAX
  PLUGIN_BUILD_VERSION="${PLUGIN_BUILD_VERSION}")
set_target_properties(obs-3d-model-source PROPERTIES PREFIX "" OUTPUT_NAME "obs-3d-model-source" SUFFIX ".dll")

install(TARGETS obs-3d-model-source
  RUNTIME DESTINATION "obs-plugins/64bit"
  LIBRARY DESTINATION "obs-plugins/64bit")
install(FILES data/effects/model.effect DESTINATION "data/obs-plugins/obs-3d-model-source/effects")
