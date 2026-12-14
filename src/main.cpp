#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "shaders.h"

#include <array>
#include <cmath>
#include <fstream>
#include <string>

namespace {

constexpr int kInitialScreenWidth = 800;
constexpr int kInitialScreenHeight = 600;
constexpr float kMaxDeltaTime = 0.05f;

constexpr float kRiverWidth = 50.0f;
constexpr float kPlayerZ = 0.0f;
constexpr float kBoatScale = 1.2f;
// Matches boat.obj footprint (3.0 x 9.5 scaled 1.2x -> 3.6 x 11.4), slightly forgiving on edges
constexpr Vector3 kPlayerSize = { 3.2f, 2.0f, 9.6f };
constexpr float kPlayerSteerSpeed = 30.0f;
constexpr float kJumpVelocity = 25.0f;
constexpr float kGravity = 65.0f;
constexpr float kBaseSpeed = 60.0f;

constexpr float kSpawnZ = -180.0f;
constexpr float kDespawnZ = 40.0f;
constexpr float kObstacleSpawnRate = 0.85f;
constexpr float kCoinSpawnRate = 0.65f;
constexpr float kEndingInputCooldown = 0.45f;

constexpr std::array<float, 5> kLanes = { -36.0f, -18.0f, 0.0f, 18.0f, 36.0f };
constexpr size_t kMaxObstacles = 20;
constexpr size_t kMaxCoins = 15;
constexpr size_t kMaxParticles = 300;

constexpr Color kDefaultRiverColor = { 20, 100, 180, 255 };

enum class GameScreen { TITLE, GAMEPLAY, ENDING };
enum class ObstacleType { ROCK, LOG, BUOY };

struct Obstacle {
    Vector3 position = { 0.0f, 0.0f, 0.0f };
    Vector3 size = { 0.0f, 0.0f, 0.0f };
    Color color = RED;
    bool active = false;
    float speedZ = 0.0f;
    ObstacleType type = ObstacleType::ROCK;
};

struct Coin {
    Vector3 position = { 0.0f, 0.0f, 0.0f };
    bool active = false;
    float rotation = 0.0f;
    float speedZ = 0.0f;
};

struct Particle {
    Vector3 position = { 0.0f, 0.0f, 0.0f };
    Vector3 velocity = { 0.0f, 0.0f, 0.0f };
    float life = 0.0f;
    float size = 0.0f;
    bool active = false;
};

struct WaterShaderUniforms {
    int time = -1;
    int color = -1;
    int playerX = -1;
    int playerZ = -1;
    int viewPos = -1;
};

struct GameAssets {
    Model waterModel = {};
    Model boatModel = {};
    Texture2D particleTex = {};
    Shader waterShader = {};
    WaterShaderUniforms waterLocs = {};
};

struct GameState {
    GameScreen screen = GameScreen::TITLE;
    Camera3D camera = {};

    float playerX = 0.0f;
    float playerY = 0.0f;
    float playerVelocityY = 0.0f;
    float playerRotation = 0.0f;

    std::array<Obstacle, kMaxObstacles> obstacles = {};
    std::array<Coin, kMaxCoins> coins = {};
    std::array<Particle, kMaxParticles> particles = {};

    float spawnTimer = 0.0f;
    float coinSpawnTimer = 0.0f;
    float simTime = 0.0f;
    float endingCooldown = 0.0f;

    int score = 0;
    int highScore = 0;
    int coinCount = 0;
    float gameDistance = 0.0f;
    float speedMultiplier = 1.0f;

