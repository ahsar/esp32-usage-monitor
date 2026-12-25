#pragma once
// Pure-logic Cyber Aquarium simulation engine (zero hardware / Arduino deps).
// Runs in canvas coordinates (368x448) at fixed or variable dtMs and is
// host-tested under `pio test -e native`.
#include <stdint.h>

constexpr float AQUA_W         = 368.0f;
constexpr float AQUA_H         = 448.0f;
constexpr float AQUA_SURFACE_Y = 30.0f;
constexpr float AQUA_FLOOR_Y   = 416.0f;

constexpr int AQUA_MAX_FISH     = 5;
constexpr int AQUA_MAX_JELLY    = 2;
constexpr int AQUA_MAX_PLANKTON = 24;
constexpr int AQUA_MAX_BUBBLES  = 18;
constexpr int AQUA_MAX_FOOD     = 14;
constexpr int AQUA_MAX_RIPPLES  = 8;
constexpr int AQUA_MAX_SPARKLES = 16;

enum AquariumSpecies : uint8_t {
  AQUA_NEON_TETRA = 0,
  AQUA_BLUE_TANG  = 1,
  AQUA_CLOWNFISH  = 2,
  AQUA_PUFFER     = 3,
};

struct AquariumEnv {
  bool     timeValid      = false;
  int      hour           = 14;   // 0..23
  int      minute         = 0;    // 0..59
  bool     moonValid      = false;
  int      moonIllumPct   = 0;    // 0..100
  bool     raining        = false;
  bool     agentRunning   = false;
  bool     agentWaiting   = false;
  uint32_t agentDoneCount = 0;    // increments on agent completion -> golden food
};

struct AquariumLighting {
  float dayFactor   = 1.0f;   // 0..1
  float duskFactor  = 0.0f;   // 0..1
  float nightFactor = 0.0f;   // 0..1
  float bioGlow     = 1.0f;   // 1.0 day .. 1.8 deep night
  float moonBeam    = 0.0f;   // 0..1 full-moon light shaft
  float swimPace    = 1.0f;   // speed multiplier (slower at night, livelier when active)
};

struct AquariumFish {
  AquariumSpecies species;
  float x, y;
  float vx, vy;
  float targetX, targetY;
  float phase;        // tail-wave oscillation phase (radians)
  float baseSpeed;    // px/s
  float pitch;        // subtle vertical tilt
  float scale;        // 0.85..1.15
  float puff;         // 0..1 (pufferfish startle/excitement)
  float wanderTimer;  // seconds until next waypoint pick
  bool  facingRight;
};

struct AquariumJelly {
  float x, y;
  float vx, vy;
  float pulsePhase;   // bell contraction cycle (radians)
  float tentPhase;    // trailing tentacle wave phase
  float scale;        // 0.72..1.05
};

struct AquariumManta {
  bool  active;
  float x, y;
  float vx;
  float wavePhase;
  float cooldown;     // seconds until next distant pass
};

struct AquariumPlankton {
  float   x, y;
  float   vx, vy;
  float   phase;
  uint8_t depth;      // 0 = far, 1 = mid, 2 = near
};

struct AquariumBubble {
  bool  active;
  bool  agentData;    // cyan data-stream bubble when agent is running
  float x, y;
  float vy;
  float r;
  float wobblePhase;
};

struct AquariumFood {
  bool  active;
  bool  golden;       // golden glowing celebration food (agent done)
  float x, y;
  float vy;
  float driftPhase;
  float age;
};

struct AquariumRipple {
  bool  active;
  float x, y;
  float r;
  float maxR;
  float alpha;
};

struct AquariumSparkle {
  bool  active;
  bool  golden;
  float x, y;
  float vx, vy;
  float life;         // 1.0 -> 0.0
};

struct AquariumState {
  uint32_t rng;
  uint32_t lastAgentDone;
  float    timeSec;
  float    rainAccum;
  float    bubbleAccum;
  float    agentBubbleAccum;
  float    waitingPulse;      // 0..1 amber breathing level
  AquariumLighting lighting;

  AquariumFish     fish[AQUA_MAX_FISH];
  AquariumJelly    jelly[AQUA_MAX_JELLY];
  AquariumManta    manta;
  AquariumPlankton plankton[AQUA_MAX_PLANKTON];
  AquariumBubble   bubbles[AQUA_MAX_BUBBLES];
  AquariumFood     food[AQUA_MAX_FOOD];
  AquariumRipple   ripples[AQUA_MAX_RIPPLES];
  AquariumSparkle  sparkles[AQUA_MAX_SPARKLES];
};

// Pure lighting computation from real clock / moon / agent state.
AquariumLighting aquariumComputeLighting(const AquariumEnv& env);

// Initialize tank with a balanced, curated cast of 5 hero fish + 2 jellyfish.
void aquariumInit(AquariumState& s, uint32_t seed = 0xC7B3A91u);

// Advance simulation by dtMs (clamped internally to avoid huge jumps after
// switching pages).
void aquariumStep(AquariumState& s, uint32_t dtMs, const AquariumEnv& env);

// Drop `count` glowing food pellets from the surface (e.g. Key1 or agent done).
void aquariumDropFood(AquariumState& s, int count, bool golden);

// Interactive tap/startle at canvas coordinates (x, y).
void aquariumTap(AquariumState& s, float x, float y);
