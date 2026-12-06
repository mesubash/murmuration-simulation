#pragma once
// Birds as low-poly 3D starlings, all drawn in one GPU-instanced call. A small vertex
// shader flaps the wings (each bird on its own rhythm, with glides) and keeps far birds at
// least a few pixels wide; the fragment shader shades dense parts of the flock darker.
#include <cmath>
#include <algorithm>
#include <vector>

#include "flock.hpp"
#include "raylib.h"
#include "raymath.h"

namespace starlings {

// ---------------------------------------------------------------------------------------
// 3D starling mesh: 15 triangles. Local frame: +Z = forward (beak), +Y = up, +X = left.
// Real starling: ~20 cm long, ~38 cm wingspan; drawn 3x so a big flock reads well.
// texcoord.x tells the shader how far out along the wing a vertex is (0 body .. 1 tip).
// ---------------------------------------------------------------------------------------
inline Mesh makeStarlingMesh() {
    struct V { float x, y, z, wing; };
    std::vector<V> tris;
    auto tri = [&](V a, V b, V c) { tris.push_back(a); tris.push_back(b); tris.push_back(c); };

    // Body: a stretched double pyramid from beak to tail base.
    const V nose{0, 0, 0.12f, 0}, tailBase{0, 0, -0.06f, 0};
    const V top{0, 0.012f, 0.03f, 0}, bottom{0, -0.012f, 0.03f, 0};
    const V left{0.028f, 0, 0.03f, 0}, right{-0.028f, 0, 0.03f, 0};
    for (const V& tip : {nose, tailBase}) {
        tri(tip, left, top);
        tri(tip, top, right);
        tri(tip, right, bottom);
        tri(tip, bottom, left);
    }
    // Wings: pointed, swept back, two segments each (arm + hand) so the tip can lag the beat.
    for (const float s : {1.0f, -1.0f}) {
        const V rootF{0.02f * s, 0, 0.05f, 0}, rootB{0.02f * s, 0, -0.02f, 0};
        const V elbowF{0.10f * s, 0, 0.035f, 0.5f}, elbowB{0.09f * s, 0, -0.035f, 0.5f};
        const V tip{0.19f * s, 0, -0.04f, 1.0f};
        tri(rootF, elbowF, elbowB);
        tri(rootF, elbowB, rootB);
        tri(elbowF, tip, elbowB);
    }
    // Short, slightly spread tail.
    tri({0, 0, -0.05f, 0}, {0.035f, 0, -0.12f, 0}, {-0.035f, 0, -0.12f, 0});

    Mesh mesh{};
    mesh.vertexCount = static_cast<int>(tris.size());
    mesh.triangleCount = mesh.vertexCount / 3;
    mesh.vertices = static_cast<float*>(MemAlloc(mesh.vertexCount * 3 * sizeof(float)));
    mesh.texcoords = static_cast<float*>(MemAlloc(mesh.vertexCount * 2 * sizeof(float)));
    mesh.normals = static_cast<float*>(MemAlloc(mesh.vertexCount * 3 * sizeof(float)));
    constexpr float kScale = 3.0f;
    for (int v = 0; v < mesh.vertexCount; ++v) {
        mesh.vertices[v * 3 + 0] = tris[v].x * kScale;
        mesh.vertices[v * 3 + 1] = tris[v].y * kScale;
        mesh.vertices[v * 3 + 2] = tris[v].z * kScale;
        mesh.texcoords[v * 2 + 0] = tris[v].wing;
        mesh.texcoords[v * 2 + 1] = 0.0f;
        mesh.normals[v * 3 + 0] = 0.0f;
        mesh.normals[v * 3 + 1] = 1.0f;
        mesh.normals[v * 3 + 2] = 0.0f;
    }
    UploadMesh(&mesh, false);
    return mesh;
}

// Vertex shader: places each instance and flaps its wings. Every bird has its own beat
// phase (Flock::phase), and birds alternate bursts of flapping with short glides, like
// real starlings.
inline const char* kBirdVS = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in mat4 instanceTransform;
uniform mat4 mvp;
uniform float time;
uniform vec3 camPos;
uniform float lodDistance; // beyond this distance birds are scaled up to stay ~3 px wide
out float vCrowd;
out vec3 vWorld;
void main() {
    // The CPU packs each bird's crowding and phase into the unused bottom row of its matrix.
    mat4 m = instanceTransform;
    vCrowd = m[0].w;
    float phase = m[1].w * 6.2831853;
    m[0].w = 0.0;
    m[1].w = 0.0;

    vec3 p = vertexPosition;
    float w = vertexTexCoord.x;                 // 0 body .. 1 wing tip
    // Bursts of flapping alternate with short glides, each bird on its own rhythm.
    float flapping = smoothstep(-0.3, 0.3, sin(time * 0.8 + phase));
    float beat = sin(time * 6.2831853 * 9.0 + phase * 7.0 - w * 0.9);
    float angle = w * mix(0.15, 0.85 * beat, flapping); // glide: wings held in a shallow V
    float r = abs(p.x);
    p.x = sign(p.x) * r * cos(angle);           // rotate the wing about the body axis
    p.y += r * sin(angle);

    // Distance-based minimum size: far birds would shrink below a pixel and vanish.
    float dist = distance(camPos, m[3].xyz);
    p *= max(1.0, dist / lodDistance);

    vec4 world = m * vec4(p, 1.0);
    vWorld = world.xyz;
    gl_Position = mvp * world;
}
)";