    Color riverColor = kDefaultRiverColor;
    Color bankColor = DARKGREEN;
    Color skyColor = SKYBLUE;
    int currentCityLevel = 0;
    bool isPaused = false;
};

std::string GetHighScorePath()
{
    return std::string(GetApplicationDirectory()) + "highscore.dat";
}

int LoadHighScore()
{
    std::ifstream in(GetHighScorePath());
    int saved = 0;
    if (in >> saved && saved > 0) {
        return saved;
    }
    return 0;
}

void SaveHighScore(int highScore)
{
    std::ofstream out(GetHighScorePath(), std::ios::trunc);
    if (out) {
        out << highScore << '\n';
    }
}

Model LoadBoatModelWithFallback()
{
    const std::string appDirPath = std::string(GetApplicationDirectory()) + "boat.obj";
    Model model = {};
    if (FileExists(appDirPath.c_str())) {
        model = LoadModel(appDirPath.c_str());
    } else if (FileExists("boat.obj")) {
        model = LoadModel("boat.obj");
    }

    if (model.meshCount == 0) {
        TraceLog(LOG_WARNING, "boat.obj not found; using fallback hull mesh");
        model = LoadModelFromMesh(GenMeshCube(3.0f, 1.4f, 8.0f));
    }
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
    return model;
}

Rectangle GetPauseButtonRect()
{
    return Rectangle{ static_cast<float>(GetScreenWidth()) - 165.0f, 20.0f, 145.0f, 40.0f };
}

void UpdateBiomeColors(GameState& state)
{
    state.currentCityLevel = state.score / 500;
    if (state.currentCityLevel % 3 == 0) {
        state.riverColor = kDefaultRiverColor;
        state.bankColor = DARKGREEN;
        state.skyColor = SKYBLUE;
    } else if (state.currentCityLevel % 3 == 1) {
        state.riverColor = Color{ 10, 30, 80, 255 };
        state.bankColor = GRAY;
        state.skyColor = Color{ 40, 40, 60, 255 };
    } else {
        state.riverColor = Color{ 30, 120, 160, 255 };
        state.bankColor = ORANGE;
        state.skyColor = Color{ 250, 200, 150, 255 };
    }
}

void UpdateCameraFollow(GameState& state)
{
    state.camera.position = Vector3{ state.playerX, state.playerY + 4.0f, 12.0f };
    state.camera.target = Vector3{ state.playerX, state.playerY + 1.0f, -20.0f };
}

void SyncWaterShader(const GameState& state, const GameAssets& assets)
{
    SetShaderValue(assets.waterShader, assets.waterLocs.time, &state.simTime, SHADER_UNIFORM_FLOAT);
    const Vector4 wc = {
        state.riverColor.r / 255.0f,
        state.riverColor.g / 255.0f,
        state.riverColor.b / 255.0f,
        state.riverColor.a / 255.0f
    };
    SetShaderValue(assets.waterShader, assets.waterLocs.color, &wc, SHADER_UNIFORM_VEC4);
    SetShaderValue(assets.waterShader, assets.waterLocs.playerX, &state.playerX, SHADER_UNIFORM_FLOAT);
    SetShaderValue(assets.waterShader, assets.waterLocs.playerZ, &kPlayerZ, SHADER_UNIFORM_FLOAT);
    SetShaderValue(assets.waterShader, assets.waterLocs.viewPos, &state.camera.position, SHADER_UNIFORM_VEC3);
}

void ResetRun(GameState& state)
{
    state.screen = GameScreen::GAMEPLAY;
    state.isPaused = false;
    state.score = 0;
    state.coinCount = 0;
    state.gameDistance = 0.0f;
    state.speedMultiplier = 1.0f;
    state.spawnTimer = 0.0f;
    state.coinSpawnTimer = 0.0f;
    state.endingCooldown = 0.0f;
    state.playerX = 0.0f;
    state.playerY = 0.0f;
    state.playerVelocityY = 0.0f;
    state.playerRotation = 0.0f;
    UpdateBiomeColors(state);
    UpdateCameraFollow(state);

    for (auto& obstacle : state.obstacles) obstacle.active = false;
    for (auto& coin : state.coins) coin.active = false;
    for (auto& particle : state.particles) particle.active = false;
}

bool IsLaneOccupiedNearSpawn(const GameState& state, float laneX, float minGapZ)
{
    for (const auto& obs : state.obstacles) {
        if (obs.active && std::fabs(obs.position.x - laneX) < 1.0f &&
            std::fabs(obs.position.z - kSpawnZ) < minGapZ) {
            return true;
        }
    }
    return false;
}

int CountHardBlockedLanesNearSpawn(const GameState& state)
{
    int blocked = 0;
    for (float laneX : kLanes) {
        for (const auto& obs : state.obstacles) {
            if (obs.active && obs.type != ObstacleType::LOG &&
                std::fabs(obs.position.x - laneX) < 1.0f &&
                obs.position.z < kSpawnZ + 45.0f) {
                blocked++;
                break;
            }
        }
    }
    return blocked;
}

void TrySpawnObstacle(GameState& state)
{
    for (auto& obs : state.obstacles) {
        if (obs.active) continue;

        auto type = static_cast<ObstacleType>(GetRandomValue(0, 2));
        if (type != ObstacleType::LOG && CountHardBlockedLanesNearSpawn(state) >= static_cast<int>(kLanes.size()) - 1) {
            // Keep at least one lane navigable without an impossible wall
            type = ObstacleType::LOG;
        }

        // Pick a lane not already occupied near the spawn line
        int startIdx = GetRandomValue(0, static_cast<int>(kLanes.size()) - 1);
        float chosenLane = kLanes[startIdx];
        bool foundLane = false;
        for (size_t offset = 0; offset < kLanes.size(); ++offset) {
            float candidate = kLanes[(startIdx + offset) % kLanes.size()];
            if (!IsLaneOccupiedNearSpawn(state, candidate, 28.0f)) {
                chosenLane = candidate;
                foundLane = true;
                break;
            }
        }
        if (!foundLane) return;

        float w = 0.0f;
        float h = 0.0f;
        float l = 0.0f;
        Color color = DARKGRAY;
        if (type == ObstacleType::LOG) {
            w = static_cast<float>(GetRandomValue(6, 12));
            h = 1.5f;
            l = 2.0f;
            color = DARKBROWN;
        } else if (type == ObstacleType::BUOY) {
            w = 3.0f;
            h = 6.0f;
            l = 3.0f;
            color = (GetRandomValue(0, 1) == 0) ? RED : GREEN;
        } else {
            w = static_cast<float>(GetRandomValue(4, 7));
            h = static_cast<float>(GetRandomValue(3, 5));
            l = static_cast<float>(GetRandomValue(4, 7));
            color = DARKGRAY;
        }

        obs.active = true;
        obs.type = type;
        obs.color = color;
        obs.position = Vector3{ chosenLane, 0.0f, kSpawnZ };
        obs.size = Vector3{ w, h, l };
        obs.speedZ = kBaseSpeed + static_cast<float>(GetRandomValue(-8, 8));
        return;
    }
}

void TrySpawnCoin(GameState& state)
{
    for (auto& coin : state.coins) {
        if (coin.active) continue;

        int startIdx = GetRandomValue(0, static_cast<int>(kLanes.size()) - 1);
        float chosenLane = kLanes[startIdx];
        bool foundLane = false;
        for (size_t offset = 0; offset < kLanes.size(); ++offset) {
            float candidate = kLanes[(startIdx + offset) % kLanes.size()];
            if (!IsLaneOccupiedNearSpawn(state, candidate, 18.0f)) {
                chosenLane = candidate;
                foundLane = true;
                break;
            }
        }
        if (!foundLane) return;

        coin.active = true;
        const float startY = (GetRandomValue(0, 1) == 0) ? 1.5f : 6.5f;
        coin.position = Vector3{ chosenLane, startY, kSpawnZ };
        coin.speedZ = kBaseSpeed;
        coin.rotation = static_cast<float>(GetRandomValue(0, 360));
        return;
    }
}

void SpawnWakeParticles(GameState& state, bool justLanded)
{
    int particlesToSpawn = 0;
    if (state.playerY <= 0.1f) particlesToSpawn = 2;
    if (justLanded) particlesToSpawn = 50;

    for (int i = 0; i < particlesToSpawn; ++i) {
        for (auto& p : state.particles) {
            if (p.active) continue;
            p.active = true;
            if (justLanded) {
                p.position = Vector3{
                    state.playerX + GetRandomValue(-30, 30) * 0.1f,
                    0.0f,
                    kPlayerZ + GetRandomValue(-20, 20) * 0.1f
                };
                p.velocity = Vector3{
                    GetRandomValue(-20, 20) * 0.1f,
                    GetRandomValue(10, 40) * 0.1f,
                    GetRandomValue(-10, 30) * 0.1f
                };
            } else {
                p.position = Vector3{
                    state.playerX + GetRandomValue(-15, 15) * 0.1f,
                    0.0f,
                    kPlayerZ + 4.8f
                };
                p.velocity = Vector3{
                    GetRandomValue(-10, 10) * 0.1f,
                    GetRandomValue(5, 20) * 0.1f,
                    GetRandomValue(15, 30) * 0.1f
                };
            }
            p.life = 1.0f;
            p.size = static_cast<float>(GetRandomValue(3, 10)) * 0.1f;
            break;
        }
    }
}

void UpdateParticles(GameState& state, float dt)
{
    const float groundDamping = std::pow(0.8f, dt * 60.0f);
    for (auto& p : state.particles) {
        if (!p.active) continue;

        p.position.x += p.velocity.x * dt;
        p.position.y += p.velocity.y * dt;
        p.position.z += p.velocity.z * dt;
        p.velocity.y -= 25.0f * dt;

        if (p.position.y < 0.0f) {
            p.position.y = 0.0f;
            p.velocity.x *= groundDamping;
            p.velocity.z *= groundDamping;
        }

        p.life -= dt * 1.5f;
        if (p.life <= 0.0f) p.active = false;
    }
}

void UpdateTitle(GameState& state)
{
    if (IsKeyPressed(KEY_ENTER) || IsGestureDetected(GESTURE_TAP)) {
        ResetRun(state);
    }
}

void UpdateGameplay(GameState& state, const GameAssets& assets, float dt)
{
    const Rectangle pauseBtn = GetPauseButtonRect();
    if (IsKeyPressed(KEY_P)) state.isPaused = !state.isPaused;
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), pauseBtn)) {
        state.isPaused = !state.isPaused;
    }

    if (state.isPaused) {
        SyncWaterShader(state, assets);
        return;
    }

    state.simTime += dt;
    state.gameDistance += kBaseSpeed * state.speedMultiplier * dt;

    // Jumping and gravity
    bool justLanded = false;
    if (IsKeyPressed(KEY_SPACE) && state.playerY <= 0.01f) {
        state.playerVelocityY = kJumpVelocity;
    }

    state.playerY += state.playerVelocityY * dt;
    state.playerVelocityY -= kGravity * dt;

    if (state.playerY < 0.0f) {
        if (state.playerVelocityY < -10.0f) justLanded = true;
        state.playerY = 0.0f;
        state.playerVelocityY = 0.0f;
    }

    // Lateral steering
    float targetRotation = 0.0f;
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) {
        state.playerX += kPlayerSteerSpeed * dt;
        targetRotation = -20.0f;
    } else if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) {
        state.playerX -= kPlayerSteerSpeed * dt;
        targetRotation = 20.0f;
    }

    const float rotBlend = 1.0f - std::exp(-10.0f * dt);
    state.playerRotation += (targetRotation - state.playerRotation) * rotBlend;

    const float maxPlayerX = kRiverWidth - kPlayerSize.x * 0.5f;
    state.playerX = Clamp(state.playerX, -maxPlayerX, maxPlayerX);

    UpdateCameraFollow(state);
    SyncWaterShader(state, assets);

    SpawnWakeParticles(state, justLanded);
    UpdateParticles(state, dt);

    // Spawners
    state.spawnTimer += dt;
    if (state.spawnTimer >= kObstacleSpawnRate / state.speedMultiplier) {
        state.spawnTimer = 0.0f;
        TrySpawnObstacle(state);
    }

    state.coinSpawnTimer += dt;
    if (state.coinSpawnTimer >= kCoinSpawnRate / state.speedMultiplier) {
        state.coinSpawnTimer = 0.0f;
        TrySpawnCoin(state);
    }

    // Score up to this frame before collision checks so highScore is always in sync
    state.score = static_cast<int>(state.gameDistance / 10.0f) + (state.coinCount * 100);

    const BoundingBox playerBounds = {
        Vector3{ state.playerX - kPlayerSize.x * 0.5f, state.playerY, kPlayerZ - kPlayerSize.z * 0.5f },
        Vector3{ state.playerX + kPlayerSize.x * 0.5f, state.playerY + kPlayerSize.y, kPlayerZ + kPlayerSize.z * 0.5f }
    };

    // Update obstacles and check crash
    for (auto& obs : state.obstacles) {
        if (!obs.active) continue;

        obs.position.z += obs.speedZ * state.speedMultiplier * dt;
        obs.position.y = 0.0f;

        const BoundingBox obsBounds = {
            Vector3{ obs.position.x - obs.size.x * 0.5f, 0.0f, obs.position.z - obs.size.z * 0.5f },
            Vector3{ obs.position.x + obs.size.x * 0.5f, obs.size.y, obs.position.z + obs.size.z * 0.5f }
        };

        if (CheckCollisionBoxes(playerBounds, obsBounds)) {
            state.screen = GameScreen::ENDING;
            state.endingCooldown = kEndingInputCooldown;
            if (state.score > state.highScore) {
                state.highScore = state.score;
                SaveHighScore(state.highScore);
            }
            return;
        }

        if (obs.position.z > kPlayerZ + kDespawnZ) {
            obs.active = false;
        }
    }

    // Update coins
    for (auto& coin : state.coins) {
        if (!coin.active) continue;

        coin.position.z += coin.speedZ * state.speedMultiplier * dt;
        coin.rotation += 180.0f * dt;

        const BoundingBox coinBounds = {
            Vector3{ coin.position.x - 1.5f, coin.position.y - 1.5f, coin.position.z - 1.5f },
            Vector3{ coin.position.x + 1.5f, coin.position.y + 1.5f, coin.position.z + 1.5f }
        };

        if (CheckCollisionBoxes(playerBounds, coinBounds)) {
            state.coinCount++;
            coin.active = false;
        } else if (coin.position.z > kPlayerZ + kDespawnZ) {
            coin.active = false;
        }
    }

    state.score = static_cast<int>(state.gameDistance / 10.0f) + (state.coinCount * 100);
    if (state.score > state.highScore) {
        state.highScore = state.score;
    }

    // Gentle, capped ramp keeps late runs exciting without becoming an unavoidable wall
    state.speedMultiplier = 1.0f + Clamp(state.gameDistance / 5500.0f, 0.0f, 1.15f);
    UpdateBiomeColors(state);
}

