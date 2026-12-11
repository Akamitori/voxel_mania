#include "math_ops.h"
#include "Perlin.h"

#include <cassert>
#include <cstring>

#include "RandomNumberGeneration.h"
#include "Vector2D.h"
#include "Vector3D.h"


static const uint8_t permutations_default[PERMUTATION_SIZE] = {
    151, 160, 137, 91, 90, 15, // Hash lookup table as defined by Ken Perlin.  This is a randomly
    131, 13, 201, 95, 96, 53, 194, 233, 7, 225, 140, 36, 103, 30, 69, 142, 8, 99, 37, 240, 21, 10, 23,
    // arranged array of all numbers from 0-255 inclusive.
    190, 6, 148, 247, 120, 234, 75, 0, 26, 197, 62, 94, 252, 219, 203, 117, 35, 11, 32, 57, 177, 33,
    88, 237, 149, 56, 87, 174, 20, 125, 136, 171, 168, 68, 175, 74, 165, 71, 134, 139, 48, 27, 166,
    77, 146, 158, 231, 83, 111, 229, 122, 60, 211, 133, 230, 220, 105, 92, 41, 55, 46, 245, 40, 244,
    102, 143, 54, 65, 25, 63, 161, 1, 216, 80, 73, 209, 76, 132, 187, 208, 89, 18, 169, 200, 196,
    135, 130, 116, 188, 159, 86, 164, 100, 109, 198, 173, 186, 3, 64, 52, 217, 226, 250, 124, 123,
    5, 202, 38, 147, 118, 126, 255, 82, 85, 212, 207, 206, 59, 227, 47, 16, 58, 17, 182, 189, 28, 42,
    223, 183, 170, 213, 119, 248, 152, 2, 44, 154, 163, 70, 221, 153, 101, 155, 167, 43, 172, 9,
    129, 22, 39, 253, 19, 98, 108, 110, 79, 113, 224, 232, 178, 185, 112, 104, 218, 246, 97, 228,
    251, 34, 242, 193, 238, 210, 144, 12, 191, 179, 162, 241, 81, 51, 145, 235, 249, 14, 239, 107,
    49, 192, 214, 31, 181, 199, 106, 157, 184, 84, 204, 176, 115, 121, 50, 45, 127, 4, 150, 254,
    138, 236, 205, 93, 222, 114, 67, 29, 24, 72, 243, 141, 128, 195, 78, 66, 215, 61, 156, 180,
};

constexpr int gradient_vectors_1D[2] = {+1, -1};
constexpr float gradient_45_degree = 0.70710678f;
constexpr Vector2D gradient_vectors_2D[8] = {
    Vector2D{1.0f, 0.0f}, // Right
    Vector2D{0.0f, 1.0f}, // Up
    Vector2D{-1.0f, 0.0f}, // Left
    Vector2D{0.0f, -1.0f}, // Down
    Vector2D{gradient_45_degree, gradient_45_degree}, // Diagonal: Top-right (√2/2, √2/2)
    Vector2D{-gradient_45_degree, gradient_45_degree}, // Diagonal: Top-left (-√2/2, √2/2)
    Vector2D{-gradient_45_degree, -gradient_45_degree}, // Diagonal: Bottom-left (-√2/2, -√2/2)
    Vector2D{gradient_45_degree, -gradient_45_degree}, // Diagonal: Bottom-right (√2/2, -√2/2)
};

constexpr Vector3D gradient_vectors_3D[16] = {
    Vector3D{1, 1, 0},
    Vector3D{-1, 1, 0},
    Vector3D{1, -1, 0},
    Vector3D{-1, -1, 0},
    Vector3D{1, 0, 1},
    Vector3D{-1, 0, 1},
    Vector3D{1, 0, -1},
    Vector3D{-1, 0, -1},
    Vector3D{0, 1, 1},
    Vector3D{0, -1, 1},
    Vector3D{0, 1, -1},
    Vector3D{0, -1, -1},
    Vector3D{1, 1, 0},
    Vector3D{-1, 1, 0},
    Vector3D{0, -1, 1},
    Vector3D{0, -1, -1}
};

