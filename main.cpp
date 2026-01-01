// main.cpp - OPTIMIZED M-SPACE SIMULATOR FOR LOW-END HARDWARE
// COMPILE: g++ main.cpp -lraylib -lGL -lm -lpthread -ldl -lrt -lX11 -o mspace

#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>

#define MAX_STARS 2000  // Reduced from 6000
#define MAX_PARTICLES 150  // Reduced from 500
#define PLANET_SEGMENTS 16  // Lower detail spheres

enum ViewMode { VIEW_COCKPIT, VIEW_TOPDOWN, VIEW_CHASE, VIEW_ORBITAL };
enum QualityMode { QUALITY_LOW, QUALITY_MEDIUM, QUALITY_HIGH };

struct Particle {
    Vector3 position;
    Vector3 velocity;
    Color color;
    float lifetime;
    float maxLifetime;
    float size;
};

struct Spaceship {
    Vector3 position;
    Vector3 forward;
    Vector3 up;
    Vector3 velocity;
    float yaw;
    float pitch;
    float roll;
    float speed;
    float maxSpeed;
    float acceleration;
    bool thrustersOn;
    std::vector<Particle> thrusterParticles;
};

struct Planet {
    std::string name;
    Vector3 position;
    float radius;
    float orbitRadius;
    float orbitSpeed;
    float rotSpeed;
    float currentOrbit;
    float currentRot;
    Color color;
    Model model;
    bool hasTexture;
    float mass;
    bool isVisible;  // Frustum culling
    float distanceToCamera;  // LOD
};

struct Moon {
    std::string name;
    Vector3 relativePos;
    float radius;
    float orbitRadius;
    float orbitSpeed;
    float currentOrbit;
    Color color;
    int parentPlanetIndex;
};

// Optimized sphere mesh with lower detail option
Mesh GenSphereMeshOptimized(float radius, int rings, int slices) {
    Mesh mesh = { 0 };
    mesh.triangleCount = rings * slices * 2;
    mesh.vertexCount = mesh.triangleCount * 3;

    mesh.vertices = (float *)MemAlloc(mesh.vertexCount * 3 * sizeof(float));
    mesh.texcoords = (float *)MemAlloc(mesh.vertexCount * 2 * sizeof(float));
    mesh.normals = (float *)MemAlloc(mesh.vertexCount * 3 * sizeof(float));

    int vIndex = 0, tIndex = 0;

    for (int ring = 0; ring < rings; ring++) {
        for (int slice = 0; slice < slices; slice++) {
            float theta1 = ring * PI / rings;
            float theta2 = (ring + 1) * PI / rings;
            float phi1 = slice * 2 * PI / slices;
            float phi2 = (slice + 1) * 2 * PI / slices;

            Vector3 v1 = {radius * sinf(theta1) * cosf(phi1), radius * cosf(theta1), radius * sinf(theta1) * sinf(phi1)};
            Vector3 v2 = {radius * sinf(theta2) * cosf(phi1), radius * cosf(theta2), radius * sinf(theta2) * sinf(phi1)};
            Vector3 v3 = {radius * sinf(theta2) * cosf(phi2), radius * cosf(theta2), radius * sinf(theta2) * sinf(phi2)};
            Vector3 v4 = {radius * sinf(theta1) * cosf(phi2), radius * cosf(theta1), radius * sinf(theta1) * sinf(phi2)};

            float u1 = (float)slice / slices;
            float u2 = (float)(slice + 1) / slices;
            float v1_uv = (float)ring / rings;
            float v2_uv = (float)(ring + 1) / rings;

            mesh.vertices[vIndex++] = v1.x; mesh.vertices[vIndex++] = v1.y; mesh.vertices[vIndex++] = v1.z;
            mesh.vertices[vIndex++] = v2.x; mesh.vertices[vIndex++] = v2.y; mesh.vertices[vIndex++] = v2.z;
            mesh.vertices[vIndex++] = v3.x; mesh.vertices[vIndex++] = v3.y; mesh.vertices[vIndex++] = v3.z;

            mesh.texcoords[tIndex++] = u1; mesh.texcoords[tIndex++] = v1_uv;
            mesh.texcoords[tIndex++] = u1; mesh.texcoords[tIndex++] = v2_uv;
            mesh.texcoords[tIndex++] = u2; mesh.texcoords[tIndex++] = v2_uv;

            mesh.vertices[vIndex++] = v1.x; mesh.vertices[vIndex++] = v1.y; mesh.vertices[vIndex++] = v1.z;
            mesh.vertices[vIndex++] = v3.x; mesh.vertices[vIndex++] = v3.y; mesh.vertices[vIndex++] = v3.z;
            mesh.vertices[vIndex++] = v4.x; mesh.vertices[vIndex++] = v4.y; mesh.vertices[vIndex++] = v4.z;

            mesh.texcoords[tIndex++] = u1; mesh.texcoords[tIndex++] = v1_uv;
            mesh.texcoords[tIndex++] = u2; mesh.texcoords[tIndex++] = v2_uv;
            mesh.texcoords[tIndex++] = u2; mesh.texcoords[tIndex++] = v1_uv;
        }
    }

    for (int i = 0; i < mesh.vertexCount * 3; i += 3) {
        Vector3 v = {mesh.vertices[i], mesh.vertices[i+1], mesh.vertices[i+2]};
        v = Vector3Normalize(v);
        mesh.normals[i] = v.x;
        mesh.normals[i+1] = v.y;
        mesh.normals[i+2] = v.z;
    }

    UploadMesh(&mesh, false);
    return mesh;
}

