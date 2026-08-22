#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <vector>
#include <cmath>

enum GameScreen { TITLE, GAMEPLAY, ENDING };
enum ObstacleType { ROCK, LOG, BUOY };

struct Obstacle {
    Vector3 position;
    Vector3 size;
    Color color;
    bool active;
    float speedZ;
    ObstacleType type;
};

struct Coin {
    Vector3 position;
    bool active;
    float rotation;
    float speedZ;
};

struct Particle {
    Vector3 position;
    Vector3 velocity;
    float life;
    float size;
    bool active;
};

// GLSL Vertex Shader
const char* waterShaderVS = R"(
#version 330
in vec3 vertexPosition;

uniform mat4 mvp;
uniform float time;
uniform float playerX;
uniform float playerZ;

out vec3 fragPosition;
out float fragFoam;

void main()
{
    vec3 pos = vertexPosition;
    
    // Create actual 3D waves (geometry displacement)
    float speed = time * 2.5;
    float w1 = sin(pos.x * 0.15 + speed) * 0.15;
    float w2 = cos(pos.z * 0.15 + speed * 0.8) * 0.1;
    float w3 = sin((pos.x + pos.z) * 0.05 - speed * 1.2) * 0.1;
    
    // Base waves
    pos.y += w1 + w2 + w3;
    
    // REALISTIC BOAT WAKE (Kelvin Pattern)
    float wake = 0.0;
    float foam = 0.0;
    float bowZ = playerZ - 4.25;
    
    if (pos.z > bowZ) {
        float distBehindBow = pos.z - bowZ;
        float expectedWidth = distBehindBow * 0.35; // Angle of the V
        float distFromCenter = abs(pos.x - playerX);
        float diff = abs(distFromCenter - expectedWidth);
        
        // Multi-ridge Kelvin wake
        if (diff < 12.0) {
            float decay = max(0.0, 1.0 - (distBehindBow / 120.0));
            // Ensure the wake ridge tapers in smoothly to the bow
            float startRamp = clamp(distBehindBow / 3.0, 0.0, 1.0);
            
            // Physical wave displacement (Ripples moving outwards)
            wake += cos((diff * 0.8) - time * 3.0) * 0.8 * decay * startRamp * exp(-diff * 0.15); 
            
            // Visual foam at the peaks of the wake
            foam += max(0.0, cos((diff * 0.8) - time * 3.0)) * 1.5 * decay * startRamp * exp(-diff * 0.2);
        }
        
        // Engine trench & prop wash (bubbles)
        if (pos.z > playerZ + 2.0 && distFromCenter < expectedWidth) {
            float trenchDecay = 1.0 - clamp((distBehindBow - 6.25)/40.0, 0.0, 1.0);
            wake -= (1.0 - clamp(distFromCenter/expectedWidth, 0.0, 1.0)) * trenchDecay * 1.2;
            
            // Intense white water directly behind the engine
            if (distFromCenter < 3.0) {
                foam += trenchDecay * 2.0; 
            }
        }
    }
    
    pos.y += wake;
    
    fragPosition = pos; 
    fragFoam = clamp(foam, 0.0, 1.0); // Pass to fragment shader
    gl_Position = mvp * vec4(pos, 1.0);
}
)";

// GLSL Fragment Shader: Ultra-Realistic Water with Micro-Ripples and Fresnel
const char* waterShaderFS = R"(
#version 330
in vec3 fragPosition;
in float fragFoam;
out vec4 finalColor;

uniform vec4 waterColorUniform;
uniform float time;

// Helper for procedural normal noise
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453123);
}

// Simple 2D value noise
float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

