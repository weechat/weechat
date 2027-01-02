#
# SPDX-FileCopyrightText: 2027 Sébastien Helleu <flashcode@flashtux.org>
#
# SPDX-License-Identifier: GPL-3.0-or-later
#
# This file is part of WeeChat, the extensible chat client.
#
# WeeChat is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
#
# WeeChat is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with WeeChat.  If not, see <https://www.gnu.org/licenses/>.
#

# - Find Tcl
# This module finds if Tcl is installed and determines where the include files
# and libraries are. It is used instead of the module provided by CMake, which:
#
# - searches the headers and the library separately, so they can have different
#   versions when several versions of Tcl are installed,
# - searches in paths like "//lib" and "//include", which are network paths on
#   Cygwin: the detection takes several minutes.
#
# This code sets the following variables:
#
# TCL_FOUND        = Tcl is installed
# TCL_VERSION      = Tcl version (for example "8.6")
# TCL_INCLUDE_PATH = path to where tcl.h can be found
# TCL_LIBRARY      = path to the Tcl library
#
# The variables TCL_INCLUDE_PATH and TCL_LIBRARY can be set to use a specific
# version of Tcl; if only one is set (or changed in a build directory already
# configured), the other one is searched with the same version.
#
# If several versions are installed, the version of "tclsh" is used if its
# headers and library are found, otherwise the most recent version.

# Get version of Tcl headers (empty if not found).
function(tcl_get_header_version include_path result)
  set(version "")
  if(include_path AND EXISTS "${include_path}/tcl.h")
    file(STRINGS "${include_path}/tcl.h" line
      REGEX "^#[ \t]*define[ \t]+TCL_VERSION[ \t]+\"[0-9.]+\"")
    if(line MATCHES "\"([0-9]+\\.[0-9]+)")
      set(version "${CMAKE_MATCH_1}")
    endif()
  endif()
  set(${result} "${version}" PARENT_SCOPE)
endfunction()

# Get version of Tcl library, using its name (empty if not found in the name).
function(tcl_get_library_version library result)
  set(version "")
  if(library)
    get_filename_component(real_library "${library}" REALPATH)
    foreach(path "${library}" "${real_library}")
      get_filename_component(name "${path}" NAME)
      if(NOT version AND name MATCHES "tcl([0-9])\\.?([0-9]+)")
        set(version "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}")
      endif()
    endforeach()
  endif()
  set(${result} "${version}" PARENT_SCOPE)
endfunction()

# Search headers and library of a Tcl version; the variables already set are
# not searched. Both variables are set only if they are found with this version.
function(tcl_find_version version)
  string(REPLACE "." "" version_no_dot "${version}")

  # Paths given by pkg-config are used first.
  set(include_hints "")
  set(library_hints "")
  if(PKG_CONFIG_FOUND)
    foreach(module tcl${version} tcl${version_no_dot} tcl)
      pkg_check_modules(TCL_PC QUIET ${module})
      if(TCL_PC_FOUND AND "${TCL_PC_VERSION}." MATCHES "^([0-9]+\\.[0-9]+)\\."
         AND CMAKE_MATCH_1 VERSION_EQUAL version)
        pkg_get_variable(include_hints ${module} includedir)
        pkg_get_variable(library_hints ${module} libdir)
        break()
      endif()
    endforeach()
  endif()

  # Search library.
  set(library "${TCL_LIBRARY}")
  if(NOT library)
    unset(TCL_FIND_LIBRARY CACHE)
    find_library(TCL_FIND_LIBRARY
      NAMES tcl${version} tcl${version_no_dot}
      HINTS ${library_hints}
    )
    set(library "${TCL_FIND_LIBRARY}")
    unset(TCL_FIND_LIBRARY CACHE)
  endif()
  if(NOT library)
    return()
  endif()

  # Search headers: in a directory with the version, then in other directories.
  set(include_path "${TCL_INCLUDE_PATH}")
  if(NOT include_path)
    foreach(name tcl${version}/tcl.h tcl${version_no_dot}/tcl.h
            tcl.h tcl-tk/tcl.h tcl/tcl.h)
      unset(TCL_FIND_INCLUDE CACHE)
      find_path(TCL_FIND_INCLUDE NAMES ${name} HINTS ${include_hints})
      set(path "${TCL_FIND_INCLUDE}")
      unset(TCL_FIND_INCLUDE CACHE)
      if(path)
        get_filename_component(path "${path}/${name}" DIRECTORY)
        tcl_get_header_version("${path}" header_version)
        if(header_version STREQUAL version)
          set(include_path "${path}")
          break()
        endif()
      endif()
    endforeach()
  endif()
  if(NOT include_path)
    return()
  endif()

  set(TCL_LIBRARY "${library}" CACHE FILEPATH "Path to the Tcl library." FORCE)
  set(TCL_INCLUDE_PATH "${include_path}" CACHE PATH "Path to the Tcl headers." FORCE)
endfunction()

find_package(PkgConfig QUIET)

# Ignore paths which do not exist.
if(TCL_INCLUDE_PATH AND NOT EXISTS "${TCL_INCLUDE_PATH}/tcl.h")
  message(WARNING "File tcl.h not found in ${TCL_INCLUDE_PATH}: TCL_INCLUDE_PATH is ignored")
  unset(TCL_INCLUDE_PATH CACHE)
  unset(TCL_INCLUDE_PATH)
