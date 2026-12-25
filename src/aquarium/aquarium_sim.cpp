#include "aquarium/aquarium_sim.h"
#include <math.h>
#include <string.h>

namespace {

constexpr float PI_F = 3.14159265f;
constexpr float TAU_F = 6.28318530f;

float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

// Fast deterministic xorshift32 PRNG (portable across ESP32 and native host).
uint32_t nextRng(uint32_t& state) {
  uint32_t x = state ? state : 0xA341316Cu;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  state = x;
  return x;
}

float rand01(uint32_t& state) {
  return (float)(nextRng(state) & 0x00FFFFFFu) / 16777216.0f;
}

float randRange(uint32_t& state, float lo, float hi) {
  return lo + (hi - lo) * rand01(state);
}

void spawnRipple(AquariumState& s, float x, float y, float maxR) {
  int slot = -1;
  float lowestAlpha = 2.0f;
  for (int i = 0; i < AQUA_MAX_RIPPLES; i++) {
    if (!s.ripples[i].active) { slot = i; break; }
    if (s.ripples[i].alpha < lowestAlpha) {
      lowestAlpha = s.ripples[i].alpha;
      slot = i;
    }
  }
  if (slot < 0) return;
  AquariumRipple& r = s.ripples[slot];
  r.active = true;
  r.x = clampf(x, 24.0f, AQUA_W - 24.0f);
  r.y = y;
  r.r = 2.0f;
  r.maxR = maxR;
  r.alpha = 1.0f;
}

void spawnBubble(AquariumState& s, float x, float y, bool agentData) {
  for (int i = 0; i < AQUA_MAX_BUBBLES; i++) {
    if (!s.bubbles[i].active) {
      AquariumBubble& b = s.bubbles[i];
      b.active = true;
      b.agentData = agentData;
      b.x = clampf(x, 18.0f, AQUA_W - 18.0f);
      b.y = y;
      b.vy = agentData ? -randRange(s.rng, 42.0f, 68.0f)
                       : -randRange(s.rng, 22.0f, 44.0f);
      b.r = agentData ? randRange(s.rng, 2.2f, 4.2f)
                      : randRange(s.rng, 1.8f, 4.5f);
      b.wobblePhase = randRange(s.rng, 0.0f, TAU_F);
      return;
    }
  }
}

void spawnSparkles(AquariumState& s, float x, float y, bool golden, int count) {
  int spawned = 0;
  for (int i = 0; i < AQUA_MAX_SPARKLES && spawned < count; i++) {
    if (!s.sparkles[i].active) {
      AquariumSparkle& sp = s.sparkles[i];
      float ang = randRange(s.rng, 0.0f, TAU_F);
      float spd = randRange(s.rng, 18.0f, 52.0f);
      sp.active = true;
      sp.golden = golden;
      sp.x = x;
      sp.y = y;
      sp.vx = cosf(ang) * spd;
      sp.vy = sinf(ang) * spd - 8.0f;
      sp.life = 1.0f;
      spawned++;
    }
  }
}

void pickFishTarget(AquariumState& s, AquariumFish& f, bool nightRest) {
  // Keep comfortable horizontal margins so fish turn smoothly inside the tank.
  f.targetX = randRange(s.rng, 52.0f, AQUA_W - 52.0f);
  if (nightRest) {
    // At deep night fish drift calmly lower in the water column.
    f.targetY = randRange(s.rng, 240.0f, 368.0f);
    f.wanderTimer = randRange(s.rng, 4.5f, 8.5f);
  } else {
    float minY = (f.species == AQUA_NEON_TETRA) ? 90.0f : 115.0f;
    float maxY = (f.species == AQUA_PUFFER) ? 355.0f : 335.0f;
    f.targetY = randRange(s.rng, minY, maxY);
    f.wanderTimer = randRange(s.rng, 2.8f, 6.2f);
  }
}

}  // namespace

