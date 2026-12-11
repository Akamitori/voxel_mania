#include <cmath>
#include "Transformations.h"

#include <cassert>

#include "math_ops.h"
#include "Matrix4D.h"
#include "Matrix3D.h"
#include "Vector3D.h"
#include "Plane.h"
#include "Quaternion.h"
#include "Trigonometry.h"

Matrix3D rotation_x_matrix3D(const float t) {
    float c = cos(t);
    float s = sin(t);

    return {
        1.f, 0.f, 0.f,
        0.f, c, -s,
        0.f, s, c
    };
}

Matrix4D rotation_x_matrix4D(const float t) {
    float c = cos(t);
    float s = sin(t);

    return {
        1.f, 0.f, 0.f, 0.f,
        0.f, c, -s, 0.f,
        0.f, s, c, 0.f,
        0.f, 0.f, 0.f, 1.f,
    };
}

Matrix3D rotation_y_matrix3D(const float t) {
    float c = cos(t);
    float s = sin(t);

    return {
        c, 0.f, s,
        0.f, 1.f, 0.f,
        -s, 0.f, c
    };
}

Matrix4D rotation_y_matrix4D(const float t) {
    float c = cos(t);
    float s = sin(t);
    return {
        c, 0.f, s, 0.f,
        0.f, 1.f, 0.f, 0.f,
        -s, 0.f, c, 0.f,
        0.f, 0.f, 0.f, 1.f
    };
}

Matrix3D rotation_z_matrix3D(const float t) {
    float c = cos(t);
    float s = sin(t);

    return {
        c, -s, 0.f,
        s, c, 0.f,
        0.f, 0.f, 1.f
    };
}

Matrix4D rotation_z_matrix4D(const float t) {
    float c = cos(t);
    float s = sin(t);

    return {
        c, -s, 0.f, 0.f,
        s, c, 0.f, 0.f,
        0.f, 0.f, 1.f, 0.f,
        0.f, 0.f, 0.f, 1.f
    };
}

Matrix3D scale_matrix3D(const Vector3D &v) {
    Matrix3D result{0};
    result[0].x = v.x;
    result[1].y = v.y;
    result[2].z = v.z;

    return result;
}

Matrix4D scale_matrix4D(const Vector3D &v) {
    Matrix4D result{0};
    result[0].x = v.x;
    result[1].y = v.y;
    result[2].z = v.z;
    result[3].w = 1;

    return result;
}


// equivalent to S*m, where S is the scaling matrix
Matrix3D scale_matrix3D_by_vector(const Matrix3D &m, const Vector3D &v) {
    Matrix3D result{};
    result[0] = m[0] * v.x;
    result[1] = m[1] * v.y;
    result[2] = m[2] * v.z;
    return result;
}

// equivalent to S*m, where S is the scaling matrix
Matrix4D scale_matrix4D_by_vector(const Matrix4D &m, const Vector3D &v) {
    Matrix4D result{};
    result[0] = m[0] * v.x;
    result[1] = m[1] * v.y;
    result[2] = m[2] * v.z;
    result[3] = m[3];
    return result;
}

Matrix4D translate(const Matrix4D &m, const Vector3D &v) {
    Matrix4D result{m};
    result[3] = m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3];
    return result;
}

Matrix4D translation_matrix4D(const Vector3D &v) {
    Matrix4D result{1};
    result[3] = Vector4D{v.x, v.y, v.z, 1};
    return result;
}

Vector3D transform_vector(const Matrix4D &m, const Vector3D &v) {
    const Vector4D column_vector_0 = m[0];
    const Vector4D column_vector_1 = m[1];
    const Vector4D column_vector2 = m[2];

    return Vector3D{
        column_vector_0.x * v.x + column_vector_1.x * v.y + column_vector2.x * v.z,
        column_vector_0.y * v.x + column_vector_1.y * v.y + column_vector2.y * v.z,
        column_vector_0.z * v.x + column_vector_1.z * v.y + column_vector2.z * v.z
    };
}

Vector3D transform_point(const Matrix4D &m, const Vector3D &p) {
    const Vector4D column_vector_0 = m[0];
    const Vector4D column_vector_1 = m[1];
    const Vector4D column_vector_2 = m[2];
    const Vector4D column_vector_3 = m[3];

    return Vector3D{
        column_vector_0.x * p.x + column_vector_1.x * p.y + column_vector_2.x * p.z + column_vector_3.x,
        column_vector_0.y * p.x + column_vector_1.y * p.y + column_vector_2.y * p.z + column_vector_3.y,
        column_vector_0.z * p.x + column_vector_1.z * p.y + column_vector_2.z * p.z + column_vector_3.z
    };
}

Plane transform_plane(const Matrix4D &H, const Plane &f) {
    return {
        f.normal.x * H[0].x + f.normal.y * H[0].y + f.normal.z * H[0].z,
        f.normal.x * H[1].x + f.normal.y * H[1].y + f.normal.z * H[1].z,
        f.normal.x * H[2].x + f.normal.y * H[2].y + f.normal.z * H[2].z,
        f.normal.x * H[3].x + f.normal.y * H[3].y + f.normal.z * H[3].z + f.w
    };
}

