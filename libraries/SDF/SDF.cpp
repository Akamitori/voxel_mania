//
// Created by petros on 12/11/26.
//

#include "SDF.h"

#include <cfloat>
#include <cmath>
#include <string.h>
#include <stdlib.h>

#include "math_ops.h"
#include "Perlin.h"
#include "Vector2D.h"
#include "Vector3D.h"


static bool get_line_point(size_t edge_corners[12][2],
                    const size_t edge_index,
                    const float cell_samples[4],
                    const Vector3D cell_corners[4],
                    Vector3D &result);

constexpr size_t no_edge_2D = -1;


float sample_sphere_density(Vector3D &point, float radius) {
    return magnitude(point) - radius;
}

 float sample_sphere_density(const Vector3D &point, const Vector3D &sphere_center, float radius) {
    return magnitude(point - sphere_center) - radius;
}

 float sample_cirlce_density(const Vector2D &p, const Vector2D &circle_center, float radius) {
    // express the point in terms of the circles local space
    const Vector2D res{p.x - circle_center.x, p.y - circle_center.y};
    float magnitude = sqrtf(res.x * res.x + res.y * res.y);
    return magnitude - radius;
}

// assume no rotation or translation for now
 float sample_plane_density(const Vector3D &p, const Vector3D &normal) {
    return dot(p, normal);
}

sample_contours_2D_result sample_contours_2D(float *samples,float step_per_axis, Vector3D grid_bottom_left_world_space, size_t samples_per_axis) {
    float cell_samples[4];
    const size_t max_line_no = 2 * (samples_per_axis - 1) * (samples_per_axis - 1);

    sample_contours_2D_result sample_result{};
    sample_result.lines= (Line2D *) malloc(sizeof(Line2D) * max_line_no);
    sample_result.line_count=0;


    // which edges provide a point

    size_t edge_cases[16][4]{
        {no_edge_2D, no_edge_2D, no_edge_2D, no_edge_2D},
        {0, 3, no_edge_2D, no_edge_2D},
        {0, 1, no_edge_2D, no_edge_2D},
        {1, 3, no_edge_2D, no_edge_2D},

        {1, 2, no_edge_2D, no_edge_2D},
        {0, 1, 2, 3},
        {0, 2, no_edge_2D, no_edge_2D},
        {2, 3, no_edge_2D, no_edge_2D},

        {2, 3, no_edge_2D, no_edge_2D},
        {0, 2, no_edge_2D, no_edge_2D},
        {0, 3, 1, 2},
        {1, 2, no_edge_2D, no_edge_2D},

        {1, 3, no_edge_2D, no_edge_2D},
        {0, 1, no_edge_2D, no_edge_2D},
        {0, 3, no_edge_2D, no_edge_2D},
        {no_edge_2D, no_edge_2D, no_edge_2D, no_edge_2D},
    };

    // what are the corners of those edges
    size_t edge_corners[4][2] = {
        // bottom edge
        {0, 1},
        // right edge
        {1, 2},
        // top edge
        {3, 2},
        // left edge
        {0, 3}
    };

    size_t cell_per_axis_2D = samples_per_axis - 1;
    for (size_t z = 0; z < cell_per_axis_2D; ++z) {
        for (size_t x = 0; x < cell_per_axis_2D; ++x) {
            const size_t lower_left = z * samples_per_axis + x;
            const size_t lower_right = lower_left + 1;
            const size_t upper_left = lower_left + samples_per_axis;
            const size_t upper_right = upper_left + 1;

            cell_samples[0] = samples[lower_left];
            cell_samples[1] = samples[lower_right];
            cell_samples[2] = samples[upper_right];
            cell_samples[3] = samples[upper_left];

            const bool sample_lower_left = cell_samples[0] > 0;
            const bool sample_lower_right = cell_samples[1] > 0;

            const bool sample_upper_right = cell_samples[2] > 0;
            const bool sample_upper_left = cell_samples[3] > 0;

            uint8_t case_index = 0;

            case_index |= sample_lower_left;
            case_index |= sample_lower_right << 1;
            case_index |= sample_upper_right << 2;
            case_index |= sample_upper_left << 3;

            if (case_index == 0 || case_index == 15) {
                continue;
            }

            const Vector3D bottom_left_corner = grid_bottom_left_world_space + Vector3D{x * step_per_axis, 0, z * step_per_axis};

            const Vector3D cell_corners[4] = {
                bottom_left_corner,
                bottom_left_corner + Vector3D{step_per_axis, 0, 0},
                bottom_left_corner + Vector3D{step_per_axis, 0, step_per_axis},
                bottom_left_corner + Vector3D{0, 0, step_per_axis}
            };

            // which edges are we using
            size_t (*sampling_case)[4] = &edge_cases[case_index];

            // our formulais d(t)= d0+t(d1-d0). solve for t you get the pick
            for (size_t sample_edges = 0; sample_edges < 4; sample_edges += 2) {
                Line2D result;
                Vector3D point{};
                const size_t edge_index_0 = (*sampling_case)[sample_edges];
                if (!get_line_point(edge_corners, edge_index_0, cell_samples, cell_corners, point)) {
                    break;
                }
                result.point1 = point;

                const size_t edge_index_1 = (*sampling_case)[sample_edges + 1];
                if (!get_line_point(edge_corners, edge_index_1, cell_samples, cell_corners, point)) {
                    break;
                }
                result.point2 = point;
                sample_result.lines[sample_result.line_count++] = result;
            }
        }
    }
    return sample_result;
}

static bool get_line_point(size_t edge_corners[12][2],
                    const size_t edge_index,
                    const float cell_samples[4],
                    const Vector3D cell_corners[4],
                    Vector3D &result) {
    if (edge_index == no_edge_2D) {
        return false;
    }

    const size_t e_0_corner_0_index = edge_corners[edge_index][0];
    const size_t e_0_corner_1_index = edge_corners[edge_index][1];

    const float edge_0_d0 = cell_samples[e_0_corner_0_index];
    const float edge_0_d1 = cell_samples[e_0_corner_1_index];
    const float interpol_factor_0 = edge_0_d0 / (edge_0_d0 - edge_0_d1);

    const Vector3D edge_0_corner_0 = cell_corners[e_0_corner_0_index];
    const Vector3D edge_0_corner_1 = cell_corners[e_0_corner_1_index];
    const Vector3D vertice_0 = edge_0_corner_0 * (1 - interpol_factor_0)
                               + edge_0_corner_1 * interpol_factor_0;
    result = vertice_0;
    return true;
}