static float noise_1D_perlin_internal(const uint8_t (&permutations)[PERMUTATION_TOTAL], float frequency, float x);

static float noise_2D_perlin_internal(const uint8_t (&permutations)[PERMUTATION_TOTAL], float frequency, float x, float y);

static float noise_3D_perlin_internal(const uint8_t (&permutations)[PERMUTATION_TOTAL], float frequency, float x, float y, float z);

static void calculate_permutation_from_seed(Perlin_pars &perlinParams);

static double fade(double t);

static double fade(const double t) {
    return ((6 * t - 15) * t + 10) * t * t * t;
}


static void calculate_permutation_from_seed(Perlin_pars &perlinParams) {
    constexpr int permutation_half_size = PERMUTATION_SIZE;
    const bool load_default_permutation = perlinParams.seed == 0;
    if (load_default_permutation) {
        for (int i = 0; i < permutation_half_size; i++) {
            perlinParams.permutations[i] = permutations_default[i];
        }

        for (int i = 0; i < permutation_half_size; i++) {
            perlinParams.permutations[permutation_half_size + i] = perlinParams.permutations[i];
        }
    } else {
        // generate a random one and shuffle it
        for (int i = 0; i < permutation_half_size; i++) {
            perlinParams.permutations[i] = i;
        }
        RandomNumberGeneration rng = CreateRandomEngine(perlinParams.seed);
        constexpr int last_element_index = permutation_half_size - 1;
        for (int i = last_element_index; i > 0; i--) {
            const int random_i = RandomIntInclusive(rng, 0, i);
            const int temp = perlinParams.permutations[random_i];
            perlinParams.permutations[random_i] = perlinParams.permutations[i];
            perlinParams.permutations[i] = temp;
        }

        for (int i = 0; i < permutation_half_size; i++) {
            perlinParams.permutations[permutation_half_size + i] = perlinParams.permutations[i];
        }
    }
}

Perlin_pars create_perlin(const unsigned int seed, const float frequency) {
    Perlin_pars result;
    result.frequency = frequency;
    result.seed = seed;
    result.octaves = 1;
    result.persistence=0.5;
    calculate_permutation_from_seed(result);
    return result;
}

Perlin_pars create_perlin_FBM(const unsigned int seed, const float frequency, const int octaves, const float persistence) {
    Perlin_pars result = create_perlin(seed, frequency);
    result.octaves = octaves;
    result.persistence= persistence;
    return result;
}

float noise_1D_perlin_internal(const uint8_t (&permutations)[PERMUTATION_TOTAL], float frequency, float x) {
    x *= frequency;

    // get the int part of the x
    const int x_int_part = math_ops::floor_f_to_int(x);

    // map that to a line permutation
    const int X = x_int_part & MOD_MASK;

    // get the left permutation and the right permutation
    const int valueLeft = permutations[X];
    const int valueRight = permutations[X + 1];

    // see where the x is inside the line    
    const float xf = x - static_cast<float>(x_int_part);

    // calculate the dif 1D vectors
    const float right = xf - 1;
    const float left = xf;

    // calculate the 2 dot prodcuts to see the influence;
    const double dot_Right = right * gradient_vectors_1D[valueRight & 1];
    const double dot_left = left * gradient_vectors_1D[valueLeft & 1];

    // get the fade function that will be used as an interpolation factor
    const double u = fade(xf);

    return math_ops::lerp_d(dot_left, dot_Right, u);
}

