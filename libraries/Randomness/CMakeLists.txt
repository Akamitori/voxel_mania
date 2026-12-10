include(../../cmake_scripts/link_and_export_utilities.cmake)

add_and_export_library(Randomness TYPE SHARED FILES
        Perlin.cpp
        RandomNumberGeneration.cpp
)

target_link_libraries(Randomness
        PRIVATE
        math_ops           # Internal only (header-only: floor_to_int, lerp, is_equal)
        LinearAlgebra      # Internal only (Vector2D/Vector3D + dot() in Perlin.cpp)
)