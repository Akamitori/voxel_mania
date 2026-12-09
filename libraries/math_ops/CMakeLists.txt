include(../../cmake_scripts/link_and_export_utilities.cmake)

# Header-only: INTERFACE target that just exposes this directory as an include path.
add_and_export_library(math_ops TYPE INTERFACE)