float noise_2D_perlin_internal(const uint8_t (&permutations)[PERMUTATION_TOTAL], float frequency, float x, float y) {
    x *= frequency;
    y *= frequency;

    // get the int part floored
    const int xi = math_ops::floor_f_to_int(x);
    const int yi = math_ops::floor_f_to_int(y);

    // map that to cell
    const int X = xi & MOD_MASK;
    const int Y = yi & MOD_MASK;

    // hash each corner: scramble X, add Y, scramble again.
    // unique within a column; collisions across columns are scattered, not patterned.
    const int valueTopRight = permutations[permutations[X + 1] + Y + 1];
    const int valueTopLeft = permutations[permutations[X] + Y + 1];
    const int valueBottomRight = permutations[permutations[X + 1] + Y];
    const int valueBottomLeft = permutations[permutations[X] + Y];

    // see where the 2D point is inside the cell    
    const float xf = x - static_cast<float>(xi);
    const float yf = y - static_cast<float>(yi);

    //use that 2 points to calculate the 4 2d distance vectors
    const Vector2D topRight{xf - 1.0f, yf - 1.0f};
    const Vector2D topLeft{xf, yf - 1.0f};
    const Vector2D bottomRight{xf - 1.0f, yf};
    const Vector2D bottomLeft{xf, yf};

    // dot those distance vectors with the corresponding gradient vectors
    const float dotTopRight = dot(topRight, gradient_vectors_2D[valueTopRight & 7]);
    const float dotTopLeft = dot(topLeft, gradient_vectors_2D[valueTopLeft & 7]);
    const float dotBottomRight = dot(bottomRight, gradient_vectors_2D[valueBottomRight & 7]);
    const float dotBottomLeft = dot(bottomLeft, gradient_vectors_2D[valueBottomLeft & 7]);

    const float u = fade(xf);
    const float v = fade(yf);

    // lerp the values first across y then across x
    return math_ops::lerp_f(math_ops::lerp_f(dotBottomLeft, dotTopLeft, v),
                          math_ops::lerp_f(dotBottomRight, dotTopRight, v),
                          u
    );
}

float noise_3D_perlin_internal(const uint8_t (&permutations)[PERMUTATION_TOTAL], float frequency, float x, float y, float z) {
    x *= frequency;
    y *= frequency;
    z *= frequency;

    // get the int part floored
    const int xi = math_ops::floor_f_to_int(x);
    const int yi = math_ops::floor_f_to_int(y);
    const int zi = math_ops::floor_f_to_int(z);

    // map that to cell
    const int X = xi & MOD_MASK;
    const int Y = yi & MOD_MASK;
    const int Z = zi & MOD_MASK;


    const int bottom_face_valueTopRight = permutations[permutations[permutations[X + 1] + Y + 1] + Z];
    const int bottom_face_valueTopLeft = permutations[permutations[permutations[X] + Y + 1] + Z];
    const int bottom_face_valueBottomRight = permutations[permutations[permutations[X + 1] + Y] + Z];
    const int bottom_face_valueBottomLeft = permutations[permutations[permutations[X] + Y] + Z];
    const int top_face_valueTopRight = permutations[permutations[permutations[X + 1] + Y + 1] + Z + 1];
    const int top_face_valueTopLeft = permutations[permutations[permutations[X] + Y + 1] + Z + 1];
    const int top_face_valueBottomRight = permutations[permutations[permutations[X + 1] + Y] + Z + 1];
    const int top_face_valueBottomLeft = permutations[permutations[permutations[X] + Y] + Z + 1];
    // see where the 3D point is inside the cell    
    const float xf = x - static_cast<float>(xi);
    const float yf = y - static_cast<float>(yi);
    const float zf = z - static_cast<float>(zi);

    //use that 8 points to calculate the 8 3d distance vectors
    const Vector3D bottomface_topRight{xf - 1.0f, yf - 1.0f, zf};
    const Vector3D bottomface_topLeft{xf, yf - 1.0f, zf};
    const Vector3D bottomface_bottomRight{xf - 1.0f, yf, zf};
    const Vector3D bottomface_bottomLeft{xf, yf, zf};
    const Vector3D topface_topRight{xf - 1.0f, yf - 1.0f, zf - 1.0f};
    const Vector3D topface_topLeft{xf, yf - 1.0f, zf - 1.0f};
    const Vector3D topface_bottomRight{xf - 1.0f, yf, zf - 1.0f};
    const Vector3D topface_bottomLeft{xf, yf, zf - 1.0f};

    // dot those distance vectors with the corresponding gradient vectors
    const float bottomface_dotTopRight = dot(bottomface_topRight, gradient_vectors_3D[bottom_face_valueTopRight & 15]);
    const float bottomface_dotTopLeft = dot(bottomface_topLeft, gradient_vectors_3D[bottom_face_valueTopLeft & 15]);
    const float bottomface_dotBottomRight = dot(bottomface_bottomRight, gradient_vectors_3D[bottom_face_valueBottomRight & 15]);
    const float bottomface_dotBottomLeft = dot(bottomface_bottomLeft, gradient_vectors_3D[bottom_face_valueBottomLeft & 15]);

    const float topface_dotTopRight = dot(topface_topRight, gradient_vectors_3D[top_face_valueTopRight & 15]);
    const float topface_dotTopLeft = dot(topface_topLeft, gradient_vectors_3D[top_face_valueTopLeft & 15]);
    const float topface_dotBottomRight = dot(topface_bottomRight, gradient_vectors_3D[top_face_valueBottomRight & 15]);
    const float topface_dotBottomLeft = dot(topface_bottomLeft, gradient_vectors_3D[top_face_valueBottomLeft & 15]);

    const float u = fade(xf);
    const float v = fade(yf);
    const float w = fade(zf);

    // 
    const float lerp_z_1 = math_ops::lerp_f(bottomface_dotBottomLeft, topface_dotBottomLeft, w);
    const float lerp_z_2 = math_ops::lerp_f(bottomface_dotTopLeft, topface_dotTopLeft, w);
    const float lerp_z_3 = math_ops::lerp_f(bottomface_dotBottomRight, topface_dotBottomRight, w);
    const float lerp_z_4 = math_ops::lerp_f(bottomface_dotTopRight, topface_dotTopRight, w);


    const float lerp_y_1 = math_ops::lerp_f(lerp_z_1, lerp_z_2, v);
    const float lerp_y_2 = math_ops::lerp_f(lerp_z_3, lerp_z_4, v);

    const float final_lerp = math_ops::lerp_f(lerp_y_1, lerp_y_2, u);

    return final_lerp;
}