void UpdateEnding(GameState& state, float dt)
{
    if (state.endingCooldown > 0.0f) {
        state.endingCooldown -= dt;
        return;
    }

    if (IsKeyPressed(KEY_ENTER) || IsGestureDetected(GESTURE_TAP)) {
        ResetRun(state);
    }
}

void DrawTitle(const GameState& state)
{
    const int sw = GetScreenWidth();
    const int sh = GetScreenHeight();
    DrawRectangleGradientV(0, 0, sw, sh, Color{ 18, 87, 157, 255 }, Color{ 4, 20, 55, 255 });
    DrawCircle(sw / 2, sh / 2 - 175, 90, Fade(SKYBLUE, 0.18f));
    DrawText("ENDLESS", sw / 2 - MeasureText("ENDLESS", 54) / 2, sh / 2 - 190, 54, RAYWHITE);
    DrawText("RIVER", sw / 2 - MeasureText("RIVER", 54) / 2, sh / 2 - 130, 54, GOLD);

    const char* prompt = "PRESS ENTER TO LAUNCH";
    DrawRectangle(sw / 2 - 175, sh / 2 - 45, 350, 54, Fade(BLACK, 0.28f));
    DrawRectangleLines(sw / 2 - 175, sh / 2 - 45, 350, 54, Fade(RAYWHITE, 0.45f));
    DrawText(prompt, sw / 2 - MeasureText(prompt, 23) / 2, sh / 2 - 30, 23, RAYWHITE);

    DrawText("STEER", sw / 2 - 170, sh / 2 + 55, 20, SKYBLUE);
    DrawText("A / D  or  LEFT / RIGHT", sw / 2 - 170, sh / 2 + 82, 18, RAYWHITE);
    DrawText("JUMP", sw / 2 + 40, sh / 2 + 55, 20, SKYBLUE);
    DrawText("SPACE over logs", sw / 2 + 40, sh / 2 + 82, 18, RAYWHITE);

    const char* tip = "Collect gold coins. Avoid rocks and buoys.";
    DrawText(tip, sw / 2 - MeasureText(tip, 18) / 2, sh / 2 + 132, 18, Fade(RAYWHITE, 0.8f));

    if (state.highScore > 0) {
        const char* best = TextFormat("BEST RUN  %i", state.highScore);
        DrawText(best, sw / 2 - MeasureText(best, 20) / 2, sh - 55, 20, GOLD);
    }
}