void UpdateThrusterParticles(Spaceship& ship, float dt, QualityMode quality) {
    int particlesPerFrame = (quality == QUALITY_LOW) ? 1 : (quality == QUALITY_MEDIUM) ? 2 : 3;

    if (ship.thrustersOn) {
        for (int i = 0; i < particlesPerFrame; i++) {
            if (ship.thrusterParticles.size() < MAX_PARTICLES) {
                Particle p;
                Vector3 offset = {
                    (float)GetRandomValue(-20, 20) / 100.0f,
                    (float)GetRandomValue(-20, 20) / 100.0f,
                    0
                };
                p.position = Vector3Add(ship.position, Vector3Scale(ship.forward, -1.2f));
                p.position = Vector3Add(p.position, offset);

                p.velocity = Vector3Scale(ship.forward, -50.0f + (float)GetRandomValue(-10, 10));
                p.color = (Color){255, (unsigned char)GetRandomValue(100, 200), 50, 255};
                p.lifetime = 0.0f;
                p.maxLifetime = 0.5f;
                p.size = 0.15f;

                ship.thrusterParticles.push_back(p);
            }
        }
    }

    for (auto it = ship.thrusterParticles.begin(); it != ship.thrusterParticles.end();) {
        it->lifetime += dt;
        it->position = Vector3Add(it->position, Vector3Scale(it->velocity, dt));
        it->color.a = (unsigned char)(255 * (1.0f - it->lifetime / it->maxLifetime));

        if (it->lifetime >= it->maxLifetime) {
            it = ship.thrusterParticles.erase(it);
        } else {
            ++it;
        }
    }
}