sample_contours_3D_result sample_contours_3D(const float *samples,
    size_t samples_per_axis,
                                   float step_per_axis,
                                   Vector3D grid_bottom_left_world_space
                                   ) {
    static int8_t triTable[256][13] =
    {
        {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {8, 3, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {9, 0, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {8, 3, 1, 8, 1, 9, -1, -1, -1, -1, -1, -1, -1},
        {10, 1, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {8, 3, 0, 1, 2, 10, -1, -1, -1, -1, -1, -1, -1},
        {9, 0, 2, 9, 2, 10, -1, -1, -1, -1, -1, -1, -1},
        {3, 2, 8, 2, 10, 8, 8, 10, 9, -1, -1, -1, -1},
        {11, 2, 3, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {11, 2, 0, 11, 0, 8, -1, -1, -1, -1, -1, -1, -1},
        {11, 2, 3, 0, 1, 9, -1, -1, -1, -1, -1, -1, -1},
        {2, 1, 11, 1, 9, 11, 11, 9, 8, -1, -1, -1, -1},
        {10, 1, 3, 10, 3, 11, -1, -1, -1, -1, -1, -1, -1},
        {1, 0, 10, 0, 8, 10, 10, 8, 11, -1, -1, -1, -1},
        {0, 3, 9, 3, 11, 9, 9, 11, 10, -1, -1, -1, -1},
        {8, 10, 9, 8, 11, 10, -1, -1, -1, -1, -1, -1, -1},
        {8, 4, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {3, 0, 4, 3, 4, 7, -1, -1, -1, -1, -1, -1, -1},
        {1, 9, 0, 8, 4, 7, -1, -1, -1, -1, -1, -1, -1},
        {9, 4, 1, 4, 7, 1, 1, 7, 3, -1, -1, -1, -1},
        {10, 1, 2, 8, 4, 7, -1, -1, -1, -1, -1, -1, -1},
        {2, 10, 1, 0, 4, 7, 0, 7, 3, -1, -1, -1, -1},
        {4, 7, 8, 0, 2, 10, 0, 10, 9, -1, -1, -1, -1},
        {2, 7, 3, 2, 9, 7, 7, 9, 4, 2, 10, 9, -1},
        {2, 3, 11, 7, 8, 4, -1, -1, -1, -1, -1, -1, -1},
        {7, 11, 4, 11, 2, 4, 4, 2, 0, -1, -1, -1, -1},
        {3, 11, 2, 4, 7, 8, 9, 0, 1, -1, -1, -1, -1},
        {2, 7, 11, 2, 1, 7, 1, 4, 7, 1, 9, 4, -1},
        {8, 4, 7, 11, 10, 1, 11, 1, 3, -1, -1, -1, -1},
        {11, 4, 7, 1, 4, 11, 1, 11, 10, 1, 0, 4, -1},
        {3, 8, 0, 7, 11, 4, 11, 9, 4, 11, 10, 9, -1},
        {7, 11, 4, 4, 11, 9, 11, 10, 9, -1, -1, -1, -1},
        {9, 5, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {3, 0, 8, 4, 9, 5, -1, -1, -1, -1, -1, -1, -1},
        {5, 4, 0, 5, 0, 1, -1, -1, -1, -1, -1, -1, -1},
        {4, 8, 5, 8, 3, 5, 5, 3, 1, -1, -1, -1, -1},
        {2, 10, 1, 9, 5, 4, -1, -1, -1, -1, -1, -1, -1},
        {0, 8, 3, 5, 4, 9, 10, 1, 2, -1, -1, -1, -1},
        {10, 5, 2, 5, 4, 2, 2, 4, 0, -1, -1, -1, -1},
        {3, 4, 8, 3, 2, 4, 2, 5, 4, 2, 10, 5, -1},
        {11, 2, 3, 9, 5, 4, -1, -1, -1, -1, -1, -1, -1},
        {9, 5, 4, 8, 11, 2, 8, 2, 0, -1, -1, -1, -1},
        {3, 11, 2, 1, 5, 4, 1, 4, 0, -1, -1, -1, -1},
        {8, 5, 4, 2, 5, 8, 2, 8, 11, 2, 1, 5, -1},
        {5, 4, 9, 1, 3, 11, 1, 11, 10, -1, -1, -1, -1},
        {0, 9, 1, 4, 8, 5, 8, 10, 5, 8, 11, 10, -1},
        {3, 4, 0, 3, 10, 4, 4, 10, 5, 3, 11, 10, -1},
        {4, 8, 5, 5, 8, 10, 8, 11, 10, -1, -1, -1, -1},
        {9, 5, 7, 9, 7, 8, -1, -1, -1, -1, -1, -1, -1},
        {0, 9, 3, 9, 5, 3, 3, 5, 7, -1, -1, -1, -1},
        {8, 0, 7, 0, 1, 7, 7, 1, 5, -1, -1, -1, -1},
        {1, 7, 3, 1, 5, 7, -1, -1, -1, -1, -1, -1, -1},
        {1, 2, 10, 5, 7, 8, 5, 8, 9, -1, -1, -1, -1},
        {9, 1, 0, 10, 5, 2, 5, 3, 2, 5, 7, 3, -1},
        {5, 2, 10, 8, 2, 5, 8, 5, 7, 8, 0, 2, -1},
        {10, 5, 2, 2, 5, 3, 5, 7, 3, -1, -1, -1, -1},
        {11, 2, 3, 8, 9, 5, 8, 5, 7, -1, -1, -1, -1},
        {9, 2, 0, 9, 7, 2, 2, 7, 11, 9, 5, 7, -1},
        {0, 3, 8, 2, 1, 11, 1, 7, 11, 1, 5, 7, -1},
        {2, 1, 11, 11, 1, 7, 1, 5, 7, -1, -1, -1, -1},
        {3, 9, 1, 3, 8, 9, 7, 11, 10, 7, 10, 5, -1},
        {9, 1, 0, 10, 7, 11, 10, 5, 7, -1, -1, -1, -1},
        {3, 8, 0, 7, 10, 5, 7, 11, 10, -1, -1, -1, -1},
        {11, 5, 7, 11, 10, 5, -1, -1, -1, -1, -1, -1, -1},
        {10, 6, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {8, 3, 0, 10, 6, 5, -1, -1, -1, -1, -1, -1, -1},
        {0, 1, 9, 5, 10, 6, -1, -1, -1, -1, -1, -1, -1},
        {10, 6, 5, 9, 8, 3, 9, 3, 1, -1, -1, -1, -1},
        {1, 2, 6, 1, 6, 5, -1, -1, -1, -1, -1, -1, -1},
        {0, 8, 3, 2, 6, 5, 2, 5, 1, -1, -1, -1, -1},
        {5, 9, 6, 9, 0, 6, 6, 0, 2, -1, -1, -1, -1},
        {9, 6, 5, 3, 6, 9, 3, 9, 8, 3, 2, 6, -1},
        {3, 11, 2, 10, 6, 5, -1, -1, -1, -1, -1, -1, -1},
        {6, 5, 10, 2, 0, 8, 2, 8, 11, -1, -1, -1, -1},
        {1, 9, 0, 6, 5, 10, 11, 2, 3, -1, -1, -1, -1},
        {1, 10, 2, 5, 9, 6, 9, 11, 6, 9, 8, 11, -1},
        {11, 6, 3, 6, 5, 3, 3, 5, 1, -1, -1, -1, -1},
        {0, 5, 1, 0, 11, 5, 5, 11, 6, 0, 8, 11, -1},
        {0, 5, 9, 0, 3, 5, 3, 6, 5, 3, 11, 6, -1},
        {5, 9, 6, 6, 9, 11, 9, 8, 11, -1, -1, -1, -1},
        {10, 6, 5, 4, 7, 8, -1, -1, -1, -1, -1, -1, -1},
        {5, 10, 6, 7, 3, 0, 7, 0, 4, -1, -1, -1, -1},
        {5, 10, 6, 0, 1, 9, 8, 4, 7, -1, -1, -1, -1},
        {4, 5, 9, 6, 7, 10, 7, 1, 10, 7, 3, 1, -1},
        {7, 8, 4, 5, 1, 2, 5, 2, 6, -1, -1, -1, -1},
        {4, 1, 0, 4, 5, 1, 6, 7, 3, 6, 3, 2, -1},
        {9, 4, 5, 8, 0, 7, 0, 6, 7, 0, 2, 6, -1},
        {4, 5, 9, 6, 3, 2, 6, 7, 3, -1, -1, -1, -1},
        {7, 8, 4, 2, 3, 11, 10, 6, 5, -1, -1, -1, -1},
        {11, 6, 7, 10, 2, 5, 2, 4, 5, 2, 0, 4, -1},
        {11, 6, 7, 8, 0, 3, 1, 10, 2, 9, 4, 5, -1},
        {6, 7, 11, 1, 10, 2, 9, 4, 5, -1, -1, -1, -1},
        {6, 7, 11, 4, 5, 8, 5, 3, 8, 5, 1, 3, -1},
        {6, 7, 11, 4, 1, 0, 4, 5, 1, -1, -1, -1, -1},
        {4, 5, 9, 3, 8, 0, 11, 6, 7, -1, -1, -1, -1},
        {9, 4, 5, 7, 11, 6, -1, -1, -1, -1, -1, -1, -1},
        {10, 6, 4, 10, 4, 9, -1, -1, -1, -1, -1, -1, -1},
        {8, 3, 0, 9, 10, 6, 9, 6, 4, -1, -1, -1, -1},
        {1, 10, 0, 10, 6, 0, 0, 6, 4, -1, -1, -1, -1},
        {8, 6, 4, 8, 1, 6, 6, 1, 10, 8, 3, 1, -1},
        {9, 1, 4, 1, 2, 4, 4, 2, 6, -1, -1, -1, -1},
        {1, 0, 9, 3, 2, 8, 2, 4, 8, 2, 6, 4, -1},
        {2, 4, 0, 2, 6, 4, -1, -1, -1, -1, -1, -1, -1},
        {3, 2, 8, 8, 2, 4, 2, 6, 4, -1, -1, -1, -1},
        {2, 3, 11, 6, 4, 9, 6, 9, 10, -1, -1, -1, -1},
        {0, 10, 2, 0, 9, 10, 4, 8, 11, 4, 11, 6, -1},
        {10, 2, 1, 11, 6, 3, 6, 0, 3, 6, 4, 0, -1},
        {10, 2, 1, 11, 4, 8, 11, 6, 4, -1, -1, -1, -1},
        {1, 4, 9, 11, 4, 1, 11, 1, 3, 11, 6, 4, -1},
        {0, 9, 1, 4, 11, 6, 4, 8, 11, -1, -1, -1, -1},
        {11, 6, 3, 3, 6, 0, 6, 4, 0, -1, -1, -1, -1},
        {8, 6, 4, 8, 11, 6, -1, -1, -1, -1, -1, -1, -1},
        {6, 7, 10, 7, 8, 10, 10, 8, 9, -1, -1, -1, -1},
        {9, 3, 0, 6, 3, 9, 6, 9, 10, 6, 7, 3, -1},
        {6, 1, 10, 6, 7, 1, 7, 0, 1, 7, 8, 0, -1},
        {6, 7, 10, 10, 7, 1, 7, 3, 1, -1, -1, -1, -1},
        {7, 2, 6, 7, 9, 2, 2, 9, 1, 7, 8, 9, -1},
        {1, 0, 9, 3, 6, 7, 3, 2, 6, -1, -1, -1, -1},
        {8, 0, 7, 7, 0, 6, 0, 2, 6, -1, -1, -1, -1},
        {2, 7, 3, 2, 6, 7, -1, -1, -1, -1, -1, -1, -1},
        {7, 11, 6, 3, 8, 2, 8, 10, 2, 8, 9, 10, -1},
        {11, 6, 7, 10, 0, 9, 10, 2, 0, -1, -1, -1, -1},
        {2, 1, 10, 7, 11, 6, 8, 0, 3, -1, -1, -1, -1},
        {1, 10, 2, 6, 7, 11, -1, -1, -1, -1, -1, -1, -1},
        {7, 11, 6, 3, 9, 1, 3, 8, 9, -1, -1, -1, -1},
        {9, 1, 0, 11, 6, 7, -1, -1, -1, -1, -1, -1, -1},
        {0, 3, 8, 11, 6, 7, -1, -1, -1, -1, -1, -1, -1},
        {11, 6, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {11, 7, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {0, 8, 3, 11, 7, 6, -1, -1, -1, -1, -1, -1, -1},
        {9, 0, 1, 11, 7, 6, -1, -1, -1, -1, -1, -1, -1},
        {7, 6, 11, 3, 1, 9, 3, 9, 8, -1, -1, -1, -1},
        {1, 2, 10, 6, 11, 7, -1, -1, -1, -1, -1, -1, -1},
        {2, 10, 1, 7, 6, 11, 8, 3, 0, -1, -1, -1, -1},
        {11, 7, 6, 10, 9, 0, 10, 0, 2, -1, -1, -1, -1},
        {7, 6, 11, 3, 2, 8, 8, 2, 10, 8, 10, 9, -1},
        {2, 3, 7, 2, 7, 6, -1, -1, -1, -1, -1, -1, -1},
        {8, 7, 0, 7, 6, 0, 0, 6, 2, -1, -1, -1, -1},
        {1, 9, 0, 3, 7, 6, 3, 6, 2, -1, -1, -1, -1},
        {7, 6, 2, 7, 2, 9, 2, 1, 9, 7, 9, 8, -1},
        {6, 10, 7, 10, 1, 7, 7, 1, 3, -1, -1, -1, -1},
        {6, 10, 1, 6, 1, 7, 7, 1, 0, 7, 0, 8, -1},
        {9, 0, 3, 6, 9, 3, 6, 10, 9, 6, 3, 7, -1},
        {6, 10, 7, 7, 10, 8, 10, 9, 8, -1, -1, -1, -1},
        {8, 4, 6, 8, 6, 11, -1, -1, -1, -1, -1, -1, -1},
        {11, 3, 6, 3, 0, 6, 6, 0, 4, -1, -1, -1, -1},
        {0, 1, 9, 4, 6, 11, 4, 11, 8, -1, -1, -1, -1},
        {1, 9, 4, 11, 1, 4, 11, 3, 1, 11, 4, 6, -1},
        {10, 1, 2, 11, 8, 4, 11, 4, 6, -1, -1, -1, -1},
        {10, 1, 2, 11, 3, 6, 6, 3, 0, 6, 0, 4, -1},
        {0, 2, 10, 0, 10, 9, 4, 11, 8, 4, 6, 11, -1},
        {2, 11, 3, 6, 9, 4, 6, 10, 9, -1, -1, -1, -1},
        {3, 8, 2, 8, 4, 2, 2, 4, 6, -1, -1, -1, -1},
        {2, 0, 4, 2, 4, 6, -1, -1, -1, -1, -1, -1, -1},
        {1, 9, 0, 3, 8, 2, 2, 8, 4, 2, 4, 6, -1},
        {9, 4, 1, 1, 4, 2, 4, 6, 2, -1, -1, -1, -1},
        {8, 4, 6, 8, 6, 1, 6, 10, 1, 8, 1, 3, -1},
        {1, 0, 10, 10, 0, 6, 0, 4, 6, -1, -1, -1, -1},
        {8, 0, 3, 9, 6, 10, 9, 4, 6, -1, -1, -1, -1},
        {10, 4, 6, 10, 9, 4, -1, -1, -1, -1, -1, -1, -1},
        {9, 5, 4, 7, 6, 11, -1, -1, -1, -1, -1, -1, -1},
        {4, 9, 5, 3, 0, 8, 11, 7, 6, -1, -1, -1, -1},
        {6, 11, 7, 4, 0, 1, 4, 1, 5, -1, -1, -1, -1},
        {6, 11, 7, 4, 8, 5, 5, 8, 3, 5, 3, 1, -1},
        {6, 11, 7, 1, 2, 10, 9, 5, 4, -1, -1, -1, -1},
        {11, 7, 6, 8, 3, 0, 1, 2, 10, 9, 5, 4, -1},
        {11, 7, 6, 10, 5, 2, 2, 5, 4, 2, 4, 0, -1},
        {7, 4, 8, 2, 11, 3, 10, 5, 6, -1, -1, -1, -1},
        {4, 9, 5, 6, 2, 3, 6, 3, 7, -1, -1, -1, -1},
        {9, 5, 4, 8, 7, 0, 0, 7, 6, 0, 6, 2, -1},
        {4, 0, 1, 4, 1, 5, 6, 3, 7, 6, 2, 3, -1},
        {7, 4, 8, 5, 2, 1, 5, 6, 2, -1, -1, -1, -1},
        {4, 9, 5, 6, 10, 7, 7, 10, 1, 7, 1, 3, -1},
        {5, 6, 10, 0, 9, 1, 8, 7, 4, -1, -1, -1, -1},
        {5, 6, 10, 7, 0, 3, 7, 4, 0, -1, -1, -1, -1},
        {10, 5, 6, 4, 8, 7, -1, -1, -1, -1, -1, -1, -1},
        {5, 6, 9, 6, 11, 9, 9, 11, 8, -1, -1, -1, -1},
        {0, 9, 5, 0, 5, 3, 3, 5, 6, 3, 6, 11, -1},
        {0, 1, 5, 0, 5, 11, 5, 6, 11, 0, 11, 8, -1},
        {11, 3, 6, 6, 3, 5, 3, 1, 5, -1, -1, -1, -1},
        {1, 2, 10, 5, 6, 9, 9, 6, 11, 9, 11, 8, -1},
        {1, 0, 9, 6, 10, 5, 11, 3, 2, -1, -1, -1, -1},
        {6, 10, 5, 2, 8, 0, 2, 11, 8, -1, -1, -1, -1},
        {3, 2, 11, 10, 5, 6, -1, -1, -1, -1, -1, -1, -1},
        {9, 5, 6, 3, 9, 6, 3, 8, 9, 3, 6, 2, -1},
        {5, 6, 9, 9, 6, 0, 6, 2, 0, -1, -1, -1, -1},
        {0, 3, 8, 2, 5, 6, 2, 1, 5, -1, -1, -1, -1},
        {1, 6, 2, 1, 5, 6, -1, -1, -1, -1, -1, -1, -1},
        {10, 5, 6, 9, 3, 8, 9, 1, 3, -1, -1, -1, -1},
        {0, 9, 1, 5, 6, 10, -1, -1, -1, -1, -1, -1, -1},
        {8, 0, 3, 10, 5, 6, -1, -1, -1, -1, -1, -1, -1},
        {10, 5, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {11, 7, 5, 11, 5, 10, -1, -1, -1, -1, -1, -1, -1},
        {3, 0, 8, 7, 5, 10, 7, 10, 11, -1, -1, -1, -1},
        {9, 0, 1, 10, 11, 7, 10, 7, 5, -1, -1, -1, -1},
        {3, 1, 9, 3, 9, 8, 7, 10, 11, 7, 5, 10, -1},
        {2, 11, 1, 11, 7, 1, 1, 7, 5, -1, -1, -1, -1},
        {0, 8, 3, 2, 11, 1, 1, 11, 7, 1, 7, 5, -1},
        {9, 0, 2, 9, 2, 7, 2, 11, 7, 9, 7, 5, -1},
        {11, 3, 2, 8, 5, 9, 8, 7, 5, -1, -1, -1, -1},
        {10, 2, 5, 2, 3, 5, 5, 3, 7, -1, -1, -1, -1},
        {5, 10, 2, 8, 5, 2, 8, 7, 5, 8, 2, 0, -1},
        {9, 0, 1, 10, 2, 5, 5, 2, 3, 5, 3, 7, -1},
        {1, 10, 2, 5, 8, 7, 5, 9, 8, -1, -1, -1, -1},
        {1, 3, 7, 1, 7, 5, -1, -1, -1, -1, -1, -1, -1},
        {8, 7, 0, 0, 7, 1, 7, 5, 1, -1, -1, -1, -1},
        {0, 3, 9, 9, 3, 5, 3, 7, 5, -1, -1, -1, -1},
        {9, 7, 5, 9, 8, 7, -1, -1, -1, -1, -1, -1, -1},
        {4, 5, 8, 5, 10, 8, 8, 10, 11, -1, -1, -1, -1},
        {3, 0, 4, 3, 4, 10, 4, 5, 10, 3, 10, 11, -1},
        {0, 1, 9, 4, 5, 8, 8, 5, 10, 8, 10, 11, -1},
        {5, 9, 4, 1, 11, 3, 1, 10, 11, -1, -1, -1, -1},
        {8, 4, 5, 2, 8, 5, 2, 11, 8, 2, 5, 1, -1},
        {3, 2, 11, 1, 4, 5, 1, 0, 4, -1, -1, -1, -1},
        {9, 4, 5, 8, 2, 11, 8, 0, 2, -1, -1, -1, -1},
        {11, 3, 2, 9, 4, 5, -1, -1, -1, -1, -1, -1, -1},
        {3, 8, 4, 3, 4, 2, 2, 4, 5, 2, 5, 10, -1},
        {10, 2, 5, 5, 2, 4, 2, 0, 4, -1, -1, -1, -1},
        {0, 3, 8, 5, 9, 4, 10, 2, 1, -1, -1, -1, -1},
        {2, 1, 10, 9, 4, 5, -1, -1, -1, -1, -1, -1, -1},
        {4, 5, 8, 8, 5, 3, 5, 1, 3, -1, -1, -1, -1},
        {5, 0, 4, 5, 1, 0, -1, -1, -1, -1, -1, -1, -1},
        {3, 8, 0, 4, 5, 9, -1, -1, -1, -1, -1, -1, -1},
        {9, 4, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {7, 4, 11, 4, 9, 11, 11, 9, 10, -1, -1, -1, -1},
        {3, 0, 8, 7, 4, 11, 11, 4, 9, 11, 9, 10, -1},
        {11, 7, 4, 1, 11, 4, 1, 10, 11, 1, 4, 0, -1},
        {8, 7, 4, 11, 1, 10, 11, 3, 1, -1, -1, -1, -1},
        {2, 11, 7, 2, 7, 1, 1, 7, 4, 1, 4, 9, -1},
        {3, 2, 11, 4, 8, 7, 9, 1, 0, -1, -1, -1, -1},
        {7, 4, 11, 11, 4, 2, 4, 0, 2, -1, -1, -1, -1},
        {2, 11, 3, 7, 4, 8, -1, -1, -1, -1, -1, -1, -1},
        {2, 3, 7, 2, 7, 9, 7, 4, 9, 2, 9, 10, -1},
        {4, 8, 7, 0, 10, 2, 0, 9, 10, -1, -1, -1, -1},
        {2, 1, 10, 0, 7, 4, 0, 3, 7, -1, -1, -1, -1},
        {10, 2, 1, 8, 7, 4, -1, -1, -1, -1, -1, -1, -1},
        {9, 1, 4, 4, 1, 7, 1, 3, 7, -1, -1, -1, -1},
        {1, 0, 9, 8, 7, 4, -1, -1, -1, -1, -1, -1, -1},
        {3, 4, 0, 3, 7, 4, -1, -1, -1, -1, -1, -1, -1},
        {8, 7, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {8, 9, 10, 8, 10, 11, -1, -1, -1, -1, -1, -1, -1},
        {0, 9, 3, 3, 9, 11, 9, 10, 11, -1, -1, -1, -1},
        {1, 10, 0, 0, 10, 8, 10, 11, 8, -1, -1, -1, -1},
        {10, 3, 1, 10, 11, 3, -1, -1, -1, -1, -1, -1, -1},
        {2, 11, 1, 1, 11, 9, 11, 8, 9, -1, -1, -1, -1},
        {11, 3, 2, 0, 9, 1, -1, -1, -1, -1, -1, -1, -1},
        {11, 0, 2, 11, 8, 0, -1, -1, -1, -1, -1, -1, -1},
        {11, 3, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {3, 8, 2, 2, 8, 10, 8, 9, 10, -1, -1, -1, -1},
        {9, 2, 0, 9, 10, 2, -1, -1, -1, -1, -1, -1, -1},
        {8, 0, 3, 1, 10, 2, -1, -1, -1, -1, -1, -1, -1},
        {10, 2, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {8, 1, 3, 8, 9, 1, -1, -1, -1, -1, -1, -1, -1},
        {9, 1, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {8, 0, 3, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}
    };

    // which edge contribute to the tri table and which case the map to.
    static uint16_t edgeTable[256] = {
        0x0, 0x109, 0x203, 0x30a, 0x406, 0x50f, 0x605, 0x70c,
        0x80c, 0x905, 0xa0f, 0xb06, 0xc0a, 0xd03, 0xe09, 0xf00,
        0x190, 0x99, 0x393, 0x29a, 0x596, 0x49f, 0x795, 0x69c,
        0x99c, 0x895, 0xb9f, 0xa96, 0xd9a, 0xc93, 0xf99, 0xe90,
        0x230, 0x339, 0x33, 0x13a, 0x636, 0x73f, 0x435, 0x53c,
        0xa3c, 0xb35, 0x83f, 0x936, 0xe3a, 0xf33, 0xc39, 0xd30,
        0x3a0, 0x2a9, 0x1a3, 0xaa, 0x7a6, 0x6af, 0x5a5, 0x4ac,
        0xbac, 0xaa5, 0x9af, 0x8a6, 0xfaa, 0xea3, 0xda9, 0xca0,
        0x460, 0x569, 0x663, 0x76a, 0x66, 0x16f, 0x265, 0x36c,
        0xc6c, 0xd65, 0xe6f, 0xf66, 0x86a, 0x963, 0xa69, 0xb60,
        0x5f0, 0x4f9, 0x7f3, 0x6fa, 0x1f6, 0xff, 0x3f5, 0x2fc,
        0xdfc, 0xcf5, 0xfff, 0xef6, 0x9fa, 0x8f3, 0xbf9, 0xaf0,
        0x650, 0x759, 0x453, 0x55a, 0x256, 0x35f, 0x55, 0x15c,
        0xe5c, 0xf55, 0xc5f, 0xd56, 0xa5a, 0xb53, 0x859, 0x950,
        0x7c0, 0x6c9, 0x5c3, 0x4ca, 0x3c6, 0x2cf, 0x1c5, 0xcc,
        0xfcc, 0xec5, 0xdcf, 0xcc6, 0xbca, 0xac3, 0x9c9, 0x8c0,
        0x8c0, 0x9c9, 0xac3, 0xbca, 0xcc6, 0xdcf, 0xec5, 0xfcc,
        0xcc, 0x1c5, 0x2cf, 0x3c6, 0x4ca, 0x5c3, 0x6c9, 0x7c0,
        0x950, 0x859, 0xb53, 0xa5a, 0xd56, 0xc5f, 0xf55, 0xe5c,
        0x15c, 0x55, 0x35f, 0x256, 0x55a, 0x453, 0x759, 0x650,
        0xaf0, 0xbf9, 0x8f3, 0x9fa, 0xef6, 0xfff, 0xcf5, 0xdfc,
        0x2fc, 0x3f5, 0xff, 0x1f6, 0x6fa, 0x7f3, 0x4f9, 0x5f0,
        0xb60, 0xa69, 0x963, 0x86a, 0xf66, 0xe6f, 0xd65, 0xc6c,
        0x36c, 0x265, 0x16f, 0x66, 0x76a, 0x663, 0x569, 0x460,
        0xca0, 0xda9, 0xea3, 0xfaa, 0x8a6, 0x9af, 0xaa5, 0xbac,
        0x4ac, 0x5a5, 0x6af, 0x7a6, 0xaa, 0x1a3, 0x2a9, 0x3a0,
        0xd30, 0xc39, 0xf33, 0xe3a, 0x936, 0x83f, 0xb35, 0xa3c,
        0x53c, 0x435, 0x73f, 0x636, 0x13a, 0x33, 0x339, 0x230,
        0xe90, 0xf99, 0xc93, 0xd9a, 0xa96, 0xb9f, 0x895, 0x99c,
        0x69c, 0x795, 0x49f, 0x596, 0x29a, 0x393, 0x99, 0x190,
        0xf00, 0xe09, 0xd03, 0xc0a, 0xb06, 0xa0f, 0x905, 0x80c,
        0x70c, 0x605, 0x50f, 0x406, 0x30a, 0x203, 0x109, 0x0
    };

    // what are the corners of those edges
    // we go from left to right
    // or from south to north
    // or from bottom to up
    // we keep this rule consistent so we can interpolate without branching cases
    // since we always go from left to right and from down to up(increasing values)
    size_t edge_corners[12][2] = {
        //  0
        {0, 1},
        // 1
        {2, 1},
        // 2
        {3, 2},
        // 3
        {3, 0},

        //  4
        {4, 5},
        // 5
        {6, 5},
        // 6
        {7, 6},
        // 7
        {7, 4},

        //  8
        {0, 4},
        // 9
        {1, 5},
        // 10
        {2, 6},
        // 11
        {3, 7}
    };

    // each edge can be identified by its lower end
    // and the axis it moves along
    size_t edge_names[12][4]{
        {0, 1, 0, 0},
        {1, 0, 0, 1},
        {0, 0, 0, 0},
        {0, 0, 0, 1},

        {0, 1, 1, 0},
        {1, 0, 1, 1},
        {0, 0, 1, 0},
        {0, 0, 1, 1},

        {0, 1, 0, 2},
        {1, 1, 0, 2},
        {1, 0, 0, 2},
        {0, 0, 0, 2},
    };


    uint8_t case_index;
    float cell_samples[8];
    uint32_t vertex_list[12]{};

    const size_t cells_per_axis = samples_per_axis - 1;
    const size_t total_cells = cells_per_axis * cells_per_axis * cells_per_axis;
    const size_t triangles_per_cell = 4;
    const size_t vertices_per_cell = triangles_per_cell * 3;
    const size_t total_vertices_worst_case = total_cells * vertices_per_cell;


    //we have N samples per axis
    // therefore N-1 line segments
    // for each triangulation(aka picking a vertice) we may pick a point among those line segments
    // therefore each line segment corresponds to a vertice
    // so the worst case scenario for an axis , assuming we froze the other 2 coords
    // would be (N-1), (aka each line segment provided a vertice
    // to cover the entire space it's NxN(total combos of the other two axis integer values)
    // therefore (N-1)*N^2
    // we have 3 axis
    // so 3*(N-1)*N^2 unique vertices
    const size_t vertex_buffer_count = 3 * (samples_per_axis - 1) * samples_per_axis * samples_per_axis;
    Vector3D *vertex_buffer = (Vector3D *) malloc(vertex_buffer_count * sizeof(Vector3D));
    uint32_t vertex_count = 0;

    // finally the cache. each sample maps to an edge
    // that edge can map to 3 distinct indices
    // therefore the cache size is 3*(samples_per_axis^3)
    const size_t cache_size = 3 * (samples_per_axis * samples_per_axis * samples_per_axis);
    const uint32_t NOT_SET = 0xFFFFFFFF;
    uint32_t *cache = (uint32_t *) malloc(cache_size * sizeof(uint32_t));
    // set all memory bytes to FF
    memset(cache, 0xFF, cache_size * sizeof(uint32_t));

    // each cell can at worst contribute 12 vertices
    // therefore the index buffer count equals cell_no*12 in the worst case scenario
    uint32_t indices_used_count = 0;
    uint32_t *used_indices = (uint32_t *) malloc(total_vertices_worst_case * sizeof(uint32_t));


    // our iteration visits all the lower lefts of each cell.
    // out of those we produce our indices
    for (size_t z = 0; z < cells_per_axis; ++z) {
        const size_t current_z_offset = z * samples_per_axis * samples_per_axis;
        for (size_t y = 0; y < cells_per_axis; ++y) {
            const size_t current_y_offset = y * samples_per_axis;
            for (size_t x = 0; x < cells_per_axis; ++x) {
                //lower left for our grid. per convention this is v3
                const size_t v3 = current_z_offset + current_y_offset + x;
                // move a column to the right of v3 to get to v2
                const size_t v2 = v3 + 1;

                // move up a row from v3 to get to v0
                const size_t v0 = v3 + samples_per_axis;
                // move a column to the right of v0 to get to v1
                const size_t v1 = v0 + 1;

                // move up a plane from v3 to get v7
                const size_t v7 = v3 + samples_per_axis * samples_per_axis;
                // move a column to the right of v7 to get to v6
                const size_t v6 = v7 + 1;

                // move up a row from v7 to get to v4
                const size_t v4 = v7 + samples_per_axis;
                // move a column to the right of v5 to get to v4
                const size_t v5 = v4 + 1;

                cell_samples[0] = samples[v0];
                cell_samples[1] = samples[v1];
                cell_samples[2] = samples[v2];
                cell_samples[3] = samples[v3];
                cell_samples[4] = samples[v4];
                cell_samples[5] = samples[v5];
                cell_samples[6] = samples[v6];
                cell_samples[7] = samples[v7];


                case_index = 0;

                for (size_t i = 0; i < 8; i++) {
                    bool inside_the_surface = cell_samples[i] < 0;
                    case_index |= inside_the_surface << i;
                }

                const uint16_t edges_to_check = edgeTable[case_index];
                if (!edges_to_check) {
                    continue;
                }
                // we need the world space coords

                const float x_step = x * step_per_axis;
                const float y_step = y * step_per_axis;
                const float z_step = z * step_per_axis;

                const Vector3D cell_bottom_left_world_space = grid_bottom_left_world_space + Vector3D{
                                                                  x_step, y_step, z_step
                                                              };

                const Vector3D v0_bottom_left_corner_north = cell_bottom_left_world_space + Vector3D{
                                                                 0, step_per_axis, 0
                                                             };
                const Vector3D v1_bottom_right_corner_north = cell_bottom_left_world_space + Vector3D{
                                                                  step_per_axis, step_per_axis, 0
                                                              };
                const Vector3D v2_bottom_right_corner_south = cell_bottom_left_world_space + Vector3D{
                                                                  step_per_axis, 0, 0
                                                              };
                const Vector3D v3_bottom_left_corner_south = cell_bottom_left_world_space;

                const Vector3D v4_upper_left_corner_north =
                        v0_bottom_left_corner_north + Vector3D{0, 0, step_per_axis};
                const Vector3D v5_upper_right_corner_north = v1_bottom_right_corner_north + Vector3D{
                                                                 0, 0, step_per_axis
                                                             };
                const Vector3D v6_upper_right_corner_south = v2_bottom_right_corner_south + Vector3D{
                                                                 0, 0, step_per_axis
                                                             };
                const Vector3D v7_upper_left_corner_south = v3_bottom_left_corner_south + Vector3D{
                                                                0, 0, step_per_axis
                                                            };

                // those precious cell corners are used by the edges
                Vector3D cell_corners[8]
                {
                    v0_bottom_left_corner_north,
                    v1_bottom_right_corner_north,
                    v2_bottom_right_corner_south,
                    v3_bottom_left_corner_south,
                    v4_upper_left_corner_north,
                    v5_upper_right_corner_north,
                    v6_upper_right_corner_south,
                    v7_upper_left_corner_south
                };


                for (size_t edge_index = 0; edge_index < 12; ++edge_index) {
                    const uint16_t contributing_edge = edges_to_check & (1u << edge_index);
                    if (contributing_edge == 0) {
                        continue;
                    }

                    const size_t *corners = edge_corners[edge_index];

                    size_t corner_1 = corners[0];
                    size_t corner_2 = corners[1];

                    size_t *t = edge_names[edge_index];

                    const size_t x0 = t[0];
                    const size_t y0 = t[1];
                    const size_t z0 = t[2];
                    const size_t w0 = t[3];

                    const size_t x_point = x + x0;
                    const size_t y_point = y + y0;
                    const size_t z_point = z + z0;

                    const size_t point_index = z_point * samples_per_axis * samples_per_axis + y_point *
                                               samples_per_axis + x_point;
                    const size_t cache_index = point_index * 3 + w0;

                    uint32_t index_value  = cache[cache_index];
                    if (index_value == NOT_SET) {
                        const float start_d = cell_samples[corner_1];
                        const float end_d = cell_samples[corner_2];
                        const float interpol_factor_0 = start_d / (start_d - end_d);


                        const Vector3D start = cell_corners[corner_1];
                        const Vector3D end = cell_corners[corner_2];

                        const Vector3D vertex = start * (1 - interpol_factor_0)
                                                + end * interpol_factor_0;


                        index_value = vertex_count;
                        vertex_buffer[vertex_count++] = vertex;
                        cache[cache_index] = index_value;
                    }

                    vertex_list[edge_index] = index_value;
                }

                // we have built up our vertex list
                // time to now use it
                const int8_t *slice = triTable[case_index];
                for (size_t t = 0; slice[t] != -1; t += 3) {
                    used_indices[indices_used_count++] = vertex_list[slice[t]];
                    used_indices[indices_used_count++] = vertex_list[slice[t + 1]];
                    used_indices[indices_used_count++] = vertex_list[slice[t + 2]];
                }
            }
        }
    }

    sample_contours_3D_result result{};
    result.indice_count=indices_used_count;
    result.indices=used_indices;
    result.vertices = vertex_buffer;
    result.vertice_count = vertex_count;


    return result;
}


float union_sdf(float d1, float d2) {
    return math_ops::min_f(d1, d2);
}

float subtraction_sdf(float d1, float d2) {
    return math_ops::max_f(d1, -d2);
}


float smin(float a, float b, float k) {
    float h = math_ops::max_f(k - fabsf(a - b), 0.0f) / k;
    return math_ops::min_f(a, b) - h * h * k * (1.0f / 4.0f);
}

float smax(float a, float b, float k) {
    return -smin(-a, -b, k);
}

float union_sdf_smooth(float d1, float d2, float k) {
    return smin(d1, d2, k);
}

float subtraction_sdf_smooth(float d1, float d2, float k) {
    return smax(d1, -d2, k);
}

sample_SDF_grid_result sample_grid_with_spheres(
    const Sphere *spheres,
    const size_t sphere_count,
    const Vector3D &grid_bottom_left,
    const size_t samples_per_axis,
    const float step_per_axis
) {
    sample_SDF_grid_result result{};
    result.sample_count = samples_per_axis * samples_per_axis * samples_per_axis;
    result.samples = (float *) malloc(sizeof(float) * result.sample_count);

    for (size_t z = 0; z < samples_per_axis; ++z) {
        for (size_t y = 0; y < samples_per_axis; y++) {
            for (size_t x = 0; x < samples_per_axis; ++x) {
                size_t index =
                        z * samples_per_axis * samples_per_axis +
                        y * samples_per_axis +
                        x;


                Vector3D world_pos = grid_bottom_left + Vector3D{
                    x * step_per_axis,
                    y * step_per_axis,
                    z * step_per_axis
                };
                //points[index] = world_pos;

                float united_dfs = FLT_MAX;

                for (size_t i = 0; i < sphere_count; ++i) {
                    const Sphere& cur_sphere=spheres[i];
                    const Vector3D &sphere_center = cur_sphere.center;
                    const float iteration_dfs = sample_sphere_density(
                        world_pos,
                        sphere_center,
                        cur_sphere.radius
                    );
                    united_dfs = smin(united_dfs, iteration_dfs, 0.1);
                }
                result.samples[index] = united_dfs;
            }
        }
    }

    return result;
}


sample_SDF_grid_result sample_grid_with_perlin(
    const Perlin_pars &pars,
    const Vector3D &grid_bottom_left,
    const size_t samples_per_axis,
    const float step_per_axis,
    const float terrain_amplitude,
    const float ground_height
) {
    sample_SDF_grid_result result;
    result.sample_count = samples_per_axis * samples_per_axis * samples_per_axis;
    result.samples = (float *) malloc(sizeof(float) * result.sample_count);


    for (size_t z = 0; z < samples_per_axis; ++z) {
        for (size_t y = 0; y < samples_per_axis; y++) {
            for (size_t x = 0; x < samples_per_axis; ++x) {
                size_t index =
                        z * samples_per_axis * samples_per_axis +
                        y * samples_per_axis +
                        x;


                Vector3D world_pos = grid_bottom_left + Vector3D{
                    x * step_per_axis,
                    y * step_per_axis,
                    z * step_per_axis
                };
                //points[index] = world_pos;

                float noise_result = terrain_amplitude * noise_3D_perlin_FBM(
                                         pars, world_pos.x, world_pos.y, world_pos.z);

                float sample_value = (world_pos.z - ground_height) * 0.3 + noise_result;
                result.samples[index] = sample_value;
            }
        }
    }

    return result;
}


//-------------
//DEMO VALUES
//-------------
constexpr size_t scale = 4;
constexpr size_t samples_per_axis_3D = 16 * scale;
constexpr float step_3D = 0.25f / (scale * 1.0f);
constexpr float sphere_radius = 5;
constexpr size_t cells_per_axis_3D = samples_per_axis_3D - 1;
constexpr float centering_factor = -static_cast<float>(cells_per_axis_3D) / 2.0f;
//place our grid
constexpr Vector3D grid_centered_3D_bottom_left = Vector3D{
    .x = step_3D * centering_factor,
    .y = step_3D * centering_factor,
    .z = step_3D * centering_factor
};
constexpr size_t total_sampling_points = samples_per_axis_3D * samples_per_axis_3D * samples_per_axis_3D;

constexpr size_t samples_per_axis_2D = 128;
constexpr float step_2D = 0.25f;
constexpr size_t cells_per_axis_2D = samples_per_axis_2D - 1;
constexpr float circle_radius = 1;
constexpr float offset_to_center_2D = -static_cast<float>(cells_per_axis_2D) / 2.0f;
constexpr float far_plane_2d = 30;
constexpr Vector3D grid_origin_2D = Vector3D{
    .x = step_2D * offset_to_center_2D, .y = far_plane_2d, .z = step_2D * offset_to_center_2D
};
constexpr size_t total_sampling_points_2D = samples_per_axis_2D * samples_per_axis_2D;
constexpr size_t cell_count_per_axis = samples_per_axis_2D - 1;


static Vector3D *DEMO2D_Calculate_Grid_2D_Outline(size_t &grid_point_count) {
    Vector3D *grid_points = (Vector3D *) malloc(samples_per_axis_2D * 4 * sizeof(Vector3D));
    grid_point_count = 0;

    const float x_start = grid_origin_2D.x;
    const float x_end = x_start + step_2D * cells_per_axis_2D;

    const float z_start = grid_origin_2D.z;
    const float z_end = grid_origin_2D.z + step_2D * cells_per_axis_2D;

    const float depth = far_plane_2d + 0.02;

    for (size_t i = 0; i < samples_per_axis_2D; ++i) {
        const float z_vertical = grid_origin_2D.z + step_2D * i;
        Vector3D line_along_x_v1{x_start, depth, z_vertical};
        Vector3D line_along_x_v2{x_end, depth, z_vertical};

        grid_points[grid_point_count++] = line_along_x_v1;
        grid_points[grid_point_count++] = line_along_x_v2;

        //const float height
        const float x_horizontal = grid_origin_2D.x + step_2D * i;
        Vector3D line_along_z_v1 = {x_horizontal, depth, z_start};
        Vector3D line_along_z_v2 = {x_horizontal, depth, z_end};

        grid_points[grid_point_count++] = line_along_z_v1;
        grid_points[grid_point_count++] = line_along_z_v2;
    }
    return grid_points;
}


static Vector3D *DEMO3D_Calculate_Grid_3D_Outline(size_t &grid_point_count) {
    const int points_per_line = 2;
    const int lines_per_index_pair = 3;
    const int points_per_index_pair_3D = points_per_line * lines_per_index_pair;
    const int grid_line_point_count_3D = points_per_index_pair_3D * samples_per_axis_3D * samples_per_axis_3D;


    Vector3D *grid_points = (Vector3D *) malloc(grid_line_point_count_3D * sizeof(Vector3D));
    grid_point_count = 0;

    const Vector3D grid_bottom_left = grid_centered_3D_bottom_left;
    const float step = step_3D;
    const size_t samples = samples_per_axis_3D;

    const float x_start = grid_bottom_left.x;
    const float x_end = x_start + step * cells_per_axis_3D;

    const float z_start = grid_bottom_left.z;
    const float z_end = z_start + step * cells_per_axis_3D;

    const float y_start = grid_bottom_left.y;
    const float y_end = y_start + step * cells_per_axis_3D;

    //const float depth = far_plane_2d + 0.02;

    // to properly fill the 3 lines we need to calc 2 const values for the axis that dont change
    // and 1 for the one that does
    for (size_t i = 0; i < samples; ++i) {
        const float current_z_i = z_start + step * i;
        const float current_x_i = x_start + step * i;
        for (size_t j = 0; j < samples; ++j) {
            const float current_y_j = y_start + step * j;
            Vector3D line_along_x_v1{x_start, current_y_j, current_z_i};
            Vector3D line_along_x_v2{x_end, current_y_j, current_z_i};

            grid_points[grid_point_count++] = line_along_x_v1;
            grid_points[grid_point_count++] = line_along_x_v2;

            Vector3D line_along_z_v1 = {current_x_i, current_y_j, z_start};
            Vector3D line_along_z_v2 = {current_x_i, current_y_j, z_end};

            grid_points[grid_point_count++] = line_along_z_v1;
            grid_points[grid_point_count++] = line_along_z_v2;

            const float current_z_j = z_start + step * j;
            Vector3D line_along_y_v1{current_x_i, y_start, current_z_j};
            Vector3D line_along_y_v2{current_x_i, y_end, current_z_j};

            grid_points[grid_point_count++] = line_along_y_v1;
            grid_points[grid_point_count++] = line_along_y_v2;
        }
    }
    return grid_points;
}

sample_contours_3D_result DEMO_3D_Perlin_Contour_Space() {

    auto p = create_perlin_FBM(0, 0.23, 4, 0.5);

    sample_SDF_grid_result s = sample_grid_with_perlin(p,
                                    grid_centered_3D_bottom_left,
                                    samples_per_axis_3D,

                                    step_3D,
                                    3,
                                    0
    );

    size_t grid_point_count;
    Vector3D *grid_points = DEMO3D_Calculate_Grid_3D_Outline(grid_point_count);

    sample_contours_3D_result s_3d = sample_contours_3D(s.samples, samples_per_axis_3D, step_3D, grid_centered_3D_bottom_left);
    return  s_3d;
}