void DrawGameplay(const GameState& state, const GameAssets& assets, Vector3 waterPos)
{
    const int sw = GetScreenWidth();
    const int sh = GetScreenHeight();
    DrawRectangleGradientV(0, 0, sw, sh, Fade(state.skyColor, 0.9f), Fade(WHITE, 0.3f));

    BeginMode3D(state.camera);

        DrawModel(assets.waterModel, waterPos, 1.0f, WHITE);

        // River banks
        DrawCube(Vector3{ -kRiverWidth - 25.0f, 2.0f, -50.0f }, 50.0f, 4.0f, 400.0f, state.bankColor);
        DrawCube(Vector3{ kRiverWidth + 25.0f, 2.0f, -50.0f }, 50.0f, 4.0f, 400.0f, state.bankColor);

        // Scrolling trees
        const float offsetZ = std::fmod(state.gameDistance, 20.0f);
        for (int i = 0; i < 20; ++i) {
            const float zPos = kPlayerZ - 250.0f + i * 20.0f + offsetZ;

            DrawCylinder(Vector3{ -kRiverWidth - 15.0f, 2.0f, zPos }, 1.0f, 1.0f, 6.0f, 8, DARKBROWN);
            DrawCylinder(Vector3{ -kRiverWidth - 15.0f, 8.0f, zPos }, 0.0f, 5.0f, 10.0f, 8, DARKGREEN);
            DrawCylinder(Vector3{ -kRiverWidth - 15.0f, 14.0f, zPos }, 0.0f, 3.5f, 8.0f, 8, GREEN);

            DrawCylinder(Vector3{ kRiverWidth + 15.0f, 2.0f, zPos }, 1.0f, 1.0f, 6.0f, 8, DARKBROWN);
            DrawCylinder(Vector3{ kRiverWidth + 15.0f, 8.0f, zPos }, 0.0f, 5.0f, 10.0f, 8, DARKGREEN);
            DrawCylinder(Vector3{ kRiverWidth + 15.0f, 14.0f, zPos }, 0.0f, 3.5f, 8.0f, 8, GREEN);
        }

        // Water particles (engine wake & landing splash)
        rlDisableDepthMask();
        for (const auto& p : state.particles) {
            if (p.active) {
                DrawBillboard(state.camera, assets.particleTex, p.position, p.size * 2.5f, Fade(WHITE, p.life * 0.8f));
            }
        }
        rlEnableDepthMask();

        // Player shadow
        DrawCircle3D(Vector3{ state.playerX, 0.1f, kPlayerZ }, kPlayerSize.x * 0.8f, Vector3{ 1, 0, 0 }, 90.0f, Fade(BLACK, 0.5f));

        // Player boat
        float visualY = state.playerY;
        float pitch = 5.0f;
        if (state.playerY <= 0.01f && state.playerVelocityY <= 0.0f) {
            visualY += std::sin(state.simTime * 4.0f) * 0.15f;
        } else {
            pitch = (state.playerVelocityY > 0.0f) ? 15.0f : -10.0f;
        }

        rlPushMatrix();
            rlTranslatef(state.playerX, visualY, kPlayerZ);
            rlRotatef(state.playerRotation, 0.0f, 1.0f, 0.0f);
            rlRotatef(-state.playerRotation * 0.3f, 0.0f, 0.0f, 1.0f);
            rlRotatef(pitch, 1.0f, 0.0f, 0.0f);
            rlTranslatef(0.0f, 0.4f, 0.0f);
            DrawModelEx(
                assets.boatModel,
                Vector3Zero(),
                Vector3{ 0.0f, 1.0f, 0.0f },
                180.0f,
                Vector3{ kBoatScale, kBoatScale, kBoatScale },
                RED
            );
        rlPopMatrix();

        // Coins
        for (const auto& coin : state.coins) {
            if (!coin.active) continue;

            const float shadowRadius = (coin.position.y > 3.0f) ? 0.8f : 1.3f;
            DrawCircle3D(Vector3{ coin.position.x, 0.1f, coin.position.z }, shadowRadius, Vector3{ 1, 0, 0 }, 90.0f, Fade(BLACK, 0.5f));

            rlPushMatrix();
                rlTranslatef(coin.position.x, coin.position.y, coin.position.z);
                rlRotatef(coin.rotation, 0.0f, 1.0f, 0.0f);
                rlRotatef(90.0f, 1.0f, 0.0f, 0.0f);
                DrawCylinder(Vector3Zero(), 1.5f, 1.5f, 0.4f, 16, GOLD);
                DrawCylinderWires(Vector3Zero(), 1.5f, 1.5f, 0.4f, 16, ORANGE);
            rlPopMatrix();
        }

        // Obstacles (visual geometry aligned to [0, size.y] bounding boxes)
        for (const auto& obs : state.obstacles) {
            if (!obs.active) continue;

            rlPushMatrix();
                rlTranslatef(obs.position.x, obs.position.y, obs.position.z);

                if (obs.type == ObstacleType::LOG) {
                    const Vector3 center = { 0.0f, obs.size.y * 0.5f, 0.0f };
                    DrawCube(center, obs.size.x, obs.size.y, obs.size.z, obs.color);
                    DrawCubeWires(center, obs.size.x, obs.size.y, obs.size.z, BLACK);
                } else if (obs.type == ObstacleType::BUOY) {
                    const float bodyH = obs.size.y * 0.72f;
                    const float beaconR = obs.size.y * 0.14f;
                    DrawCylinder(Vector3Zero(), obs.size.x * 0.5f, obs.size.x * 0.45f, bodyH, 12, obs.color);
                    DrawSphere(Vector3{ 0.0f, bodyH + beaconR, 0.0f }, beaconR, WHITE);
                } else {
                    // Composite rock scaled to match obs.size
                    const float rx = obs.size.x * 0.5f;
                    const float ry = obs.size.y * 0.5f;
                    const float rz = obs.size.z * 0.5f;
                    const float mainR = fminf(fminf(rx, ry), rz);
                    DrawSphere(Vector3{ 0.0f, ry, 0.0f }, mainR, obs.color);
                    DrawSphere(Vector3{ rx * 0.35f, ry * 0.75f, rz * 0.35f }, mainR * 0.8f, GRAY);
                    DrawSphere(Vector3{ -rx * 0.35f, ry * 0.85f, -rz * 0.35f }, mainR * 0.72f, LIGHTGRAY);
                }
            rlPopMatrix();
        }

    EndMode3D();

    // HUD Overlay
    DrawRectangle(10, 10, 210, 140, Fade(BLACK, 0.6f));
    DrawText(TextFormat("SCORE: %04i", state.score), 20, 20, 30, WHITE);
    DrawText(TextFormat("HI-SCORE: %04i", state.highScore), 20, 60, 20, GOLD);
    DrawText(TextFormat("COINS: %02i", state.coinCount), 20, 90, 20, YELLOW);
    DrawText(TextFormat("CITY TIER: %i", state.currentCityLevel + 1), 20, 120, 20, LIGHTGRAY);

    // Pause UI
    const Rectangle pauseBtn = GetPauseButtonRect();
    const char* pauseLabel = state.isPaused ? "RESUME (P)" : "PAUSE (P)";
    DrawRectangleRec(pauseBtn, state.isPaused ? RED : Fade(BLACK, 0.6f));
    const int labelW = MeasureText(pauseLabel, 20);
    DrawText(
        pauseLabel,
        static_cast<int>(pauseBtn.x + (pauseBtn.width - labelW) * 0.5f),
        static_cast<int>(pauseBtn.y + 10.0f),
        20,
        WHITE
    );

    if (state.isPaused) {
        DrawText("PAUSED", sw / 2 - MeasureText("PAUSED", 60) / 2, sh / 2 - 30, 60, WHITE);
    }
}