void UpdateSpaceship(Spaceship& ship, Camera3D& camera, ViewMode& viewMode, float dt, const std::vector<Planet>& planets) {
    if (IsKeyPressed(KEY_TAB)) {
        viewMode = (ViewMode)((viewMode + 1) % 4);
    }

    float turnSpeed = 1.5f * dt;
    float rollSpeed = 2.5f * dt;

    if (IsKeyDown(KEY_LEFT)) ship.yaw += turnSpeed;
    if (IsKeyDown(KEY_RIGHT)) ship.yaw -= turnSpeed;
    if (IsKeyDown(KEY_UP)) ship.pitch += turnSpeed;
    if (IsKeyDown(KEY_DOWN)) ship.pitch -= turnSpeed;
    if (IsKeyDown(KEY_Q)) ship.roll += rollSpeed;
    if (IsKeyDown(KEY_E)) ship.roll -= rollSpeed;

    Matrix rot = MatrixMultiply(MatrixRotateZ(ship.roll),
                                MatrixMultiply(MatrixRotateX(ship.pitch), MatrixRotateY(ship.yaw)));
    ship.forward = Vector3Transform((Vector3){0, 0, -1}, rot);
    ship.up = Vector3Transform((Vector3){0, 1, 0}, rot);

    ship.thrustersOn = false;
    if (IsKeyDown(KEY_W)) {
        ship.velocity = Vector3Add(ship.velocity, Vector3Scale(ship.forward, ship.acceleration * dt));
        ship.thrustersOn = true;
    }
    if (IsKeyDown(KEY_S)) {
        ship.velocity = Vector3Subtract(ship.velocity, Vector3Scale(ship.forward, ship.acceleration * 0.6f * dt));
    }

    if (IsKeyDown(KEY_SPACE)) {
        ship.velocity = Vector3Scale(ship.velocity, 0.95f);
    }

    ship.speed = Vector3Length(ship.velocity);
    if (ship.speed > ship.maxSpeed) {
        ship.velocity = Vector3Scale(Vector3Normalize(ship.velocity), ship.maxSpeed);
        ship.speed = ship.maxSpeed;
    }

    ship.velocity = Vector3Scale(ship.velocity, 0.995f);

    // Simplified gravity (only for nearby planets)
    for (const auto& planet : planets) {
        Vector3 toPlanet = Vector3Subtract(planet.position, ship.position);
        float distance = Vector3Length(toPlanet);
        if (distance < 500.0f && distance > planet.radius + 10.0f) {
            float gravityForce = (planet.mass * 0.01f) / (distance * distance);
            Vector3 gravityAccel = Vector3Scale(Vector3Normalize(toPlanet), gravityForce * dt);
            ship.velocity = Vector3Add(ship.velocity, gravityAccel);
        }
    }

    ship.position = Vector3Add(ship.position, Vector3Scale(ship.velocity, dt));

    // Camera positioning
    switch(viewMode) {
        case VIEW_COCKPIT:
            camera.position = Vector3Add(ship.position, Vector3Scale(ship.forward, 1.5f));
            camera.position = Vector3Add(camera.position, Vector3Scale(ship.up, 0.6f));
            camera.target = Vector3Add(camera.position, Vector3Scale(ship.forward, 10.0f));
            camera.up = ship.up;
            break;

        case VIEW_CHASE:
            camera.position = Vector3Subtract(ship.position, Vector3Scale(ship.forward, 8.0f));
            camera.position = Vector3Add(camera.position, Vector3Scale(ship.up, 3.0f));
            camera.target = Vector3Add(ship.position, Vector3Scale(ship.forward, 5.0f));
            camera.up = ship.up;
            break;

        case VIEW_TOPDOWN:
            camera.position = {ship.position.x, ship.position.y + 800.0f, ship.position.z};
            camera.target = ship.position;
            camera.up = {0, 0, -1};
            break;

        case VIEW_ORBITAL:
        {
            static float orbitAngle = 0.0f;
            orbitAngle += 0.3f * dt;
            float orbitDist = 25.0f;
            camera.position = {
                ship.position.x + cosf(orbitAngle) * orbitDist,
                ship.position.y + 10.0f,
                ship.position.z + sinf(orbitAngle) * orbitDist
            };
            camera.target = ship.position;
            camera.up = {0, 1, 0};
        }
        break;
    }
}

