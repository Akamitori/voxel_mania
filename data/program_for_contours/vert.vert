#version 330 core

layout (location = 0) in vec3 aPos;


layout (std140) uniform ViewMatrices{
    mat4 perspective_projection_matrix;// 16*4 bytes
    mat4 look_at_matrix;// 16*4 bytes
};

uint pcg_hash(uint v) {
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float rand01(uint v) { return float(pcg_hash(v)) / 4294967295.0; }



out vec3 PointColor;
out vec3 world_pos;
uniform vec3 color;

void main() {

//    if (z_layer!=0 && abs(aPos.z - z_layer) > 0.5 * 0.5){
//        gl_Position=vec4(2.0,2.0,2.0,1.0);
//        return;
//    }

    gl_Position = perspective_projection_matrix*look_at_matrix * vec4(aPos, 1.0);
     uint id = uint(gl_VertexID);
        PointColor = vec3(rand01(id * 3u),
                            rand01(id * 3u + 1u),
                            rand01(id * 3u + 2u));
                            world_pos=aPos;
    //PointColor = color;
}