void DrawEnding(const GameState& state)
{
    const int sw = GetScreenWidth();
    const int sh = GetScreenHeight();
    DrawRectangleGradientV(0, 0, sw, sh, Color{ 120, 25, 32, 255 }, Color{ 28, 8, 18, 255 });

    const char* title = "RIVER RUN ENDED";
    DrawText(title, sw / 2 - MeasureText(title, 52) / 2, sh / 2 - 125, 52, RAYWHITE);

    const char* scoreText = TextFormat("SCORE  %i", state.score);
    DrawText(scoreText, sw / 2 - MeasureText(scoreText, 32) / 2, sh / 2 - 35, 32, WHITE);

    const char* bestText = TextFormat("BEST  %i", state.highScore);
    DrawText(bestText, sw / 2 - MeasureText(bestText, 26) / 2, sh / 2 + 15, 26, GOLD);

    const char* coinsText = TextFormat("COINS COLLECTED  %i", state.coinCount);
    DrawText(coinsText, sw / 2 - MeasureText(coinsText, 20) / 2, sh / 2 + 60, 20, Fade(RAYWHITE, 0.85f));

    const char* retryText = "PRESS ENTER TO TRY AGAIN";
    DrawText(retryText, sw / 2 - MeasureText(retryText, 22) / 2, sh / 2 + 145, 22, RAYWHITE);
}

} // namespace

