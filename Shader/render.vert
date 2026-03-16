#version 430 core

struct Particle
{
    float x, y, vx, vy;
    float r, g, b, padding1;
    float origX, origY, padding2, padding3;
};

layout(std430, binding = 0) buffer ParticleBuffer { Particle particles[]; };
out vec3 ParticleColor;
uniform mat4 projection;

void main()
{
    Particle p = particles[gl_VertexID];
    ParticleColor = vec3(p.r, p.g, p.b);
    gl_Position = projection * vec4(p.x, p.y, 0.0, 1.0);
}