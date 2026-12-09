#ifndef MATH_OPS_H
#define MATH_OPS_H

//
// Created by PETROS on 29/10/2024.
//

#include <stdint.h>
#include <math.h>

namespace math_ops {
    // TODO revisit this function
    // source : https://randomascii.wordpress.com/2012/09/09/game-developer-magazine-floating-point/
    inline bool is_equal(const float a, const float b, const float EPSILON = 0.000001f) {
        return fabs((double) a - (double) b) <= EPSILON;
    }

    // TODO revisit this function
    // source : https://randomascii.wordpress.com/2012/09/09/game-developer-magazine-floating-point/
    inline bool is_equal(const double a, const double b, const double EPSILON = 0.000001) {
        return fabs(a - b) <= EPSILON;
    }

    inline float lerp(const float start, const float end, const float factor) {
        return start + factor * (end - start);
    }

    inline double lerp(const double start, const double end,const double factor) {
        return start + factor * (end - start);
    }

    inline double clamp(const double value, const double lower, const double upper) {
        return fmin(upper, fmax(lower, value));
    }

    inline uint8_t max(const uint8_t a, const uint8_t b) {
        return a > b ? a : b;
    }

    inline float max(const float a, const float b) {
        return  a > b ? a : b;
    }

    inline float min(const float a, const float b) {
        return a < b ? a : b;
    }

    inline float ceil(const float a) {    
        return ceilf(a);
    }

    inline int ceil_to_int(const float a) {
        return static_cast<int>(ceil(a));
    }

    inline float floor(const float a) {
        return floorf(a);
    }

    inline int floor_to_int(const float a) {
        return static_cast<int>(floorf(a));
    }
    
    inline float floord(const double a) {
        return floor(a);
    }

    inline int floord_to_int(const double a) {
        return static_cast<int>(floord(a));
    }

    inline float round(const float a) {
        const float a_c=ceil(a);
        const float a_f=floor(a);
        const float dif= a-a_f;
        const float mod= dif>=0.5;
        return mod*a_c+(1-mod)*a_f;
    }

    inline int round_to_int(const float a) {
        const float a_c=ceil(a);
        const float a_f=floor(a);
        const float dif= a-a_f;
        const float mod= dif>=0.5;
        return (int)(mod*a_c+(1-mod)*a_f);
    }

}


#endif //MATH_OPS_H