float noise_2D_perlin(const Perlin_pars &p, float x, float y) {
    return noise_2D_perlin_internal(p.permutations, p.frequency, x, y);
}

float noise_1D_perlin(const Perlin_pars &p, float x) {
    return noise_1D_perlin_internal(p.permutations, p.frequency, x);
}


float noise_3D_perlin(const Perlin_pars &p, float x, float y, float z) {
    return noise_3D_perlin_internal(p.permutations, p.frequency, x, y, z);
}

float noise_1D_perlin_FBM(const Perlin_pars &p, const float x) {
    float result = 0;
    float amplitude = 1.0;
    float total_amplitude =0;

    float frequency = p.frequency;

    assert(("Octaves should be higher than 0" && p.octaves>0));
    
    for (int octave = 0; octave < p.octaves; octave++) {
        const float offset = (octave+1) * 17.31f;   
        const float n = amplitude * noise_1D_perlin_internal(p.permutations, frequency, x+offset);
        result += n;
        total_amplitude += amplitude;


        amplitude *=p.persistence;
        frequency *= 2.0;
    }

    return result / total_amplitude;
}

float noise_2D_perlin_FBM(const Perlin_pars &p, const float x, const float y) {
    float result = 0;
    float amplitude = 1.0;
    float total_amplitude =0;

    float frequency = p.frequency;
    assert("Octaves should be higher than 0" && p.octaves>0);

    for (int octave = 0; octave < p.octaves; octave++) {
        const float offset = (octave+1) * 17.31f;   
        const float n = amplitude * noise_2D_perlin_internal(p.permutations, frequency, x+offset, y + offset);
        result += n;
        total_amplitude += amplitude;
        
        amplitude *= p.persistence;
        frequency *= 2.0;
    }

    return result / total_amplitude;
}

float noise_3D_perlin_FBM(const Perlin_pars &p, const float x, const float y, const float z) {
    float result = 0;
    float amplitude = 1.0;
    float total_amplitude =0;

    float frequency = p.frequency;
    assert("Octaves should be higher than 0" && p.octaves>0);

    for (int octave = 0; octave < p.octaves; octave++) {
        const float offset = (octave+1) * 17.31f;
        const float n = amplitude * noise_3D_perlin_internal(p.permutations, frequency, x + offset, y + offset, z + offset);
        result += n;
        total_amplitude += amplitude;

        amplitude *= p.persistence;
        frequency *= 2.0;
    }

    return result / total_amplitude;
}

