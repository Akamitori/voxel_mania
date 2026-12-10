#version 330 core
out vec4 FragColor;

in vec3 PointColor;
in vec3 world_pos;

void main() {
    const vec3 light_dir = normalize(vec3(0.4, 0.3, -1.0)); // z-up: pointing down

    vec3 n = normalize(cross(dFdx(world_pos), dFdy(world_pos)));
    float light = max(dot(n, -light_dir), 0.0) * 0.8 + 0.2;

    vec3 base = n.z < -0.1 ? vec3(0.9, 0.2, 0.2) : vec3(0.8);
    FragColor = vec4(base * light, 1.0);

    // FragColor = vec4(PointColor, 1.0); // random-color debug view
}