// Fragment shader: near-black silhouettes, darker where the flock is dense, with a faint
// warm rim where a wing faces the low sun.
inline const char* kBirdFS = R"(#version 330
in float vCrowd;
in vec3 vWorld;
uniform vec4 colDiffuse;
uniform vec3 sunDir;
uniform vec3 camPos;
out vec4 finalColor;
void main() {
    vec3 n = normalize(cross(dFdx(vWorld), dFdy(vWorld))); // flat face normal
    float rim = pow(abs(dot(n, sunDir)), 3.0);
    float sparse = clamp((vCrowd - 1.5) / 4.0, 0.0, 1.0); // 0 dense .. 1 sparse edge
    vec3 base = colDiffuse.rgb * (1.0 + 1.2 * sparse);
    vec3 col = base + rim * vec3(0.16, 0.08, 0.04);
    // Fade birds that brush past the camera instead of letting them fill the screen.
    float near = smoothstep(1.5, 4.0, distance(vWorld, camPos));
    finalColor = vec4(col, colDiffuse.a * (1.0 - 0.35 * sparse) * near);
}
)";

struct Renderer {
    Mesh mesh{};
    Material material{};
    int timeLoc = -1, camLoc = -1, lodLoc = -1, sunLoc = -1;
    std::vector<Matrix> transforms;

    void load() {
        mesh = makeStarlingMesh();
        material = LoadMaterialDefault();
        material.shader = LoadShaderFromMemory(kBirdVS, kBirdFS);
        material.shader.locs[SHADER_LOC_MATRIX_MVP] = GetShaderLocation(material.shader, "mvp");
        timeLoc = GetShaderLocation(material.shader, "time");
        camLoc = GetShaderLocation(material.shader, "camPos");
        lodLoc = GetShaderLocation(material.shader, "lodDistance");
        sunLoc = GetShaderLocation(material.shader, "sunDir");
        const Vector3 sun = Vector3Normalize({0.3f, 0.12f, 1.0f}); // low sun ahead of the observer
        SetShaderValue(material.shader, sunLoc, &sun, SHADER_UNIFORM_VEC3);
        material.maps[MATERIAL_MAP_DIFFUSE].color = {12, 10, 16, 240};
    }

    // Build one transform per bird: axes from its velocity, banked by sideways
    // acceleration, positioned at the bird. Then draw them all in one instanced call.
    // viewportHeight in pixels: used to work out at what distance a bird would get too small.
    void draw(const Flock& f, const Camera3D& cam, float viewportHeight) {
        transforms.resize(f.size());
        for (int i = 0; i < f.size(); ++i) {
            const Vector3 fwd = Vector3Normalize({f.vx[i], f.vy[i], f.vz[i]});
            Vector3 left = Vector3CrossProduct({0, 1, 0}, fwd);
            if (Vector3LengthSqr(left) < 1e-6f) left = {1, 0, 0};
            left = Vector3Normalize(left);
            const Vector3 up = Vector3CrossProduct(fwd, left);
            // Bank into the turn: turning left (acceleration toward +left) lowers the left wing.
            const float roll = std::clamp(Vector3DotProduct({f.ax[i], f.ay[i], f.az[i]}, left) * 0.06f, -1.2f, 1.2f);
            const float c = std::cos(roll), s = std::sin(roll);
            const Vector3 L = Vector3Subtract(Vector3Scale(left, c), Vector3Scale(up, s));
            const Vector3 U = Vector3Add(Vector3Scale(up, c), Vector3Scale(left, s));
            Matrix& m = transforms[i];
            m.m0 = L.x; m.m1 = L.y; m.m2 = L.z; m.m3 = f.crowding[i]; // unpacked by the shader
            m.m4 = U.x; m.m5 = U.y; m.m6 = U.z; m.m7 = f.phase[i];
            m.m8 = fwd.x; m.m9 = fwd.y; m.m10 = fwd.z; m.m11 = 0;
            m.m12 = f.px[i]; m.m13 = f.py[i]; m.m14 = f.pz[i]; m.m15 = 1;
        }
        SetShaderValue(material.shader, timeLoc, &f.time, SHADER_UNIFORM_FLOAT);
        SetShaderValue(material.shader, camLoc, &cam.position, SHADER_UNIFORM_VEC3);
        // Wingspan (~1.1 m as drawn) covers kMinPixels at this distance.
        constexpr float kSpan = 1.14f, kMinPixels = 3.0f;
        const float lod = kSpan * viewportHeight / (2.0f * std::tan(cam.fovy * 0.5f * DEG2RAD) * kMinPixels);
        SetShaderValue(material.shader, lodLoc, &lod, SHADER_UNIFORM_FLOAT);
        DrawMeshInstanced(mesh, material, transforms.data(), f.size());
    }

    // The falcon: the same mesh, 2.5x larger, one instance. Call after draw(), which sets
    // the shader uniforms.
    void drawPredator(const Flock& f) {
        if (f.params.predatorOn <= 0.5f) return;
        const Predator& q = f.predator;
        const Vector3 fwd = Vector3Normalize({q.vx, q.vy, q.vz});
        Vector3 left = Vector3CrossProduct({0, 1, 0}, fwd);
        if (Vector3LengthSqr(left) < 1e-6f) left = {1, 0, 0};
        left = Vector3Normalize(left);
        const Vector3 up = Vector3CrossProduct(fwd, left);
        constexpr float k = 2.5f;
        Matrix m{};
        m.m0 = left.x * k; m.m1 = left.y * k; m.m2 = left.z * k; m.m3 = 0.0f;
        m.m4 = up.x * k; m.m5 = up.y * k; m.m6 = up.z * k;
        m.m8 = fwd.x * k; m.m9 = fwd.y * k; m.m10 = fwd.z * k;
        m.m12 = q.x; m.m13 = q.y; m.m14 = q.z; m.m15 = 1.0f;
        DrawMeshInstanced(mesh, material, &m, 1);
    }
};

} // namespace starlings