endif()
if(TCL_LIBRARY AND NOT EXISTS "${TCL_LIBRARY}")
  message(WARNING "Tcl library ${TCL_LIBRARY} not found: TCL_LIBRARY is ignored")
  unset(TCL_LIBRARY CACHE)
  unset(TCL_LIBRARY)
endif()

tcl_get_header_version("${TCL_INCLUDE_PATH}" TCL_HEADER_VERSION)
tcl_get_library_version("${TCL_LIBRARY}" TCL_LIBRARY_VERSION)

# Never mix versions: if only one path was changed since the last detection,
# search the other one again, otherwise search both (they can be in cache, found
# by the module of CMake).
if(TCL_HEADER_VERSION AND TCL_LIBRARY_VERSION
   AND NOT TCL_HEADER_VERSION STREQUAL TCL_LIBRARY_VERSION)
  if(TCL_LIBRARY STREQUAL "${TCL_LAST_LIBRARY}"
     AND NOT TCL_INCLUDE_PATH STREQUAL "${TCL_LAST_INCLUDE_PATH}")
    unset(TCL_LIBRARY CACHE)
    unset(TCL_LIBRARY)
    set(TCL_LIBRARY_VERSION "")
  elseif(TCL_INCLUDE_PATH STREQUAL "${TCL_LAST_INCLUDE_PATH}"
         AND NOT TCL_LIBRARY STREQUAL "${TCL_LAST_LIBRARY}")
    unset(TCL_INCLUDE_PATH CACHE)
    unset(TCL_INCLUDE_PATH)
    set(TCL_HEADER_VERSION "")
  else()
    message(WARNING
      "Tcl headers (${TCL_INCLUDE_PATH}: version ${TCL_HEADER_VERSION}) and "
      "library (${TCL_LIBRARY}: version ${TCL_LIBRARY_VERSION}) have different "
      "versions: they are ignored and searched again")
    unset(TCL_INCLUDE_PATH CACHE)
    unset(TCL_LIBRARY CACHE)
    unset(TCL_INCLUDE_PATH)
    unset(TCL_LIBRARY)
    set(TCL_HEADER_VERSION "")
    set(TCL_LIBRARY_VERSION "")
  endif()
endif()

if(NOT TCL_INCLUDE_PATH OR NOT TCL_LIBRARY)
  if(TCL_HEADER_VERSION)
    set(TCL_SEARCH_VERSIONS "${TCL_HEADER_VERSION}")
  elseif(TCL_LIBRARY_VERSION)
    set(TCL_SEARCH_VERSIONS "${TCL_LIBRARY_VERSION}")
  else()
    set(TCL_SEARCH_VERSIONS 9.1 9.0 8.6 8.5)
    find_program(TCL_TCLSH NAMES tclsh)
    mark_as_advanced(TCL_TCLSH)
    if(TCL_TCLSH)
      execute_process(
        COMMAND "${CMAKE_COMMAND}" -E echo "puts $tcl_version"
        COMMAND "${TCL_TCLSH}"
        OUTPUT_VARIABLE TCL_TCLSH_VERSION
        ERROR_QUIET
        OUTPUT_STRIP_TRAILING_WHITESPACE
      )
      if(TCL_TCLSH_VERSION MATCHES "^[0-9]+\\.[0-9]+$")
        list(INSERT TCL_SEARCH_VERSIONS 0 "${TCL_TCLSH_VERSION}")
        list(REMOVE_DUPLICATES TCL_SEARCH_VERSIONS)
      endif()
    endif()
  endif()
  foreach(version ${TCL_SEARCH_VERSIONS})
    tcl_find_version("${version}")
    if(TCL_INCLUDE_PATH AND TCL_LIBRARY)
      break()
    endif()
  endforeach()
endif()

# Library without version in its name (for example the framework on macOS).
if(NOT TCL_INCLUDE_PATH AND NOT TCL_LIBRARY)
  find_library(TCL_LIBRARY NAMES tcl Tcl)
  if(TCL_LIBRARY)
    tcl_get_library_version("${TCL_LIBRARY}" TCL_LIBRARY_VERSION)
    if(TCL_LIBRARY_VERSION)
      tcl_find_version("${TCL_LIBRARY_VERSION}")
    elseif(TCL_LIBRARY MATCHES "\\.framework")
      find_path(TCL_INCLUDE_PATH NAMES tcl.h
        HINTS "${TCL_LIBRARY}/Headers" NO_DEFAULT_PATH)
    endif()
  endif()
endif()

tcl_get_header_version("${TCL_INCLUDE_PATH}" TCL_VERSION)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(TCL
  REQUIRED_VARS TCL_LIBRARY TCL_INCLUDE_PATH
  VERSION_VAR TCL_VERSION
)

mark_as_advanced(TCL_INCLUDE_PATH TCL_LIBRARY)

# Keep the paths found, to know which one is changed in the next detection.
if(TCL_FOUND)
  set(TCL_LAST_INCLUDE_PATH "${TCL_INCLUDE_PATH}" CACHE INTERNAL "")
  set(TCL_LAST_LIBRARY "${TCL_LIBRARY}" CACHE INTERNAL "")
endif()