AquariumLighting aquariumComputeLighting(const AquariumEnv& env) {
  AquariumLighting l;
  // Default to pleasant tropical afternoon when RTC/NTP is not yet valid.
  float h = env.timeValid
                ? (float)clampf((float)env.hour, 0.0f, 23.0f) +
                  (float)clampf((float)env.minute, 0.0f, 59.0f) / 60.0f
                : 14.0f;

  // Smooth diurnal curve:
  //   06:00..08:30 dawn (duskFactor warm glow)
  //   08:30..17:00 tropical bright day
  //   17:00..19:30 warm golden-violet dusk
  //   19:30..06:00 deep-sea bioluminescent night
  if (h >= 8.5f && h < 17.0f) {
    l.dayFactor = 1.0f;
    l.duskFactor = 0.0f;
    l.nightFactor = 0.0f;
  } else if (h >= 17.0f && h < 19.5f) {
    float t = (h - 17.0f) / 2.5f;  // 0 -> 1
    l.duskFactor = sinf(t * PI_F);
    l.dayFactor = clampf(1.0f - t * 1.4f, 0.0f, 1.0f);
    l.nightFactor = clampf((t - 0.35f) / 0.65f, 0.0f, 1.0f);
  } else if (h >= 6.0f && h < 8.5f) {
    float t = (h - 6.0f) / 2.5f;   // 0 -> 1
    l.duskFactor = sinf(t * PI_F) * 0.85f;
    l.nightFactor = clampf(1.0f - t * 1.4f, 0.0f, 1.0f);
    l.dayFactor = clampf((t - 0.35f) / 0.65f, 0.0f, 1.0f);
  } else {
    l.dayFactor = 0.0f;
    l.duskFactor = 0.0f;
    l.nightFactor = 1.0f;
  }

  l.bioGlow = 1.0f + 0.75f * l.nightFactor + 0.25f * l.duskFactor;

  if (env.moonValid && env.moonIllumPct >= 75 && l.nightFactor > 0.2f) {
    float illum = clampf((float)(env.moonIllumPct - 75) / 25.0f, 0.0f, 1.0f);
    l.moonBeam = (0.35f + 0.65f * illum) * l.nightFactor;
  } else {
    l.moonBeam = 0.0f;
  }

  l.swimPace = 1.0f - 0.42f * l.nightFactor;
  if (env.agentRunning) l.swimPace *= 1.28f;
  if (env.agentWaiting) l.swimPace *= 1.10f;
  return l;
}

void aquariumInit(AquariumState& s, uint32_t seed) {
  memset(&s, 0, sizeof(s));
  s.rng = seed ? seed : 0xC7B3A91u;
  s.lighting = aquariumComputeLighting(AquariumEnv{});

  // Curated 5-fish cast: vibrant, varied silhouettes, never cluttered.
  const AquariumSpecies species[AQUA_MAX_FISH] = {
      AQUA_NEON_TETRA,
      AQUA_NEON_TETRA,
      AQUA_BLUE_TANG,
      AQUA_CLOWNFISH,
      AQUA_PUFFER,
  };
  const float baseSpeeds[AQUA_MAX_FISH] = { 46.0f, 43.0f, 38.0f, 34.0f, 26.0f };
  const float scales[AQUA_MAX_FISH]     = { 0.96f, 0.86f, 1.02f, 0.96f, 0.92f };
  const float startX[AQUA_MAX_FISH]     = { 115.0f, 152.0f, 255.0f, 125.0f, 240.0f };
  const float startY[AQUA_MAX_FISH]     = { 145.0f, 168.0f, 225.0f, 295.0f, 338.0f };

  for (int i = 0; i < AQUA_MAX_FISH; i++) {
    AquariumFish& f = s.fish[i];
    f.species = species[i];
    f.x = startX[i];
    f.y = startY[i];
    f.facingRight = (i % 2 == 0);
    f.vx = f.facingRight ? baseSpeeds[i] * 0.6f : -baseSpeeds[i] * 0.6f;
    f.vy = 0.0f;
    f.baseSpeed = baseSpeeds[i];
    f.scale = scales[i];
    f.phase = randRange(s.rng, 0.0f, TAU_F);
    f.pitch = 0.0f;
    f.puff = 0.0f;
    pickFishTarget(s, f, false);
  }

  // Two bioluminescent jellyfish drifting gracefully in the upper/mid column.
  s.jelly[0].x = 278.0f;
  s.jelly[0].y = 148.0f;
  s.jelly[0].vx = -4.0f;
  s.jelly[0].vy = -6.0f;
  s.jelly[0].pulsePhase = 0.4f;
  s.jelly[0].tentPhase = 0.0f;
  s.jelly[0].scale = 1.0f;

  s.jelly[1].x = 84.0f;
  s.jelly[1].y = 212.0f;
  s.jelly[1].vx = 3.5f;
  s.jelly[1].vy = -4.0f;
  s.jelly[1].pulsePhase = 3.5f;
  s.jelly[1].tentPhase = 2.1f;
  s.jelly[1].scale = 0.72f;

  // Distant manta ray silhouette: first pass after 12 seconds.
  s.manta.active = false;
  s.manta.cooldown = 12.0f;
  s.manta.wavePhase = 0.0f;

  // Floating bioluminescent plankton across 3 depth layers.
  for (int i = 0; i < AQUA_MAX_PLANKTON; i++) {
    AquariumPlankton& p = s.plankton[i];
    p.depth = (uint8_t)(i % 3);
    p.x = randRange(s.rng, 10.0f, AQUA_W - 10.0f);
    p.y = randRange(s.rng, AQUA_SURFACE_Y + 14.0f, AQUA_FLOOR_Y - 12.0f);
    float spd = 3.5f + 2.5f * (float)p.depth;
    p.vx = randRange(s.rng, -spd, spd);
    p.vy = randRange(s.rng, -spd * 0.5f, spd * 0.4f);
    p.phase = randRange(s.rng, 0.0f, TAU_F);
  }

  // Seed a few initial bubbles so the first frame already feels alive.
  for (int i = 0; i < 5; i++) {
    spawnBubble(s, randRange(s.rng, 36.0f, AQUA_W - 36.0f),
                randRange(s.rng, 120.0f, AQUA_FLOOR_Y - 10.0f), false);
  }
}