void main()
{
    vec2 p = fragPosition.xz * 0.8;
    float speed = time * 0.5;
    
    float n1 = noise(p + vec2(speed, speed));
    float n2 = noise(p * 2.0 - vec2(speed * 1.5, -speed));
    float n3 = noise(p * 4.0 + vec2(-speed * 2.0, speed * 2.0));
    float ripple = (n1 + n2 * 0.5 + n3 * 0.25) / 1.75;
    
    float height = fragPosition.y;
    
    vec3 deepWater = waterColorUniform.rgb * 0.4;
    vec3 shallowWater = waterColorUniform.rgb * 1.2;
    
    // Add bright cyan color to the wake itself
    shallowWater = mix(shallowWater, vec3(0.0, 0.8, 1.0), fragFoam * 0.8);
    
    float waveMix = clamp((height + 1.0) * 0.5, 0.0, 1.0);
    vec3 baseColor = mix(deepWater, shallowWater, waveMix);
    
    vec3 macroNormal = normalize(vec3(-height * 0.1, 1.0, -height * 0.1));
    
    // Wake disturbs the normal significantly for turbulent water
    vec3 wakePerturb = vec3((noise(p * 10.0 - speed * 15.0) - 0.5) * fragFoam * 2.0, 0.0, (noise(p * 12.0 + speed * 12.0) - 0.5) * fragFoam * 2.0);
    
    vec3 normal = normalize(macroNormal + vec3((ripple - 0.5) * 0.6, 0.0, (ripple - 0.5) * 0.6) + wakePerturb);
    
    vec3 viewPos = vec3(0.0, 15.0, 25.0);
    vec3 viewDir = normalize(viewPos - fragPosition);
    vec3 lightDir = normalize(vec3(0.3, 1.0, -0.6));
    vec3 reflectDir = reflect(-lightDir, normal);
    
    float fresnel = pow(1.0 - max(dot(viewDir, normal), 0.0), 3.0);
    vec3 skyReflection = vec3(0.5, 0.7, 0.9);
    baseColor = mix(baseColor, skyReflection, fresnel * 0.6);
    
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), 128.0);
    vec3 specular = vec3(1.0, 0.9, 0.8) * spec * 1.5;
    
    // Natural ocean foam
    float naturalFoam = smoothstep(0.7, 1.5, height) * noise(p * 8.0 - speed * 4.0);
    
    // Intense wake foam (white water bubbles)
    float wakeFoam = fragFoam * noise(p * 15.0 - speed * 10.0);
    
    float totalFoam = clamp(naturalFoam + wakeFoam, 0.0, 1.0);
    vec3 foamColor = vec3(0.9, 0.95, 1.0) * totalFoam;
    
    finalColor = vec4(baseColor + specular + foamColor, 1.0);
}
)";

