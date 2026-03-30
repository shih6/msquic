# Install script for directory: F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin

# Set the install prefix
if(NOT DEFINED CMAKE_INSTALL_PREFIX)
  set(CMAKE_INSTALL_PREFIX "C:/Program Files/msquic")
endif()
string(REGEX REPLACE "/$" "" CMAKE_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")

# Set the install configuration name.
if(NOT DEFINED CMAKE_INSTALL_CONFIG_NAME)
  if(BUILD_TYPE)
    string(REGEX REPLACE "^[^A-Za-z0-9_]+" ""
           CMAKE_INSTALL_CONFIG_NAME "${BUILD_TYPE}")
  else()
    set(CMAKE_INSTALL_CONFIG_NAME "Release")
  endif()
  message(STATUS "Install configuration: \"${CMAKE_INSTALL_CONFIG_NAME}\"")
endif()

# Set the component getting installed.
if(NOT CMAKE_INSTALL_COMPONENT)
  if(COMPONENT)
    message(STATUS "Install component: \"${COMPONENT}\"")
    set(CMAKE_INSTALL_COMPONENT "${COMPONENT}")
  else()
    set(CMAKE_INSTALL_COMPONENT)
  endif()
endif()

# Is this installation the result of a crosscompile?
if(NOT DEFINED CMAKE_CROSSCOMPILING)
  set(CMAKE_CROSSCOMPILING "FALSE")
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  if(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Dd][Ee][Bb][Uu][Gg])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE STATIC_LIBRARY OPTIONAL FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/obj/Debug/msquic.lib")
  elseif(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE STATIC_LIBRARY OPTIONAL FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/obj/Release/msquic.lib")
  elseif(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Mm][Ii][Nn][Ss][Ii][Zz][Ee][Rr][Ee][Ll])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE STATIC_LIBRARY OPTIONAL FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/obj/Release/msquic.lib")
  elseif(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Rr][Ee][Ll][Ww][Ii][Tt][Hh][Dd][Ee][Bb][Ii][Nn][Ff][Oo])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE STATIC_LIBRARY OPTIONAL FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/obj/Release/msquic.lib")
  endif()
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  if(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Dd][Ee][Bb][Uu][Gg])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/bin" TYPE SHARED_LIBRARY FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/bin/Debug/msquic.dll")
  elseif(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/bin" TYPE SHARED_LIBRARY FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/bin/Release/msquic.dll")
  elseif(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Mm][Ii][Nn][Ss][Ii][Zz][Ee][Rr][Ee][Ll])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/bin" TYPE SHARED_LIBRARY FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/bin/Release/msquic.dll")
  elseif(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Rr][Ee][Ll][Ww][Ii][Tt][Hh][Dd][Ee][Bb][Ii][Nn][Ff][Oo])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/bin" TYPE SHARED_LIBRARY FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/bin/Release/msquic.dll")
  endif()
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  if(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Dd][Ee][Bb][Uu][Gg])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE STATIC_LIBRARY FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/obj/Debug/msquic_platform.lib")
  elseif(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE STATIC_LIBRARY FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/obj/Release/msquic_platform.lib")
  elseif(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Mm][Ii][Nn][Ss][Ii][Zz][Ee][Rr][Ee][Ll])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE STATIC_LIBRARY FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/obj/Release/msquic_platform.lib")
  elseif(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Rr][Ee][Ll][Ww][Ii][Tt][Hh][Dd][Ee][Bb][Ii][Nn][Ff][Oo])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE STATIC_LIBRARY FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/obj/Release/msquic_platform.lib")
  endif()
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/include" TYPE FILE FILES
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/msquic.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/msquic.hpp"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/msquic_fuzz.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/msquic_posix.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/msquic_winkernel.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/msquic_winuser.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/msquichelper.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/msquicp.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_cert.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_crypt.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_datapath.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_driver_helpers.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_hashtable.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_pcp.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_platform.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_platform_posix.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_platform_winkernel.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_platform_winuser.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_sal_stub.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_storage.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_tls.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_toeplitz.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_trace.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_trace_manifested_etw.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_var_int.h"
    "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/src/bin/../inc/quic_versions.h"
    )
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/share/msquic" TYPE FILE FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/msquic-config.cmake")
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  if(EXISTS "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/msquic/msquic.cmake")
    file(DIFFERENT _cmake_export_file_changed FILES
         "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/msquic/msquic.cmake"
         "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/src/bin/CMakeFiles/Export/8748b72d3c8ce6f4827ac8b99deac313/msquic.cmake")
    if(_cmake_export_file_changed)
      file(GLOB _cmake_old_config_files "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/msquic/msquic-*.cmake")
      if(_cmake_old_config_files)
        string(REPLACE ";" ", " _cmake_old_config_files_text "${_cmake_old_config_files}")
        message(STATUS "Old export file \"$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/msquic/msquic.cmake\" will be replaced.  Removing files [${_cmake_old_config_files_text}].")
        unset(_cmake_old_config_files_text)
        file(REMOVE ${_cmake_old_config_files})
      endif()
      unset(_cmake_old_config_files)
    endif()
    unset(_cmake_export_file_changed)
  endif()
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/share/msquic" TYPE FILE FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/src/bin/CMakeFiles/Export/8748b72d3c8ce6f4827ac8b99deac313/msquic.cmake")
  if(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Dd][Ee][Bb][Uu][Gg])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/share/msquic" TYPE FILE FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/src/bin/CMakeFiles/Export/8748b72d3c8ce6f4827ac8b99deac313/msquic-debug.cmake")
  endif()
  if(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Mm][Ii][Nn][Ss][Ii][Zz][Ee][Rr][Ee][Ll])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/share/msquic" TYPE FILE FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/src/bin/CMakeFiles/Export/8748b72d3c8ce6f4827ac8b99deac313/msquic-minsizerel.cmake")
  endif()
  if(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Rr][Ee][Ll][Ww][Ii][Tt][Hh][Dd][Ee][Bb][Ii][Nn][Ff][Oo])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/share/msquic" TYPE FILE FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/src/bin/CMakeFiles/Export/8748b72d3c8ce6f4827ac8b99deac313/msquic-relwithdebinfo.cmake")
  endif()
  if(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/share/msquic" TYPE FILE FILES "F:/save/backup/gj/LeechCore-master/msquic-2.5.6/build_user/src/bin/CMakeFiles/Export/8748b72d3c8ce6f4827ac8b99deac313/msquic-release.cmake")
  endif()
endif()