// Simplified spaceship rendering
void DrawSpaceshipOptimized(const Spaceship& ship, QualityMode quality) {
    rlPushMatrix();
    rlTranslatef(ship.position.x, ship.position.y, ship.position.z);
    rlRotatef(ship.yaw * RAD2DEG, 0, 1, 0);
    rlRotatef(ship.pitch * RAD2DEG, 1, 0, 0);
    rlRotatef(ship.roll * RAD2DEG, 0, 0, 1);

    int segments = (quality == QUALITY_LOW) ? 6 : (quality == QUALITY_MEDIUM) ? 8 : 12;

    // Main fuselage
    DrawCylinderEx((Vector3){0,0,1.0f}, (Vector3){0,0,-1.5f}, 0.25f, 0.1f, segments, DARKGRAY);

    // Cockpit (lower poly sphere in low quality)
    if (quality == QUALITY_LOW) {
        DrawCube((Vector3){0, 0.2f, 0.8f}, 0.5f, 0.5f, 0.5f, BLUE);
    } else {
        DrawSphere((Vector3){0, 0.2f, 0.8f}, 0.3f, BLUE);
    }

    // Wings
    DrawCube((Vector3){0,0,0}, 2.5f, 0.08f, 0.6f, MAROON);

    // Wing tips
    DrawSphere((Vector3){1.3f, 0, 0}, 0.12f, RED);
    DrawSphere((Vector3){-1.3f, 0, 0}, 0.12f, GREEN);

    // Engine exhausts
    DrawCylinder((Vector3){0.4f, 0, -1.3f}, 0.15f, 0.15f, 0.3f, segments, GRAY);
    DrawCylinder((Vector3){-0.4f, 0, -1.3f}, 0.15f, 0.15f, 0.3f, segments, GRAY);

    if (ship.thrustersOn && quality != QUALITY_LOW) {
        DrawSphere((Vector3){0.4f, 0, -1.5f}, 0.2f, Fade(ORANGE, 0.7f));
        DrawSphere((Vector3){-0.4f, 0, -1.5f}, 0.2f, Fade(ORANGE, 0.7f));
    }

    rlPopMatrix();

    // Draw particles (reduced in low quality)
    int maxParticlesToDraw = (quality == QUALITY_LOW) ? 50 : (quality == QUALITY_MEDIUM) ? 100 : 150;
    int count = 0;
    for (const auto& p : ship.thrusterParticles) {
        if (count++ >= maxParticlesToDraw) break;
        DrawSphere(p.position, p.size, p.color);
    }
}