int main()
{
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(kInitialScreenWidth, kInitialScreenHeight, "Endless River 3D - Boat Game");
    SetTargetFPS(60);

    GameState state;
    state.camera.position = Vector3{ 0.0f, 8.0f, 15.0f };
    state.camera.target = Vector3{ 0.0f, 2.0f, -10.0f };
    state.camera.up = Vector3{ 0.0f, 1.0f, 0.0f };
    state.camera.fovy = 45.0f;
    state.camera.projection = CAMERA_PERSPECTIVE;
    state.highScore = LoadHighScore();

    GameAssets assets;
    const Mesh waterMesh = GenMeshPlane(kRiverWidth * 2.5f, 400.0f, 60, 120);
    assets.waterModel = LoadModelFromMesh(waterMesh);
    const Vector3 waterPos = { 0.0f, 0.0f, -50.0f };

    assets.boatModel = LoadBoatModelWithFallback();

    Image particleImg = GenImageGradientRadial(32, 32, 0.3f, WHITE, Fade(WHITE, 0.0f));
    assets.particleTex = LoadTextureFromImage(particleImg);
    UnloadImage(particleImg);

    assets.waterShader = LoadShaderFromMemory(shaders::kWaterVS, shaders::kWaterFS);
    assets.waterLocs.time = GetShaderLocation(assets.waterShader, "time");
    assets.waterLocs.color = GetShaderLocation(assets.waterShader, "waterColorUniform");
    assets.waterLocs.playerX = GetShaderLocation(assets.waterShader, "playerX");
    assets.waterLocs.playerZ = GetShaderLocation(assets.waterShader, "playerZ");
    assets.waterLocs.viewPos = GetShaderLocation(assets.waterShader, "viewPos");
    assets.waterModel.materials[0].shader = assets.waterShader;

    while (!WindowShouldClose()) {
        const float dt = fminf(GetFrameTime(), kMaxDeltaTime);

        switch (state.screen) {
            case GameScreen::TITLE:
                UpdateTitle(state);
                break;
            case GameScreen::GAMEPLAY:
                UpdateGameplay(state, assets, dt);
                break;
            case GameScreen::ENDING:
                UpdateEnding(state, dt);
                break;
        }

        BeginDrawing();
            ClearBackground(state.skyColor);
            switch (state.screen) {
                case GameScreen::TITLE:
                    DrawTitle(state);
                    break;
                case GameScreen::GAMEPLAY:
                    DrawGameplay(state, assets, waterPos);
                    break;
                case GameScreen::ENDING:
                    DrawEnding(state);
                    break;
            }
        EndDrawing();
    }

    // Detach custom shader before UnloadModel to avoid double-unloading it
    assets.waterModel.materials[0].shader.id = rlGetShaderIdDefault();
    assets.waterModel.materials[0].shader.locs = nullptr;
    UnloadModel(assets.waterModel);
    UnloadModel(assets.boatModel);
    UnloadTexture(assets.particleTex);
    UnloadShader(assets.waterShader);
    CloseWindow();

    return 0;
}
