//
// Created by petros on 12/11/26.
//

#ifndef VOXEL_MANIA_SDF_H
#define VOXEL_MANIA_SDF_H

#include <cstdint>

#include "RendererTypes.h"
#include "sdf_export.h"

struct Perlin_pars;
struct Vector2D;
struct Vector3D;

struct sample_contours_2D_result {
    Line2D *lines;
    uint32_t line_count;
};


struct sample_contours_3D_result {
    Vector3D *vertices;
    uint32_t vertice_count;
    uint32_t *indices;
    uint32_t indice_count;
};

struct sample_SDF_grid_result {
    float *samples;
    size_t sample_count;
};

struct Sphere {
    Vector3D center;
    float radius;
};

SDF_EXPORT float sample_sphere_density(Vector3D &point, float radius);

SDF_EXPORT float sample_sphere_density(const Vector3D &point, const Vector3D &sphere_center, float radius);

SDF_EXPORT float sample_cirlce_density(const Vector2D &p, const Vector2D &circle_center, float radius);

// assume no rotation or translation for now
SDF_EXPORT float sample_plane_density(const Vector3D &p, const Vector3D &normal);

SDF_EXPORT sample_contours_2D_result sample_contours_2D(float *samples,float step_per_axis, Vector3D grid_bottom_left_world_space, size_t samples_per_axis);

SDF_EXPORT sample_contours_3D_result sample_contours_3D(const float *samples,size_t samples_per_axis,float step_per_axis, Vector3D grid_bottom_left_world_space);




SDF_EXPORT float union_sdf(float d1, float d2);

SDF_EXPORT float subtraction_sdf(float d1, float d2);

SDF_EXPORT float smin(float a, float b, float k) ;

SDF_EXPORT float smax(float a, float b, float k);

SDF_EXPORT float union_sdf_smooth(float d1, float d2, float k);

SDF_EXPORT float subtraction_sdf_smooth(float d1, float d2, float k);

SDF_EXPORT sample_SDF_grid_result sample_grid_with_spheres(
    const Sphere *spheres,
    size_t sphere_count,
    const Vector3D &grid_bottom_left,
    size_t samples_per_axis,
    float step_per_axis
);

SDF_EXPORT sample_SDF_grid_result sample_grid_with_perlin(
    const Perlin_pars &pars,
    const Vector3D &grid_bottom_left,
    size_t samples_per_axis,
    float step_per_axis,
    float terrain_amplitude,
    float ground_height
) ;

SDF_EXPORT sample_contours_3D_result DEMO_3D_Perlin_Contour_Space();


// counts triangles whose surface faces downward: overhang undersides and cave ceilings.
// threshold < 0 ignores near-vertical walls that tilt down only slightly.
size_t count_downward_triangles(const Vector3D *vertices, const uint32_t *indices, const uint32_t indice_count, float threshold = -0.1f) {
    size_t count = 0;
    for (size_t i = 0; i + 2 < indice_count; i += 3) {

        const size_t i_0=indices[i];
        const size_t i_1=indices[i+1];
        const size_t i_2=indices[i+2];

        const Vector3D e0 = vertices[i_1] - vertices[i_0];
        const Vector3D e1 = vertices[i_2] - vertices[i_0];
        const Vector3D n = normalize(cross(e0, e1));
        if (n.z < threshold) {
            ++count;
        }
    }
    return count;
}





#endif //VOXEL_MANIA_SDF_H
