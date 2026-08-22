cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" OFF)
option(ENABLE_QT "Use Qt functionality" OFF)
option(USE_LOCAL_OBS_APP_SDK "Build against an installed OBS app and source headers" OFF)

if(USE_LOCAL_OBS_APP_SDK)
  set(OBS_SOURCE_DIR "" CACHE PATH "Optional existing OBS source tree used for public headers")
  set(OBS_APP_PATH "/Applications/OBS.app" CACHE PATH "Installed OBS application used for libobs")

  if(NOT OBS_SOURCE_DIR)
    include(FetchContent)
    FetchContent_Declare(
      obs_headers
      URL https://github.com/obsproject/obs-studio/archive/refs/tags/31.1.1.tar.gz
      URL_HASH SHA256=39751f067bacc13d44b116c5138491b5f1391f91516d3d590d874edd21292291
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE
      SOURCE_SUBDIR
      headers-only
    )
    FetchContent_MakeAvailable(obs_headers)
    set(OBS_SOURCE_DIR "${obs_headers_SOURCE_DIR}")
  elseif(NOT EXISTS "${OBS_SOURCE_DIR}/libobs/obs-module.h")
    message(FATAL_ERROR "OBS source headers were not found at ${OBS_SOURCE_DIR}")
  endif()

  set(OBS_LIBOBS "${OBS_APP_PATH}/Contents/Frameworks/libobs.framework/Versions/A/libobs")
  if(NOT EXISTS "${OBS_LIBOBS}")
    message(FATAL_ERROR "The installed libobs framework was not found at ${OBS_LIBOBS}")
  endif()

  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/local/obsconfig.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/obsconfig.h"
    @ONLY
  )

  include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/helpers_common.cmake")

  add_library(${CMAKE_PROJECT_NAME} MODULE)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE plugin-support "${OBS_LIBOBS}")
  target_include_directories(
    ${CMAKE_PROJECT_NAME}
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated" "${OBS_SOURCE_DIR}/libobs" "${OBS_SOURCE_DIR}/libobs/util"
  )

  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES
      BUNDLE TRUE
      BUNDLE_EXTENSION plugin
      PREFIX ""
      OUTPUT_NAME ${_name}
      BUILD_RPATH "@executable_path/../Frameworks"
      INSTALL_RPATH "@executable_path/../Frameworks"
      MACOSX_BUNDLE_GUI_IDENTIFIER ${MACOS_BUNDLEID}
      MACOSX_BUNDLE_BUNDLE_NAME ${_name}
      MACOSX_BUNDLE_SHORT_VERSION_STRING ${PLUGIN_VERSION}
      MACOSX_BUNDLE_BUNDLE_VERSION ${PLUGIN_VERSION}
      MACOSX_BUNDLE_COPYRIGHT "Copyright 2026 ${PLUGIN_AUTHOR}"
      MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/local/Info.plist.in"
  )

  file(GLOB_RECURSE plugin_data CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/data/*")
  foreach(data_file IN LISTS plugin_data)
    cmake_path(RELATIVE_PATH data_file BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/data/" OUTPUT_VARIABLE relative_path)
    cmake_path(GET relative_path PARENT_PATH resource_directory)
    set_property(SOURCE "${data_file}" PROPERTY MACOSX_PACKAGE_LOCATION "Resources/${resource_directory}")
  endforeach()
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${plugin_data})

  install(TARGETS ${CMAKE_PROJECT_NAME} LIBRARY DESTINATION .)
else()
  include(compilerconfig)
  include(defaults)
  include(helpers)

  add_library(${CMAKE_PROJECT_NAME} MODULE)

  find_package(libobs REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

  if(ENABLE_FRONTEND_API)
    find_package(obs-frontend-api REQUIRED)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
  endif()

  if(ENABLE_QT)
    find_package(Qt6 COMPONENTS Widgets Core)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets)
    target_compile_options(
      ${CMAKE_PROJECT_NAME}
      PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
    )
    set_target_properties(
      ${CMAKE_PROJECT_NAME}
      PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
    )
  endif()

  set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
endif()

target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/plugin-main.c src/cam-frame-filter.c src/cam-frame-filter.h)

target_compile_features(${CMAKE_PROJECT_NAME} PRIVATE c_std_17)

if(OS_LINUX OR OS_FREEBSD OR OS_OPENBSD)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE m)
endif()