#ifndef NDEBUG

static int Write_noise_to_file(FILE *fp, const double noise) {
    int intensity = static_cast<int>((noise + 1.0f) * 127.5f); // Map [-1, 1] to [0, 255]
    intensity = intensity < 0 ? 0 : intensity > 255 ? 255 : intensity;

    if (fprintf(fp, "%d %d %d ", intensity, intensity, intensity) < 0) {
        return 0;
    }


    return 1;
}

// Generate a grayscale image from Perlin noise and save it as a PPM file
void CreatePerlinNoiseImage(const Perlin_pars &p, const char *filename, const int width, const int height) {
    const char *ext1 = ".ppm";
    const char *ext2 = "_2.ppm";

    char file_name_1[1024];
    strcpy(file_name_1, filename);
    strcat(file_name_1, ext1);

    char file_name_2[1024];
    strcpy(file_name_2, filename);
    strcat(file_name_2, ext2);

    FILE *fp1 = fopen(file_name_1, "wb+");

    if (fp1 == nullptr) {
        fprintf(stderr, "Cannot create/truncate file: %s, %s", file_name_1, strerror(errno));
        return;
    }

    FILE *fp2 = fopen(file_name_2, "wb+");
    if (fp2 == nullptr) {
        fprintf(stderr, "Cannot create/truncate file: %s, %s", file_name_2, strerror(errno));
        goto CLOSE_FILE_1;
    }

    if (fprintf(fp1, "P3\n") < 0) {
        fprintf(stderr, "Error during writing at %s: %s", file_name_1, strerror(errno));
        goto CLOSE_FILE_2;
    }

    if (fprintf(fp1, "%d %d\n", width, height) < 0) {
        fprintf(stderr, "Error during writing at %s: %s", file_name_1, strerror(errno));
        goto CLOSE_FILE_2;
    }

    if (fprintf(fp1, "255\n") < 0) {
        fprintf(stderr, "Error during writing at %s: %s", file_name_1, strerror(errno));
        goto CLOSE_FILE_2;
    }

    if (fprintf(fp2, "P3\n") < 0) {
        fprintf(stderr, "Error during writing at %s: %s", file_name_1, strerror(errno));
        goto CLOSE_FILE_2;
    }

    if (fprintf(fp2, "%d %d\n", width, height) < 0) {
        fprintf(stderr, "Error during writing at %s: %s", file_name_1, strerror(errno));
        goto CLOSE_FILE_2;
    }

    if (fprintf(fp2, "255\n") < 0) {
        fprintf(stderr, "Error during writing at %s: %s", file_name_1, strerror(errno));
        goto CLOSE_FILE_2;
    }

    // Generate Perlin noise and write pixel values
    for (int j = 0; j < height; ++j) {
        for (int i = 0; i < width; ++i) {
            // Map noise value to RGB
            if (!Write_noise_to_file(fp1, noise_2D_perlin(p, i, j))) {
                fprintf(stderr, "Error during writing noise at %s: %s", file_name_1, strerror(errno));
                goto CLOSE_FILE_2;
            }

            if (!Write_noise_to_file(fp2, noise_2D_perlin_FBM(p, i, j))) {
                fprintf(stderr, "Error during writing noise at %s: %s", file_name_2, strerror(errno));
                goto CLOSE_FILE_2;
            }
        }

        if (fprintf(fp1, "\n") < 0) {
            fprintf(stderr, "Error during writing at %s: %s", file_name_1, strerror(errno));
            goto CLOSE_FILE_2;
        }

        if (fprintf(fp2, "\n") < 0) {
            fprintf(stderr, "Error during writing at %s: %s", file_name_2, strerror(errno));
            goto CLOSE_FILE_2;
        }
    }

CLOSE_FILE_2:
    if (fclose(fp2) == EOF) {
        fprintf(stderr, "Failed to close %s", file_name_2);
    }
CLOSE_FILE_1:
    if (fclose(fp1) == EOF) {
        fprintf(stderr, "Failed to close %s", file_name_1);
    }
}

#endif
