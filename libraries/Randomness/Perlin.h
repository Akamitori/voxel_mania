#ifndef PERLIN_H
#define PERLIN_H

#include <cstdint>
#include "randomness_export.h"

constexpr int PERMUTATION_SIZE = 256;
constexpr int PERMUTATION_TOTAL=512;
constexpr int MOD_MASK=PERMUTATION_SIZE-1;
struct Perlin_pars {
    float frequency{1};
    int octaves{0};
    float persistence{0.5};
    uint64_t seed{0};
    uint8_t permutations[PERMUTATION_TOTAL];
};


RANDOMNESS_EXPORT Perlin_pars create_perlin(unsigned int seed, float frequency);
RANDOMNESS_EXPORT Perlin_pars create_perlin_FBM(unsigned int seed, float frequency, int octaves, float persistence);

RANDOMNESS_EXPORT float noise_1D_perlin(const Perlin_pars& p,float x);
RANDOMNESS_EXPORT float noise_2D_perlin(const Perlin_pars& p,float x,float y);
RANDOMNESS_EXPORT float noise_3D_perlin(const Perlin_pars& p,float x,float y,float z);

RANDOMNESS_EXPORT float noise_1D_perlin_FBM(const Perlin_pars& p,float x);
RANDOMNESS_EXPORT float noise_2D_perlin_FBM(const Perlin_pars& p,float x,float y);
RANDOMNESS_EXPORT float noise_3D_perlin_FBM(const Perlin_pars& p,float x,float y,float z);


#ifndef NDEBUG
RANDOMNESS_EXPORT void CreatePerlinNoiseImage(const Perlin_pars &p, const char *filename, int width, int height);
#endif


#endif //PERLIN_H
