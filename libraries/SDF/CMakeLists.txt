include(../../cmake_scripts/link_and_export_utilities.cmake)

add_and_export_library(SDF TYPE SHARED FILES
        SDF.cpp
)

target_link_libraries(SDF
        PUBLIC
        LinearAlgebra        # Camera uses Vector3D in public header
        Common_Lib_Types
        Randomness
        PRIVATE
        math_ops
)