int main(void) {
    InitWindow(1600, 900, "M-SPACE :: OPTIMIZED SOLAR SYSTEM SIMULATOR");
    SetWindowState(FLAG_WINDOW_RESIZABLE);

    QualityMode quality = QUALITY_LOW;  // Start with low quality

    // Load textures
    Texture2D earthTex = LoadTexture("resources/earth_texture.png");
    Texture2D marsTex = LoadTexture("resources/mars_texture.png");
    Texture2D jupiterTex = LoadTexture("resources/jupiter_texture.png");
    Texture2D sunTex = LoadTexture("resources/sun_texture.png");

    if (earthTex.id != 0) { SetTextureWrap(earthTex, TEXTURE_WRAP_REPEAT); SetTextureFilter(earthTex, TEXTURE_FILTER_POINT); }
    if (marsTex.id != 0) { SetTextureWrap(marsTex, TEXTURE_WRAP_REPEAT); SetTextureFilter(marsTex, TEXTURE_FILTER_POINT); }
    if (jupiterTex.id != 0) { SetTextureWrap(jupiterTex, TEXTURE_WRAP_REPEAT); SetTextureFilter(jupiterTex, TEXTURE_FILTER_POINT); }
    if (sunTex.id != 0) { SetTextureWrap(sunTex, TEXTURE_WRAP_REPEAT); SetTextureFilter(sunTex, TEXTURE_FILTER_POINT); }

    std::vector<Planet> planets = {
        {"Sun",     {0,0,0}, 40.0f, 0,      0,        0.01f,  0, 0, YELLOW, {0}, false, 1000.0f, true, 0},
        {"Mercury", {0,0,0}, 4.0f,  80.0f,  0.012f,   0.02f,  0, 0, GRAY, {0}, false, 0.5f, true, 0},
        {"Venus",   {0,0,0}, 9.0f,  130.0f, 0.008f,   0.01f,  0, 0, GOLD, {0}, false, 5.0f, true, 0},
        {"Earth",   {0,0,0}, 10.0f, 200.0f, 0.005f,   0.05f,  0, 0, BLUE, {0}, false, 6.0f, true, 0},
        {"Mars",    {0,0,0}, 6.0f,  300.0f, 0.004f,   0.04f,  0, 0, RED, {0}, false, 3.0f, true, 0},
        {"Jupiter", {0,0,0}, 25.0f, 500.0f, 0.002f,   0.01f,  0, 0, ORANGE, {0}, false, 300.0f, true, 0},
        {"Saturn",  {0,0,0}, 22.0f, 700.0f, 0.0015f,  0.009f, 0, 0, BEIGE, {0}, false, 200.0f, true, 0},
        {"Uranus",  {0,0,0}, 15.0f, 900.0f, 0.001f,   0.008f, 0, 0, SKYBLUE, {0}, false, 50.0f, true, 0},
        {"Neptune", {0,0,0}, 14.0f, 1100.0f, 0.0008f, 0.007f, 0, 0, DARKBLUE, {0}, false, 55.0f, true, 0}
    };

    std::vector<Moon> moons = {
        {"Moon", {0,0,0}, 2.5f, 20.0f, 0.02f, 0, LIGHTGRAY, 3}
    };

    // Setup textured planets with lower detail
    int rings = 16, slices = 16;  // Much lower than 64x64
    if (sunTex.id != 0) {
        planets[0].model = LoadModelFromMesh(GenSphereMeshOptimized(1.0f, rings, slices));
        SetMaterialTexture(&planets[0].model.materials[0], MATERIAL_MAP_DIFFUSE, sunTex);
        planets[0].hasTexture = true;
    }
    if (earthTex.id != 0) {
        planets[3].model = LoadModelFromMesh(GenSphereMeshOptimized(1.0f, rings, slices));
        SetMaterialTexture(&planets[3].model.materials[0], MATERIAL_MAP_DIFFUSE, earthTex);
        planets[3].hasTexture = true;
    }
    if (marsTex.id != 0) {
        planets[4].model = LoadModelFromMesh(GenSphereMeshOptimized(1.0f, rings, slices));
        SetMaterialTexture(&planets[4].model.materials[0], MATERIAL_MAP_DIFFUSE, marsTex);
        planets[4].hasTexture = true;
    }
    if (jupiterTex.id != 0) {
        planets[5].model = LoadModelFromMesh(GenSphereMeshOptimized(1.0f, rings, slices));
        SetMaterialTexture(&planets[5].model.materials[0], MATERIAL_MAP_DIFFUSE, jupiterTex);
        planets[5].hasTexture = true;
    }

    // Reduced starfield
    std::vector<Vector3> stars;
    std::vector<float> starSizes;
    for(int i = 0; i < MAX_STARS; i++) {
        stars.push_back({
            (float)GetRandomValue(-8000, 8000),
                        (float)GetRandomValue(-8000, 8000),
                        (float)GetRandomValue(-8000, 8000)
        });
        starSizes.push_back((float)GetRandomValue(1, 4));
    }

    Spaceship ship = {{0, 50, 450}, {0,0,-1}, {0,1,0}, {0,0,0}, 0, 0, 0, 0, 150.0f, 80.0f, false, {}};
    Camera3D camera = {0};
    camera.fovy = 70.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    ViewMode viewMode = VIEW_TOPDOWN;

    bool showOrbits = true;
    bool showHUD = true;
    bool paused = false;
    int selectedPlanet = -1;

    SetTargetFPS(60);
    DisableCursor();

    while (!WindowShouldClose()) {
        float dt = paused ? 0.0f : GetFrameTime();

        // Quality toggle
        if (IsKeyPressed(KEY_F1)) quality = QUALITY_LOW;
        if (IsKeyPressed(KEY_F2)) quality = QUALITY_MEDIUM;
        if (IsKeyPressed(KEY_F3)) quality = QUALITY_HIGH;

        if (IsKeyPressed(KEY_O)) showOrbits = !showOrbits;
        if (IsKeyPressed(KEY_H)) showHUD = !showHUD;
        if (IsKeyPressed(KEY_P)) paused = !paused;
        if (IsKeyPressed(KEY_ESCAPE)) EnableCursor();
        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) DisableCursor();

        if (IsKeyPressed(KEY_ONE)) selectedPlanet = 3;
        if (IsKeyPressed(KEY_TWO)) selectedPlanet = 4;
        if (IsKeyPressed(KEY_THREE)) selectedPlanet = 5;
        if (IsKeyPressed(KEY_ZERO)) selectedPlanet = -1;

        UpdateSpaceship(ship, camera, viewMode, dt, planets);
        UpdateThrusterParticles(ship, dt, quality);

        // Update planets
        for(auto& p : planets) {
            p.currentOrbit += p.orbitSpeed * dt;
            p.currentRot += p.rotSpeed * dt;
            p.position = {
                p.orbitRadius * cosf(p.currentOrbit),
                0,
                p.orbitRadius * sinf(p.currentOrbit)
            };

            // Distance culling
            p.distanceToCamera = Vector3Length(Vector3Subtract(camera.position, p.position));
            p.isVisible = (p.distanceToCamera < 3000.0f);
        }

        // Update moons
        for(auto& m : moons) {
            m.currentOrbit += m.orbitSpeed * dt;
            Vector3 parentPos = planets[m.parentPlanetIndex].position;
            m.relativePos = {
                parentPos.x + m.orbitRadius * cosf(m.currentOrbit),
                parentPos.y,
                parentPos.z + m.orbitRadius * sinf(m.currentOrbit)
            };
        }

        // Rendering
        BeginDrawing();
        ClearBackground(BLACK);
        BeginMode3D(camera);

        // Draw stars (skip in low quality if needed)
        int starSkip = (quality == QUALITY_LOW) ? 2 : 1;
        for(int i = 0; i < stars.size(); i += starSkip) {
            DrawSphere(stars[i], starSizes[i] * 0.3f, WHITE);
        }

        // Orbit paths (simplified in low quality)
        if (showOrbits && quality != QUALITY_LOW) {
            for(const auto& p : planets) {
                if (p.orbitRadius > 0 && p.isVisible) {
                    int segments = (quality == QUALITY_MEDIUM) ? 24 : 36;
                    DrawCircle3D((Vector3){0, 0, 0}, p.orbitRadius,
                                 (Vector3){1, 0, 0}, 90.0f, Fade(p.color, 0.3f));
                }
            }
        }

        // Planets with LOD
        for(auto& p : planets) {
            if (!p.isVisible) continue;

            // LOD system
            int segments = PLANET_SEGMENTS;
            if (quality == QUALITY_HIGH && p.distanceToCamera < 200.0f) segments = 24;
            else if (quality == QUALITY_MEDIUM && p.distanceToCamera < 200.0f) segments = 20;

            if (p.hasTexture) {
                DrawModelEx(p.model, p.position,
                            (Vector3){0, 1, 0}, p.currentRot * RAD2DEG,
                            (Vector3){p.radius, p.radius, p.radius}, WHITE);

                if (p.name == "Sun" && quality != QUALITY_LOW) {
                    DrawSphereWires(p.position, p.radius + 3.0f, 8, 8, Fade(YELLOW, 0.4f));
                }
            } else {
                DrawSphere(p.position, p.radius, p.color);
                if (p.name == "Saturn" && quality != QUALITY_LOW) {
                    rlPushMatrix();
                    rlTranslatef(p.position.x, p.position.y, p.position.z);
                    rlRotatef(20.0f, 1, 0, 0);
                    DrawCylinderWiresEx((Vector3){0, 0, 0}, (Vector3){0, 0.5f, 0},
                                        p.radius * 1.8f, p.radius * 1.4f, 16, Fade(BEIGE, 0.7f));
                    rlPopMatrix();
                }
            }
        }

        // Moons
        for(const auto& m : moons) {
            if (planets[m.parentPlanetIndex].isVisible) {
                DrawSphere(m.relativePos, m.radius, m.color);
            }
        }

        // Spaceship
        DrawSpaceshipOptimized(ship, quality);

        // Selection indicator
        if (selectedPlanet >= 0 && selectedPlanet < planets.size() && planets[selectedPlanet].isVisible) {
            Planet& p = planets[selectedPlanet];
            DrawSphereWires(p.position, p.radius + 2.0f, 8, 8, LIME);
            DrawLine3D(ship.position, p.position, Fade(LIME, 0.3f));
        }

        EndMode3D();

        // HUD
        if (showHUD) {
            DrawRectangle(10, 10, 320, 220, Fade(BLACK, 0.7f));
            DrawText("M-SPACE OPTIMIZED v2.1", 20, 20, 16, LIME);
            DrawText(TextFormat("Speed: %.1f/%.0f u/s", ship.speed, ship.maxSpeed), 20, 50, 13, WHITE);
            DrawText(TextFormat("Position: (%.0f, %.0f, %.0f)", ship.position.x, ship.position.y, ship.position.z), 20, 70, 11, GRAY);

            const char* viewNames[] = {"COCKPIT", "CHASE", "TOP-DOWN", "ORBITAL"};
            DrawText(TextFormat("Camera: %s", viewNames[viewMode]), 20, 90, 13, YELLOW);

            const char* qualityNames[] = {"LOW", "MEDIUM", "HIGH"};
            DrawText(TextFormat("Quality: %s (F1-F3)", qualityNames[quality]), 20, 110, 13, ORANGE);

            DrawText("CONTROLS:", 20, 135, 12, SKYBLUE);
            DrawText("WASD: Move | Arrows: Turn | QE: Roll", 20, 153, 10, LIGHTGRAY);
            DrawText("SPACE: Brake | TAB: Camera | P: Pause", 20, 168, 10, LIGHTGRAY);
            DrawText("O: Orbits | H: HUD | F1-F3: Quality", 20, 183, 10, LIGHTGRAY);

            if (paused) {
                DrawText("[ PAUSED ]", 20, 203, 12, RED);
            }

            // Planet list
            int yOffset = 250;
            DrawRectangle(10, yOffset, 250, 260, Fade(BLACK, 0.7f));
            DrawText("CELESTIAL BODIES", 20, yOffset + 10, 14, LIME);
            yOffset += 35;

            for(int i = 0; i < std::min(8, (int)planets.size()); i++) {
                if (!planets[i].isVisible) continue;
                Vector3 toPlanet = Vector3Subtract(planets[i].position, ship.position);
                float distance = Vector3Length(toPlanet);
                Color textColor = (i == selectedPlanet) ? LIME : planets[i].color;
                DrawText(TextFormat("%s: %.0f u", planets[i].name.c_str(), distance),
                         20, yOffset + i * 25, 11, textColor);
            }

            // Speed indicator bar
            DrawRectangle(GetScreenWidth() - 220, 10, 210, 60, Fade(BLACK, 0.7f));
            DrawText("VELOCITY", GetScreenWidth() - 210, 20, 12, SKYBLUE);
            float speedPercent = ship.speed / ship.maxSpeed;
            DrawRectangle(GetScreenWidth() - 210, 40, (int)(190 * speedPercent), 20,
                          speedPercent > 0.8f ? RED : (speedPercent > 0.5f ? ORANGE : GREEN));
            DrawRectangleLines(GetScreenWidth() - 210, 40, 190, 20, WHITE);
        }

        // Target reticle (only for visible planets)
        if (quality != QUALITY_LOW) {
            for(auto& planet : planets) {
                if (!planet.isVisible) continue;
                Vector2 pos = GetWorldToScreen(planet.position, camera);
                if (pos.x > 0 && pos.x < GetScreenWidth() && pos.y > 0 && pos.y < GetScreenHeight()) {
                    float dist = Vector3Length(Vector3Subtract(planet.position, ship.position));
                    if (dist > planet.radius + 5.0f) {
                        DrawCircleLines(pos.x, pos.y, 18, planet.color);
                        DrawText(planet.name.c_str(), pos.x + 22, pos.y - 6, 11, planet.color);
                        DrawText(TextFormat("%.0fu", dist), pos.x + 22, pos.y + 6, 9, GRAY);
                    }
                }
            }
        }

        DrawFPS(GetScreenWidth() - 90, GetScreenHeight() - 30);

        EndDrawing();
    }

    // Cleanup
    for(auto& p : planets) {
        if (p.hasTexture) UnloadModel(p.model);
    }
    UnloadTexture(earthTex);
    UnloadTexture(marsTex);
    UnloadTexture(jupiterTex);
    UnloadTexture(sunTex);
    CloseWindow();
    return 0;
}