void aquariumDropFood(AquariumState& s, int count, bool golden) {
  if (count <= 0) return;
  int dropped = 0;
  for (int i = 0; i < AQUA_MAX_FOOD && dropped < count; i++) {
    if (!s.food[i].active) {
      AquariumFood& f = s.food[i];
      f.active = true;
      f.golden = golden;
      f.x = randRange(s.rng, 68.0f, AQUA_W - 68.0f);
      f.y = AQUA_SURFACE_Y + randRange(s.rng, 2.0f, 14.0f);
      f.vy = randRange(s.rng, 16.0f, 26.0f);
      f.driftPhase = randRange(s.rng, 0.0f, TAU_F);
      f.age = 0.0f;
      if (dropped < 3) spawnRipple(s, f.x, AQUA_SURFACE_Y, 26.0f);
      dropped++;
    }
  }
}

void aquariumTap(AquariumState& s, float x, float y) {
  spawnRipple(s, x, clampf(y, AQUA_SURFACE_Y, AQUA_FLOOR_Y - 20.0f), 38.0f);
  for (int i = 0; i < AQUA_MAX_FISH; i++) {
    AquariumFish& f = s.fish[i];
    float dx = f.x - x;
    float dy = f.y - y;
    float d = sqrtf(dx * dx + dy * dy);
    if (f.species == AQUA_PUFFER && d < 120.0f) {
      f.puff = 1.0f;
    }
    if (d < 110.0f && d > 1.0f) {
      f.vx += (dx / d) * 48.0f;
      f.vy += (dy / d) * 32.0f;
      f.targetX = clampf(f.x + (dx / d) * 90.0f, 48.0f, AQUA_W - 48.0f);
      f.targetY = clampf(f.y + (dy / d) * 60.0f, 95.0f, 340.0f);
    }
  }
}

