#ifndef RANDOMNUMBERGENERATION_H
#define RANDOMNUMBERGENERATION_H

#include <random>
#include "randomness_export.h"

class RandomNumberGeneration;

// Declared (with their export linkage) before the class, so the friend declarations below
// refer to these same functions instead of introducing non-exported ones (MSVC C2375).
RANDOMNESS_EXPORT RandomNumberGeneration CreateRandomEngine(unsigned int seed);

RANDOMNESS_EXPORT int RandomIntInclusive(RandomNumberGeneration &randomEngine, int min, int max);

RANDOMNESS_EXPORT float RandomFloatExclusive(RandomNumberGeneration &randomEngine, float min, float max);

RANDOMNESS_EXPORT double RandomDoubleExclusive(RandomNumberGeneration &randomEngine, double min, double max);

// Not exported: it has no member functions, only state touched through the free functions above.
class RandomNumberGeneration {
    unsigned int seed{0};
    std::mt19937 engine{0};

    explicit RandomNumberGeneration(const unsigned int seed) : seed(seed), engine(seed) {
    }

    int min_i{};
    int max_i{};
    std::uniform_int_distribution<> d_int;

    float min_f{};
    float max_f{};
    std::uniform_real_distribution<float> d_f;

    double min_d{};
    double max_d{};
    std::uniform_real_distribution<> d_d;

    friend RandomNumberGeneration CreateRandomEngine(unsigned int seed);

    friend int RandomIntInclusive(RandomNumberGeneration &randomEngine, int min, int max);

    friend float RandomFloatExclusive(RandomNumberGeneration &randomEngine, float min, float max);

    friend double RandomDoubleExclusive(RandomNumberGeneration &randomEngine, double min, double max);
};

#endif //RANDOMNUMBERGENERATION_H