Matrix4D LookAtMatrix(const Vector3D observer_position, const Vector3D observer_forward, const Vector3D observer_up) {
    const Vector3D observer_target = observer_position + observer_forward;

    const Vector3D center = observer_target;
    const Vector3D eye = observer_position;

    const Vector3D f = normalize(center - eye); // Forward vector (in world space)
    const Vector3D s = normalize(cross(observer_up, f)); // Right
    const Vector3D u = cross(f, s);

    Matrix4D mat{
        {s.x, u.x, f.x, 0},
        {s.y, u.y, f.y, 0},
        {s.z, u.z, f.z, 0},
        {-dot(s, eye), -dot(u, eye), -dot(f, eye), 1}
    };
    return mat;
}


Matrix4D MakeOrthoProjection(const float left, const float right, const float top, const float bottom, const float near,
                             const float far) {
    assert(top < bottom && "top must be < bottom for Y+ down camera space");
    const float w_inv = 1.f / (right - left);
    const float h_inv = 1.f / (-bottom + top); //flip so we map small camera y to higher NDC ys
    const float d_inv = 1.f / (far - near);

    Matrix4D ortho_matrix(0);

    ortho_matrix[0].x = 2 * w_inv;

    ortho_matrix[1].y = 2.f * h_inv;
    ortho_matrix[2].z = d_inv;


    ortho_matrix[3].x = -(right + left) * w_inv;
    ortho_matrix[3].y = -(bottom + top) * h_inv;
    ortho_matrix[3].z = -near * d_inv;
    ortho_matrix[3].w = 1;

    return ortho_matrix;
}

Matrix4D PerspectiveProjectionMatrix(const float FOV, const float z_near, const float z_far, const float aspect) {
    Matrix4D perspectiveMatrix(0);

    const float g_tan_fov_2_invert = 1 / tan(DegreeToRadians(FOV) * 0.5f);

    const float z_diff = 1 / (z_near - z_far);
    perspectiveMatrix[0].x = g_tan_fov_2_invert / aspect;

    // flip y since it takes the place of z, and we want bigger values to equal higher instead of lower points
    perspectiveMatrix[1].y = -g_tan_fov_2_invert;

    // map from [0,1] with 1 being the closest for better precision
    perspectiveMatrix[2].z = z_near * z_diff;
    perspectiveMatrix[2].w = 1;
    perspectiveMatrix[3].z = -z_far * z_near * z_diff;

    return perspectiveMatrix;
}

Vector3D Lerp(const Vector3D &v1, const Vector3D &v2, const float factor) {
    return {
        math_ops::lerp_f(v1.x, v2.x, factor),
        math_ops::lerp_f(v1.y, v2.y, factor),
        math_ops::lerp_f(v1.z, v2.z, factor),
    };
}

Vector4D Lerp(const Vector4D &v1, const Vector4D &v2, const float factor) {
    return {
        math_ops::lerp_f(v1.x, v2.x, factor),
        math_ops::lerp_f(v1.y, v2.y, factor),
        math_ops::lerp_f(v1.z, v2.z, factor),
        math_ops::lerp_f(v1.w, v2.w, factor),
    };
}

Quaternion Lerp(const Quaternion &v1, const Quaternion &v2, const float factor) {
    return {
        math_ops::lerp_f(v1.x, v2.x, factor),
        math_ops::lerp_f(v1.y, v2.y, factor),
        math_ops::lerp_f(v1.z, v2.z, factor),
        math_ops::lerp_f(v1.w, v2.w, factor),
    };
}

Quaternion Slerp(const Quaternion &q1, const Quaternion &q2, const float t) {
    // make  a copy so we can keep the constness of q1
    Quaternion q1_cp = q1;
    float cos_between_quaternions = dot(q1_cp, q2);

    if (cos_between_quaternions < 0) {
        q1_cp = -q1;
        cos_between_quaternions = -cos_between_quaternions;
    }

    const float EPSILON = 0.995;
    Quaternion result;
    if (cos_between_quaternions > EPSILON) {
        result = Lerp(q1_cp, q2, t);
    } else {
        const double theta = acos(cos_between_quaternions);
        const double sinTheta = sin(theta);

        const double w0 = sin((1.0 - t) * theta) / sinTheta;
        const double w1 = sin(t * theta) / sinTheta;

        result.x = static_cast<float>(w0 * q1_cp.x + w1 * q2.x);
        result.y = static_cast<float>(w0 * q1_cp.y + w1 * q2.y);
        result.z = static_cast<float>(w0 * q1_cp.z + w1 * q2.z);
        result.w = static_cast<float>(w0 * q1_cp.w + w1 * q2.w);
    }

    return normalize(result);
}
