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
    inline bool is_equal_f(const float a, const float b, const float epsilon = 0.000001f) {
        return fabsf(a - b) <= epsilon;
    }

    // TODO revisit this function
    // source : https://randomascii.wordpress.com/2012/09/09/game-developer-magazine-floating-point/
    inline bool is_equal_d(const double a, const double b, const double epsilon = 0.000001) {
        return fabs(a - b) <= epsilon;
    }

    inline float lerp_f(const float start, const float end, const float factor) {
        return start + factor * (end - start);
    }

    inline double lerp_d(const double start, const double end,const double factor) {
        return start + factor * (end - start);
    }

    
    inline int max_int(const int a, const int b) {
        return a > b ? a : b;
    }
    
    inline int min_int(const int a, const int b) {
        return a < b ? a : b;
    }


    inline uint8_t max_u8(const uint8_t a, const uint8_t b) {
        return a > b ? a : b;
    }
    
    inline uint8_t min_u8(const uint8_t a, const uint8_t b) {
        return a < b ? a : b;
    }

    inline float max_f(const float a, const float b) {
        return  a > b ? a : b;
    }

    inline float min_f(const float a, const float b) {
        return a < b ? a : b;
    }
    
    inline double max_d(const double a, const double b) {
        return  a > b ? a : b;
    }

    inline double min_d(const double a, const double b) {
        return a < b ? a : b;
    }

    inline float ceil_f(const float a) {    
        return ceilf(a);
    }

    inline int ceil_f_to_int(const float a) {
        return static_cast<int>(ceil_f(a));
    }

    inline float floor_f(const float a) {
        return floorf(a);
    }

    inline int floor_f_to_int(const float a) {
        return static_cast<int>(floorf(a));
    }
    
    inline double floor_d(const double a) {
        return floor(a);
    }

    inline int floor_d_to_int(const double a) {
        return static_cast<int>(floor(a));
    }

    // rounds to nearest; a fractional part >= 0.5 rounds up (toward +infinity)
    // e.g. 2.5 -> 3, -2.5 -> -2, -2.6 -> -3
    inline float round_f(const float a) {
        const float a_c=ceil_f(a);
        const float a_f=floor_f(a);
        const float dif= a-a_f;
        const float mod= dif>=0.5;
        return mod*a_c+(1-mod)*a_f;
    }

    inline int round_f_to_int(const float a) {
        return (int)round_f(a);
    }
    
    inline double clamp_d(const double value, const double lower, const double upper) {
        return min_d(upper, max_d(lower, value));
    }
    
    inline float clamp_f(const float value, const float lower, const float upper) {
        return min_f(upper, max_f(lower, value));
    }
    

}


#endif //MATH_OPS_H
