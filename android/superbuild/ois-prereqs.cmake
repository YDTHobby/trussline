# Generates OISPrereqs.h from the OISPrereqs.h.in template shipped by OIS.
#
# OIS does not ship OISPrereqs.h - it ships a template that its own CMake
# expands at configure time. Copying the headers alone therefore produces a set
# where every single one fails, because they all include "OISPrereqs.h" and it
# is not there. The symptom is 69 identical "'OISPrereqs.h' file not found"
# errors that look like a broken include path rather than a missing file.
#
# We install headers only (see the ois-headers target and D-006), so OIS's own
# CMake never runs and never generates it. All the template actually needs is
# four version numbers, so substitute them here rather than dragging in OIS's
# build system for a library we are deliberately not building.
#
# Invoked as:
#   cmake -DTL_OIS_IN=<src>/includes/OISPrereqs.h.in
#         -DTL_OIS_OUT=<dst>/OISPrereqs.h
#         -DTL_OIS_VERSION=1.5.1
#         -P ois-prereqs.cmake

if(NOT TL_OIS_IN OR NOT TL_OIS_OUT OR NOT TL_OIS_VERSION)
  message(FATAL_ERROR "ois-prereqs.cmake needs TL_OIS_IN, TL_OIS_OUT and TL_OIS_VERSION")
endif()

string(REPLACE "." ";" _ois_parts "${TL_OIS_VERSION}")
list(GET _ois_parts 0 OIS_MAJOR_VERSION)
list(GET _ois_parts 1 OIS_MINOR_VERSION)
list(GET _ois_parts 2 OIS_PATCH_VERSION)
set(OIS_SOVERSION "${TL_OIS_VERSION}")

configure_file("${TL_OIS_IN}" "${TL_OIS_OUT}" @ONLY)
message(STATUS "Generated ${TL_OIS_OUT} for OIS ${TL_OIS_VERSION}")
