# Injected into every OGRE-coupled dependency via CMAKE_PROJECT_INCLUDE, which
# CMake processes as the LAST step of the project's project() call.
#
# Use CMAKE_PROJECT_INCLUDE, not CMAKE_PROJECT_INCLUDE_BEFORE. The _BEFORE
# variant runs as the *first* step of project(), before the toolchain has
# finished setting up compiler and find configuration - PROJECT_NAME is still
# empty there, and find_package(ZLIB) simply returns FALSE no matter how the
# find-root variables are set. That failure is silent and looks exactly like a
# missing library.
#
# Why this exists
# ---------------
# OGRE 14's installed OGREConfig.cmake calls no find_dependency() whatsoever,
# but the targets it exports still name ZLIB::ZLIB, PNG::PNG and
# Freetype::Freetype in their INTERFACE_LINK_LIBRARIES. So any consumer that
# does find_package(OGRE) without having already found those itself dies with:
#
#     The link interface of target "Codec_STBI" contains:
#       ZLIB::ZLIB
#     but the target was not found.
#
# That is an upstream packaging gap. It bites harder when cross-compiling,
# because a desktop consumer often finds a system zlib by accident and never
# notices the omission.
#
# The alternative was a PATCH_COMMAND per dependency, editing each project's
# CMakeLists to insert find_package calls. This is less invasive: no third-party
# source is modified, and the shim applies uniformly to PagedGeometry, MyGUI,
# Caelum and eventually the Trussline app itself.
#
# QUIET rather than REQUIRED on purpose: a dependency that genuinely does not
# need one of these should not be blocked by it. The failure we are preventing
# happens at find_package(OGRE), and by then whichever of these exist will have
# defined their imported targets.

find_package(ZLIB QUIET)
find_package(PNG QUIET)
find_package(Freetype QUIET)

# Report what actually got defined. When this shim is wrong the symptom appears
# much later and somewhere else entirely - as "the link interface of target X
# contains ZLIB::ZLIB but the target was not found", raised from inside OGRE's
# own OgreTargets.cmake - so it is worth saying plainly here whether the
# imported targets exist.
foreach(_tl_dep ZLIB::ZLIB PNG::PNG Freetype::Freetype)
  if(TARGET ${_tl_dep})
    message(STATUS "[trussline] ${PROJECT_NAME}: ${_tl_dep} available")
  else()
    message(STATUS "[trussline] ${PROJECT_NAME}: ${_tl_dep} NOT found "
                   "- OGRE's exported targets will fail to resolve if they need it")
  endif()
endforeach()