int main(void)
{
    // Initialization
    const int screenWidth = 800;
    const int screenHeight = 600;
    
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(screenWidth, screenHeight, "Endless River 3D - Boat Game");

    GameScreen currentScreen = TITLE;

    Camera3D camera = { 0 };
    camera.position = (Vector3){ 0.0f, 8.0f, 15.0f };
    camera.target = (Vector3){ 0.0f, 2.0f, -10.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    float playerX = 0.0f;
    const float playerZ = 0.0f;
    float playerY = 0.0f;        
    float playerVelocityY = 0.0f; 
    float playerRotation = 0.0f; 
    Vector3 playerSize = { 3.0f, 2.0f, 6.0f };
    float playerSpeed = 30.0f;
    const float riverWidth = 50.0f;

    Mesh waterMesh = GenMeshPlane(riverWidth * 2.5f, 400.0f, 60, 120); 
    Model waterModel = LoadModelFromMesh(waterMesh);
    Vector3 waterPos = { 0.0f, 0.0f, -50.0f };

    Model boatModel = LoadModel("boat.obj");
    boatModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    Image particleImg = GenImageGradientRadial(32, 32, 0.3f, WHITE, Fade(WHITE, 0.0f));
    Texture2D particleTex = LoadTextureFromImage(particleImg);
    UnloadImage(particleImg);

    Shader waterShader = LoadShaderFromMemory(waterShaderVS, waterShaderFS);
    int timeLoc = GetShaderLocation(waterShader, "time");
    int colorLoc = GetShaderLocation(waterShader, "waterColorUniform");
    int playerXLoc = GetShaderLocation(waterShader, "playerX");
    int playerZLoc = GetShaderLocation(waterShader, "playerZ");
    waterModel.materials[0].shader = waterShader;

    // Entities
    std::vector<Obstacle> obstacles;
    int maxObstacles = 20;
    for (int i = 0; i < maxObstacles; i++) {
        obstacles.push_back({ {0, 0, 0}, {0, 0, 0}, RED, false, 0.0f, ROCK });
    }
    
    std::vector<Coin> coins;
    int maxCoins = 15;
    for (int i = 0; i < maxCoins; i++) {
        coins.push_back({ {0, 0, 0}, false, 0.0f, 0.0f });
    }
    
    std::vector<Particle> particles(300);
    for (int i = 0; i < 300; i++) particles[i].active = false;

    float spawnTimer = 0.0f;
    float coinSpawnTimer = 0.0f;
    const float obstacleSpawnRate = 0.85f;
    const float coinSpawnRate = 0.65f;

    int score = 0;
    int highScore = 0;
    int coinCount = 0;
    float baseSpeed = 60.0f;
    float speedMultiplier = 1.0f;
    
    Color riverColor = { 20, 100, 180, 255 }; 
    Color bankColor = DARKGREEN;
    Color skyColor = SKYBLUE;
    int currentCityLevel = 0;

    SetTargetFPS(60);
    bool isPaused = false;
    float gameDistance = 0.0f;

    auto startNewRun = [&]() {
        currentScreen = GAMEPLAY;
        isPaused = false;
        score = 0;
        coinCount = 0;
        gameDistance = 0.0f;
        speedMultiplier = 1.0f;
        spawnTimer = 0.0f;
        coinSpawnTimer = 0.0f;
        playerX = 0.0f;
        playerY = 0.0f;
        playerVelocityY = 0.0f;
        playerRotation = 0.0f;
        currentCityLevel = 0;
        riverColor = { 20, 100, 180, 255 };
        bankColor = DARKGREEN;
        skyColor = SKYBLUE;

        for (auto& obstacle : obstacles) obstacle.active = false;
        for (auto& coin : coins) coin.active = false;
        for (auto& particle : particles) particle.active = false;
    };

    // Main game loop
    while (!WindowShouldClose())
    {
        float dt = GetFrameTime();
        float time = GetTime();
        
        switch(currentScreen)
        {
            case TITLE:
            {
                if (IsKeyPressed(KEY_ENTER) || IsGestureDetected(GESTURE_TAP))
                {
                    startNewRun();
                }
            } break;
            case GAMEPLAY:
            {
                Rectangle pauseBtn = { (float)GetScreenWidth() - 140, 20, 120, 40 };
                if (IsKeyPressed(KEY_P)) isPaused = !isPaused;
                if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), pauseBtn)) {
                    isPaused = !isPaused;
                }
                
                if (!isPaused) {
                gameDistance += baseSpeed * speedMultiplier * dt;
                // Jumping Mechanic
                bool justLanded = false;
                if (IsKeyPressed(KEY_SPACE) && playerY <= 0.01f) {
                    playerVelocityY = 25.0f; // Initial jump strength
                }
                
                playerY += playerVelocityY * dt;
                playerVelocityY -= 65.0f * dt; // Gravity
                
                // Floor clamping & Splash logic
                if (playerY < 0.0f) {
                    if (playerVelocityY < -10.0f) justLanded = true; // Hard landing splash
                    playerY = 0.0f;
                    playerVelocityY = 0.0f;
                }

                // Movement X (Left/Right)
                float targetRotation = 0.0f;
                if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) {
                    playerX += playerSpeed * dt;
                    targetRotation = -20.0f; // Tilt right
                }
                else if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) {
                    playerX -= playerSpeed * dt;
                    targetRotation = 20.0f; // Tilt left
                }
                
                // Smooth rotation towards target
                playerRotation += (targetRotation - playerRotation) * 10.0f * dt;
                
                // Screen boundaries
                if (playerX <= -riverWidth + playerSize.x/2) playerX = -riverWidth + playerSize.x/2;
                if (playerX >= riverWidth - playerSize.x/2) playerX = riverWidth - playerSize.x/2;

                // Camera strictly follows the boat (Third-Person Driving Perspective)
                camera.position.x = playerX;
                camera.position.y = playerY + 4.0f; // Lowered slightly to feel more like driving
                camera.position.z = 12.0f; // Stick closely behind the boat
                
                camera.target.x = playerX;
                camera.target.y = playerY + 1.0f; // Look straight ahead at the boat's level
                camera.target.z = -20.0f; // Look far ahead into the distance

                // Send Time, Color, and Player Position to the GPU Shader
                SetShaderValue(waterShader, timeLoc, &time, SHADER_UNIFORM_FLOAT);
                Vector4 wc = { riverColor.r/255.0f, riverColor.g/255.0f, riverColor.b/255.0f, riverColor.a/255.0f };
                SetShaderValue(waterShader, colorLoc, &wc, SHADER_UNIFORM_VEC4);
                SetShaderValue(waterShader, playerXLoc, &playerX, SHADER_UNIFORM_FLOAT);
                SetShaderValue(waterShader, playerZLoc, &playerZ, SHADER_UNIFORM_FLOAT);

                // Particles: Engine Wake & Splashes
                int particlesToSpawn = 0;
                if (playerY <= 0.1f) particlesToSpawn = 2; // Normal engine wake
                if (justLanded) particlesToSpawn = 50;     // Huge splash on landing
                
                for (int i = 0; i < particlesToSpawn; i++) {
                    for (auto& p : particles) {
                        if (!p.active) {
                            p.active = true;
                            if (justLanded) {
                                p.position = { playerX + GetRandomValue(-30, 30)*0.1f, 0.0f, playerZ + GetRandomValue(-20, 20)*0.1f };
                                p.velocity = { GetRandomValue(-20, 20)*0.1f, GetRandomValue(10, 40)*0.1f, GetRandomValue(-10, 30)*0.1f };
                            } else {
                                p.position = { playerX + GetRandomValue(-15, 15)*0.1f, 0.0f, playerZ + 3.0f };
                                p.velocity = { GetRandomValue(-10, 10)*0.1f, GetRandomValue(5, 20)*0.1f, GetRandomValue(15, 30)*0.1f };
                            }
                            p.life = 1.0f;
                            p.size = (float)GetRandomValue(3, 10) * 0.1f;
                            break;
                        }
                    }
                }
                
                for (auto& p : particles) {
                    if (p.active) {
                        p.position.x += p.velocity.x * dt;
                        p.position.y += p.velocity.y * dt;
                        p.position.z += p.velocity.z * dt;
                        p.velocity.y -= 25.0f * dt; // Gravity
                        
                        if (p.position.y < 0.0f) {
                            p.position.y = 0.0f;
                            p.velocity.x *= 0.8f;
                            p.velocity.z *= 0.8f;
                        }
                        
                        p.life -= dt * 1.5f;
                        if (p.life <= 0.0f) p.active = false;
                    }
                }

                // Spawn obstacles
                spawnTimer += dt;
                if (spawnTimer >= obstacleSpawnRate / speedMultiplier) {
                    spawnTimer = 0.0f;
                    for (int i = 0; i < maxObstacles; i++) {
                        if (!obstacles[i].active) {
                            obstacles[i].active = true;
                            obstacles[i].type = (ObstacleType)GetRandomValue(0, 2);
                            
                            float w, h, l;
                            if (obstacles[i].type == LOG) {
                                w = (float)GetRandomValue(6, 12);
                                h = 1.5f;
                                l = 2.0f;
                                obstacles[i].color = DARKBROWN;
                            } else if (obstacles[i].type == BUOY) {
                                w = 3.0f;
                                h = 6.0f;
                                l = 3.0f;
                                obstacles[i].color = (GetRandomValue(0, 1) == 0) ? RED : GREEN;
                            } else { 
                                w = (float)GetRandomValue(4, 7);
                                h = (float)GetRandomValue(2, 5);
                                l = (float)GetRandomValue(4, 7);
                                obstacles[i].color = DARKGRAY;
                            }
                            
                            // Keep hazards in sensible lanes, leaving time to react as
                            // the river gets faster.
                            const float lanes[] = { -36.0f, -18.0f, 0.0f, 18.0f, 36.0f };
                            float startX = lanes[GetRandomValue(0, 4)];
                            obstacles[i].position = { startX, 0.0f, -180.0f };
                            obstacles[i].size = { w, h, l };
                            obstacles[i].speedZ = baseSpeed + (float)GetRandomValue(-8, 8);
                            break;
                        }
                    }
                }
                
                // Spawn coins
                coinSpawnTimer += dt;
                if (coinSpawnTimer >= coinSpawnRate / speedMultiplier) {
                    coinSpawnTimer = 0.0f;
                    for (int i = 0; i < maxCoins; i++) {
                        if (!coins[i].active) {
                            coins[i].active = true;
                            const float lanes[] = { -36.0f, -18.0f, 0.0f, 18.0f, 36.0f };
                            float startX = lanes[GetRandomValue(0, 4)];
                            float startY = (GetRandomValue(0, 1) == 0) ? 1.5f : 6.5f;
                            coins[i].position = { startX, startY, -180.0f };
                            coins[i].speedZ = baseSpeed;
                            coins[i].rotation = (float)GetRandomValue(0, 360);
                            break;
                        }
                    }
                }

                // Player Bounding Box
                BoundingBox playerBounds = {
                    { playerX - playerSize.x/2, playerY, playerZ - playerSize.z/2 },
                    { playerX + playerSize.x/2, playerY + playerSize.y, playerZ + playerSize.z/2 }
                };

                // Update obstacles
                for (int i = 0; i < maxObstacles; i++) {
                    if (obstacles[i].active) {
                        obstacles[i].position.z += obstacles[i].speedZ * speedMultiplier * dt;
                        
                        obstacles[i].position.y = 0.0f;
                        if (obstacles[i].type == BUOY) obstacles[i].position.y = 0.5f;
                        
                        BoundingBox obsBounds = {
                            { obstacles[i].position.x - obstacles[i].size.x/2, 0.0f, obstacles[i].position.z - obstacles[i].size.z/2 },
                            { obstacles[i].position.x + obstacles[i].size.x/2, obstacles[i].size.y, obstacles[i].position.z + obstacles[i].size.z/2 }
                        };

                        if (CheckCollisionBoxes(playerBounds, obsBounds)) {
                            currentScreen = ENDING;
                            if (score > highScore) highScore = score;
                        }
                        
                        if (obstacles[i].position.z > playerZ + 40.0f) {
                            obstacles[i].active = false;
                        }
                    }
                }
                
                // Update coins
                for (int i = 0; i < maxCoins; i++) {
                    if (coins[i].active) {
                        coins[i].position.z += coins[i].speedZ * speedMultiplier * dt;
                        coins[i].rotation += 180.0f * dt; 
                        
                        BoundingBox coinBounds = {
                            { coins[i].position.x - 1.5f, coins[i].position.y - 1.5f, coins[i].position.z - 1.5f },
                            { coins[i].position.x + 1.5f, coins[i].position.y + 1.5f, coins[i].position.z + 1.5f }
                        };

                        if (CheckCollisionBoxes(playerBounds, coinBounds)) {
                            coinCount++;
                            coins[i].active = false;
                        }
                        
                        if (coins[i].position.z > playerZ + 40.0f) {
                            coins[i].active = false;
                        }
                    }
                }

                score = (int)(gameDistance / 10.0f) + (coinCount * 100);
                // A gentle, capped ramp keeps late runs exciting without turning
                // the spawning cadence into an unavoidable wall of obstacles.
                speedMultiplier = 1.0f + Clamp(gameDistance / 5500.0f, 0.0f, 1.15f);
                
                currentCityLevel = score / 500;
                if (currentCityLevel % 3 == 0) {
                    riverColor = { 20, 100, 180, 255 };
                    bankColor = DARKGREEN;
                    skyColor = SKYBLUE;
                } else if (currentCityLevel % 3 == 1) {
                    riverColor = { 10, 30, 80, 255 };
                    bankColor = GRAY;
                    skyColor = {40, 40, 60, 255};
                } else {
                    riverColor = { 30, 120, 160, 255 };
                    bankColor = ORANGE;
                    skyColor = {250, 200, 150, 255};
                }
                } // End if (!isPaused)

            } break;
            case ENDING:
            {
                if (IsKeyPressed(KEY_ENTER) || IsGestureDetected(GESTURE_TAP))
                {
                    startNewRun();
                }
            } break;
            default: break;
        }

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

            ClearBackground(skyColor);

            switch(currentScreen)
            {
                case TITLE:
                {
                    int sw = GetScreenWidth();
                    int sh = GetScreenHeight();
                    DrawRectangleGradientV(0, 0, sw, sh, (Color){ 18, 87, 157, 255 }, (Color){ 4, 20, 55, 255 });
                    DrawCircle(sw/2, sh/2 - 175, 90, Fade(SKYBLUE, 0.18f));
                    DrawText("ENDLESS", sw/2 - MeasureText("ENDLESS", 54)/2, sh/2 - 190, 54, RAYWHITE);
                    DrawText("RIVER", sw/2 - MeasureText("RIVER", 54)/2, sh/2 - 130, 54, GOLD);

                    const char* prompt = "PRESS ENTER TO LAUNCH";
                    DrawRectangle(sw/2 - 175, sh/2 - 45, 350, 54, Fade(BLACK, 0.28f));
                    DrawRectangleLines(sw/2 - 175, sh/2 - 45, 350, 54, Fade(RAYWHITE, 0.45f));
                    DrawText(prompt, sw/2 - MeasureText(prompt, 23)/2, sh/2 - 30, 23, RAYWHITE);

                    DrawText("STEER", sw/2 - 170, sh/2 + 55, 20, SKYBLUE);
                    DrawText("A / D  or  LEFT / RIGHT", sw/2 - 170, sh/2 + 82, 18, RAYWHITE);
                    DrawText("JUMP", sw/2 + 40, sh/2 + 55, 20, SKYBLUE);
                    DrawText("SPACE over logs", sw/2 + 40, sh/2 + 82, 18, RAYWHITE);
                    DrawText("Collect gold coins. Avoid rocks and buoys.", sw/2 - MeasureText("Collect gold coins. Avoid rocks and buoys.", 18)/2, sh/2 + 132, 18, Fade(RAYWHITE, 0.8f));

                    if (highScore > 0) {
                        const char* best = TextFormat("BEST RUN  %i", highScore);
                        DrawText(best, sw/2 - MeasureText(best, 20)/2, sh - 55, 20, GOLD);
                    }
                } break;
                case GAMEPLAY:
                {
                    int sw = GetScreenWidth();
                    int sh = GetScreenHeight();
                    DrawRectangleGradientV(0, 0, sw, sh, Fade(skyColor, 0.9f), Fade(WHITE, 0.3f));
                    BeginMode3D(camera);
                    
                        DrawModel(waterModel, waterPos, 1.0f, WHITE); 
                        
                        // Draw Banks
                        DrawCube((Vector3){ -riverWidth - 25.0f, 2.0f, -50.0f }, 50.0f, 4.0f, 400.0f, bankColor);
                        DrawCube((Vector3){ riverWidth + 25.0f, 2.0f, -50.0f }, 50.0f, 4.0f, 400.0f, bankColor);
                        
                        // Draw Trees
                        float offsetZ = (float)fmod(gameDistance, 20.0);
                        for (int i = 0; i < 20; i++) {
                            float zPos = playerZ - 250.0f + i * 20.0f + offsetZ;
                            
                            DrawCylinder((Vector3){ -riverWidth - 15.0f, 2.0f, zPos }, 1.0f, 1.0f, 6.0f, 8, DARKBROWN);
                            DrawCylinder((Vector3){ -riverWidth - 15.0f, 8.0f, zPos }, 0.0f, 5.0f, 10.0f, 8, DARKGREEN);
                            DrawCylinder((Vector3){ -riverWidth - 15.0f, 14.0f, zPos }, 0.0f, 3.5f, 8.0f, 8, GREEN);
                            
                            DrawCylinder((Vector3){ riverWidth + 15.0f, 2.0f, zPos }, 1.0f, 1.0f, 6.0f, 8, DARKBROWN);
                            DrawCylinder((Vector3){ riverWidth + 15.0f, 8.0f, zPos }, 0.0f, 5.0f, 10.0f, 8, DARKGREEN);
                            DrawCylinder((Vector3){ riverWidth + 15.0f, 14.0f, zPos }, 0.0f, 3.5f, 8.0f, 8, GREEN);
                        }
                        
                        // Draw Water Particles (Engine Wake & Splashes)
                        rlDisableDepthMask(); // Disable depth write for transparent particles
                        for (const auto& p : particles) {
                            if (p.active) {
                                DrawBillboard(camera, particleTex, p.position, p.size * 2.5f, Fade(WHITE, p.life * 0.8f));
                            }
                        }
                        rlEnableDepthMask();
                        
                        // === DRAW PLAYER SHADOW ===
                        DrawCircle3D((Vector3){playerX, 0.1f, playerZ}, playerSize.x * 0.8f, (Vector3){1,0,0}, 90.0f, Fade(BLACK, 0.5f));

                        // === DRAW PLAYER ===
                        float visualY = playerY;
                        float pitch = 5.0f; // Default planing pitch (nose slightly up)
                        
                        if (playerY <= 0.01f && playerVelocityY <= 0.0f) {
                            // Realistic buoyancy bobbing on the water surface
                            visualY += sin(GetTime() * 4.0f) * 0.15f; 
                        } else {
                            // Airborne pitch adjustment
                            if (playerVelocityY > 0.0f) pitch = 15.0f; // Nose high during ascent
                            else pitch = -10.0f; // Nose down during descent
                        }

                        rlPushMatrix();
                            rlTranslatef(playerX, visualY, playerZ);
                            rlRotatef(playerRotation, 0.0f, 1.0f, 0.0f); // Apply steering tilt (yaw)
                            rlRotatef(-playerRotation * 0.3f, 0.0f, 0.0f, 1.0f); // Apply banking roll
                            rlRotatef(pitch, 1.0f, 0.0f, 0.0f); // Apply realistic pitch
                            
                            // Draw realistic 3D model
                            rlTranslatef(0, 0.4f, 0); // Adjust height so water isn't inside
                            DrawModelEx(boatModel, Vector3Zero(), (Vector3){0, 1, 0}, 180.0f, (Vector3){1.2f, 1.2f, 1.2f}, RED);
                        rlPopMatrix();

                        // === DRAW COINS ===
                        for (int i = 0; i < maxCoins; i++) {
                            if (coins[i].active) {
                                // Draw shadow
                                float shadowRadius = (coins[i].position.y > 3.0f) ? 0.8f : 1.3f;
                                DrawCircle3D((Vector3){coins[i].position.x, 0.1f, coins[i].position.z}, shadowRadius, (Vector3){1, 0, 0}, 90.0f, Fade(BLACK, 0.5f));

                                rlPushMatrix();
                                    rlTranslatef(coins[i].position.x, coins[i].position.y, coins[i].position.z);
                                    rlRotatef(coins[i].rotation, 0.0f, 1.0f, 0.0f); // Spin on Y axis
                                    rlRotatef(90.0f, 1.0f, 0.0f, 0.0f); // Stand upright
                                    DrawCylinder(Vector3Zero(), 1.5f, 1.5f, 0.4f, 16, GOLD);
                                    DrawCylinderWires(Vector3Zero(), 1.5f, 1.5f, 0.4f, 16, ORANGE);
                                rlPopMatrix();
                            }
                        }

                        // === DRAW OBSTACLES ===
                        for (int i = 0; i < maxObstacles; i++) {
                            if (obstacles[i].active) {
                                rlPushMatrix();
                                    rlTranslatef(obstacles[i].position.x, obstacles[i].position.y, obstacles[i].position.z);
                                    
                                    if (obstacles[i].type == LOG) {
                                        DrawCube(Vector3Zero(), obstacles[i].size.x, obstacles[i].size.y, obstacles[i].size.z, obstacles[i].color);
                                        DrawCubeWires(Vector3Zero(), obstacles[i].size.x, obstacles[i].size.y, obstacles[i].size.z, BLACK);
                                    } 
                                    else if (obstacles[i].type == BUOY) {
                                        DrawCylinder(Vector3Zero(), obstacles[i].size.x/2.0f, obstacles[i].size.x/2.0f, obstacles[i].size.y * 0.7f, 12, obstacles[i].color);
                                        DrawSphere((Vector3){0, obstacles[i].size.y * 0.7f + 0.5f, 0}, obstacles[i].size.x/2.2f, WHITE);
                                    } 
                                    else { // ROCK
                                        DrawSphere(Vector3Zero(), obstacles[i].size.x/2.0f, obstacles[i].color);
                                        DrawSphere((Vector3){1.0f, 0.0f, 1.0f}, obstacles[i].size.x/2.5f, GRAY);
                                        DrawSphere((Vector3){-1.0f, 0.5f, -1.0f}, obstacles[i].size.x/2.8f, LIGHTGRAY);
                                    }
                                rlPopMatrix();
                            }
                        }

                    EndMode3D();

                    // UI Overlay
                    DrawRectangle(10, 10, 200, 140, Fade(BLACK, 0.6f));
                    DrawText(TextFormat("SCORE: %04i", score), 20, 20, 30, WHITE);
                    DrawText(TextFormat("HI-SCORE: %04i", highScore), 20, 60, 20, GOLD);
                    DrawText(TextFormat("COINS: %02i", coinCount), 20, 90, 20, YELLOW);
                    DrawText(TextFormat("CITY TIER: %i", currentCityLevel + 1), 20, 120, 20, LIGHTGRAY);
                    
                    // Pause UI
                    Rectangle pauseBtn = { (float)GetScreenWidth() - 140, 20, 120, 40 };
                    DrawRectangleRec(pauseBtn, isPaused ? RED : Fade(BLACK, 0.6f));
                    DrawText(isPaused ? "RESUME (P)" : "PAUSE (P)", pauseBtn.x + 10, pauseBtn.y + 10, 20, WHITE);
                    if (isPaused) {
                        DrawText("PAUSED", GetScreenWidth() / 2 - MeasureText("PAUSED", 60) / 2, GetScreenHeight() / 2 - 30, 60, WHITE);
                    }
                    
                } break;
                case ENDING:
                {
                    int sw = GetScreenWidth();
                    int sh = GetScreenHeight();
                    DrawRectangleGradientV(0, 0, sw, sh, (Color){ 120, 25, 32, 255 }, (Color){ 28, 8, 18, 255 });
                    DrawText("RIVER RUN ENDED", sw/2 - MeasureText("RIVER RUN ENDED", 52)/2, sh/2 - 125, 52, RAYWHITE);
                    DrawText(TextFormat("SCORE  %i", score), sw/2 - MeasureText(TextFormat("SCORE  %i", score), 32)/2, sh/2 - 35, 32, WHITE);
                    DrawText(TextFormat("BEST  %i", highScore), sw/2 - MeasureText(TextFormat("BEST  %i", highScore), 26)/2, sh/2 + 15, 26, GOLD);
                    DrawText(TextFormat("COINS COLLECTED  %i", coinCount), sw/2 - MeasureText(TextFormat("COINS COLLECTED  %i", coinCount), 20)/2, sh/2 + 60, 20, Fade(RAYWHITE, 0.85f));
                    DrawText("PRESS ENTER TO TRY AGAIN", sw/2 - MeasureText("PRESS ENTER TO TRY AGAIN", 22)/2, sh/2 + 145, 22, RAYWHITE);
                } break;
                default: break;
            }

        EndDrawing();
        //----------------------------------------------------------------------------------
    }

    UnloadShader(waterShader);
    UnloadModel(waterModel);
    UnloadModel(boatModel);
    UnloadTexture(particleTex);
    CloseWindow();

    return 0;
}