void aquariumStep(AquariumState& s, uint32_t dtMs, const AquariumEnv& env) {
  // Clamp dt so returning to the aquarium page after minutes away never jumps.
  if (dtMs > 100) dtMs = 100;
  if (dtMs == 0) return;
  const float dt = (float)dtMs * 0.001f;
  s.timeSec += dt;

  // Detect agent completion edge -> drop golden celebration food!
  if (env.agentDoneCount != s.lastAgentDone) {
    if (env.agentDoneCount > s.lastAgentDone) {
      aquariumDropFood(s, 7, /*golden=*/true);
    }
    s.lastAgentDone = env.agentDoneCount;
  }

  s.lighting = aquariumComputeLighting(env);
  const bool nightRest = s.lighting.nightFactor > 0.65f && !env.agentRunning;

  // Smooth amber breathing pulse while agent is waiting.
  float targetWait = env.agentWaiting ? (0.45f + 0.55f * (0.5f + 0.5f * sinf(s.timeSec * 3.4f))) : 0.0f;
  s.waitingPulse += (targetWait - s.waitingPulse) * clampf(dt * 5.0f, 0.0f, 1.0f);

  // ---- Food pellets ----
  bool hasFood = false;
  for (int i = 0; i < AQUA_MAX_FOOD; i++) {
    AquariumFood& fd = s.food[i];
    if (!fd.active) continue;
    hasFood = true;
    fd.age += dt;
    fd.driftPhase += dt * 2.2f;
    fd.x += sinf(fd.driftPhase) * 9.0f * dt;
    fd.y += fd.vy * dt;
    fd.x = clampf(fd.x, 24.0f, AQUA_W - 24.0f);
    if (fd.y >= AQUA_FLOOR_Y - 8.0f || fd.age > 24.0f) {
      fd.active = false;
    }
  }

  // ---- Hero Fish ----
  for (int i = 0; i < AQUA_MAX_FISH; i++) {
    AquariumFish& f = s.fish[i];

    // Decay pufferfish puff smoothly.
    if (f.puff > 0.0f) {
      f.puff = clampf(f.puff - dt * 0.25f, 0.0f, 1.0f);
    }

    // Look for nearest active food pellet.
    int bestFood = -1;
    float bestDist2 = 1e9f;
    if (hasFood) {
      for (int j = 0; j < AQUA_MAX_FOOD; j++) {
        if (!s.food[j].active) continue;
        float dx = s.food[j].x - f.x;
        float dy = s.food[j].y - f.y;
        float d2 = dx * dx + dy * dy;
        if (d2 < bestDist2) {
          bestDist2 = d2;
          bestFood = j;
        }
      }
    }

    float goalX = f.targetX;
    float goalY = f.targetY;
    float speedMult = s.lighting.swimPace;

    if (bestFood >= 0) {
      goalX = s.food[bestFood].x;
      goalY = s.food[bestFood].y;
      speedMult = 1.65f;
      if (bestDist2 < 20.0f * 20.0f) {
        // Nom! Eat the pellet and burst sparkles.
        bool gold = s.food[bestFood].golden;
        s.food[bestFood].active = false;
        spawnSparkles(s, f.x, f.y, gold, gold ? 6 : 4);
        if (f.species == AQUA_PUFFER) f.puff = 0.55f;
        pickFishTarget(s, f, nightRest);
      }
    } else {
      // Gentle schooling for the two Neon Tetras (fish 1 follows fish 0 loosely).
      if (i == 1 && s.fish[0].species == AQUA_NEON_TETRA) {
        goalX = clampf(s.fish[0].x - (s.fish[0].facingRight ? 34.0f : -34.0f), 44.0f, AQUA_W - 44.0f);
        goalY = clampf(s.fish[0].y + 22.0f * sinf(s.timeSec * 0.7f), 90.0f, 345.0f);
      } else {
        f.wanderTimer -= dt;
        float dx = f.targetX - f.x;
        float dy = f.targetY - f.y;
        if (f.wanderTimer <= 0.0f || (dx * dx + dy * dy) < 28.0f * 28.0f) {
          pickFishTarget(s, f, nightRest);
        }
      }
    }

    float dx = goalX - f.x;
    float dy = goalY - f.y;
    float dist = sqrtf(dx * dx + dy * dy);
    float desiredSpeed = f.baseSpeed * speedMult;
    if (dist < 45.0f && bestFood < 0) {
      desiredSpeed *= clampf(dist / 45.0f, 0.35f, 1.0f);
    }

    float dvx = dist > 1.0f ? (dx / dist) * desiredSpeed : 0.0f;
    float dvy = dist > 1.0f ? (dy / dist) * desiredSpeed : 0.0f;

    float steer = clampf(dt * (bestFood >= 0 ? 3.8f : 1.9f), 0.0f, 1.0f);
    f.vx += (dvx - f.vx) * steer;
    f.vy += (dvy - f.vy) * steer;

    // Gentle buoyancy bob
    f.vy += sinf(s.timeSec * 1.4f + (float)i * 1.9f) * 3.5f * dt;

    f.x += f.vx * dt;
    f.y += f.vy * dt;

    // Soft tank bounds
    if (f.x < 34.0f) { f.x = 34.0f; if (f.vx < 0) f.vx = -f.vx * 0.5f; }
    if (f.x > AQUA_W - 34.0f) { f.x = AQUA_W - 34.0f; if (f.vx > 0) f.vx = -f.vx * 0.5f; }
    if (f.y < AQUA_SURFACE_Y + 34.0f) { f.y = AQUA_SURFACE_Y + 34.0f; if (f.vy < 0) f.vy = 0; }
    if (f.y > AQUA_FLOOR_Y - 38.0f) { f.y = AQUA_FLOOR_Y - 38.0f; if (f.vy > 0) f.vy = 0; }

    // Hysteresis on facing direction so fish never jitter when turning.
    if (f.vx > 6.0f)       f.facingRight = true;
    else if (f.vx < -6.0f) f.facingRight = false;

    float spd = sqrtf(f.vx * f.vx + f.vy * f.vy);
    f.phase += dt * (4.2f + spd * 0.095f);
    if (f.phase > TAU_F * 16.0f) f.phase -= TAU_F * 16.0f;

    // Smooth vertical pitch angle (clamped for natural look).
    float targetPitch = clampf(f.vy / (f.baseSpeed + 25.0f), -0.32f, 0.32f);
    f.pitch += (targetPitch - f.pitch) * clampf(dt * 4.5f, 0.0f, 1.0f);
  }

  // ---- Bioluminescent Jellyfish ----
  for (int i = 0; i < AQUA_MAX_JELLY; i++) {
    AquariumJelly& j = s.jelly[i];
    j.pulsePhase += dt * (1.55f + 0.25f * (float)i);
    if (j.pulsePhase > TAU_F) j.pulsePhase -= TAU_F;
    j.tentPhase += dt * 2.6f;
    if (j.tentPhase > TAU_F * 16.0f) j.tentPhase -= TAU_F * 16.0f;

    // Thrust upward during contraction peak, drift gently down between pulses.
    float thrust = clampf(sinf(j.pulsePhase), 0.0f, 1.0f);
    float targetVy = -18.0f * thrust + 7.5f * (1.0f - thrust);
    // Keep within preferred vertical band
    if (j.y < AQUA_SURFACE_Y + 62.0f) targetVy += 12.0f;
    if (j.y > AQUA_FLOOR_Y - 120.0f)  targetVy -= 14.0f;

    j.vy += (targetVy - j.vy) * clampf(dt * 2.4f, 0.0f, 1.0f);
    j.vx += sinf(s.timeSec * 0.45f + (float)i * 2.7f) * 3.0f * dt;
    j.vx = clampf(j.vx, -10.0f, 10.0f);

    j.x += j.vx * dt;
    j.y += j.vy * dt;
    if (j.x < 46.0f) { j.x = 46.0f; j.vx = fabsf(j.vx); }
    if (j.x > AQUA_W - 46.0f) { j.x = AQUA_W - 46.0f; j.vx = -fabsf(j.vx); }
    j.y = clampf(j.y, AQUA_SURFACE_Y + 48.0f, AQUA_FLOOR_Y - 95.0f);
  }

  // ---- Distant Manta Ray silhouette ----
  if (s.manta.active) {
    s.manta.wavePhase += dt * 2.2f;
    s.manta.x += s.manta.vx * dt;
    s.manta.y += sinf(s.manta.wavePhase * 0.4f) * 4.0f * dt;
    if ((s.manta.vx > 0 && s.manta.x > AQUA_W + 70.0f) ||
        (s.manta.vx < 0 && s.manta.x < -70.0f)) {
      s.manta.active = false;
      s.manta.cooldown = randRange(s.rng, 22.0f, 40.0f);
    }
  } else {
    s.manta.cooldown -= dt;
    if (s.manta.cooldown <= 0.0f) {
      s.manta.active = true;
      bool goRight = (nextRng(s.rng) & 1u) != 0;
      s.manta.x = goRight ? -64.0f : (AQUA_W + 64.0f);
      s.manta.y = randRange(s.rng, 95.0f, 235.0f);
      s.manta.vx = goRight ? randRange(s.rng, 14.0f, 21.0f)
                           : -randRange(s.rng, 14.0f, 21.0f);
      s.manta.wavePhase = 0.0f;
    }
  }

  // ---- Floating Plankton ----
  for (int i = 0; i < AQUA_MAX_PLANKTON; i++) {
    AquariumPlankton& p = s.plankton[i];
    p.phase += dt * (1.2f + 0.5f * (float)p.depth);
    p.x += (p.vx + sinf(p.phase) * 2.5f) * dt;
    p.y += (p.vy + cosf(p.phase * 0.7f) * 1.8f) * dt;
    if (p.x < 4.0f) p.x = AQUA_W - 4.0f;
    if (p.x > AQUA_W - 4.0f) p.x = 4.0f;
    if (p.y < AQUA_SURFACE_Y + 8.0f) p.y = AQUA_FLOOR_Y - 12.0f;
    if (p.y > AQUA_FLOOR_Y - 8.0f) p.y = AQUA_SURFACE_Y + 12.0f;
  }

  // ---- Rising Bubbles ----
  s.bubbleAccum += dt;
  if (s.bubbleAccum >= 0.85f) {
    s.bubbleAccum = 0.0f;
    float bx = (nextRng(s.rng) & 1u) ? randRange(s.rng, 32.0f, 115.0f)
                                     : randRange(s.rng, AQUA_W - 115.0f, AQUA_W - 32.0f);
    spawnBubble(s, bx, AQUA_FLOOR_Y - 4.0f, false);
  }
  if (env.agentRunning) {
    s.agentBubbleAccum += dt;
    if (s.agentBubbleAccum >= 0.28f) {
      s.agentBubbleAccum = 0.0f;
      spawnBubble(s, randRange(s.rng, 50.0f, AQUA_W - 50.0f), AQUA_FLOOR_Y - 2.0f, true);
    }
  } else {
    s.agentBubbleAccum = 0.0f;
  }

  for (int i = 0; i < AQUA_MAX_BUBBLES; i++) {
    AquariumBubble& b = s.bubbles[i];
    if (!b.active) continue;
    b.wobblePhase += dt * 3.8f;
    b.x += sinf(b.wobblePhase) * 11.0f * dt;
    b.y += b.vy * dt;
    if (b.y <= AQUA_SURFACE_Y + 2.0f) {
      b.active = false;
    }
  }

  // ---- Rain Ripples (weather linkage) ----
  if (env.raining) {
    s.rainAccum += dt;
    if (s.rainAccum >= 0.35f) {
      s.rainAccum = 0.0f;
      spawnRipple(s, randRange(s.rng, 36.0f, AQUA_W - 36.0f),
                  AQUA_SURFACE_Y + randRange(s.rng, -2.0f, 4.0f),
                  randRange(s.rng, 22.0f, 42.0f));
    }
  } else {
    s.rainAccum = 0.0f;
  }

  for (int i = 0; i < AQUA_MAX_RIPPLES; i++) {
    AquariumRipple& r = s.ripples[i];
    if (!r.active) continue;
    r.r += 34.0f * dt;
    r.alpha = clampf(1.0f - r.r / r.maxR, 0.0f, 1.0f);
    if (r.r >= r.maxR) r.active = false;
  }

  // ---- Eat Sparkles ----
  for (int i = 0; i < AQUA_MAX_SPARKLES; i++) {
    AquariumSparkle& sp = s.sparkles[i];
    if (!sp.active) continue;
    sp.x += sp.vx * dt;
    sp.y += sp.vy * dt;
    sp.vx *= 0.94f;
    sp.vy *= 0.94f;
    sp.life -= dt * 1.45f;
    if (sp.life <= 0.0f) sp.active = false;
  }
}
