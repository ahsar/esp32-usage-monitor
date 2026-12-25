// Host unit tests for the pure-logic Cyber Aquarium simulation engine.
#include <unity.h>
#include "aquarium/aquarium_sim.h"

void setUp(void) {}
void tearDown(void) {}

void test_aquarium_init_bounds(void) {
  AquariumState s;
  aquariumInit(s, 12345u);
  for (int i = 0; i < AQUA_MAX_FISH; i++) {
    TEST_ASSERT_TRUE(s.fish[i].x > 0.0f && s.fish[i].x < AQUA_W);
    TEST_ASSERT_TRUE(s.fish[i].y > AQUA_SURFACE_Y && s.fish[i].y < AQUA_FLOOR_Y);
    TEST_ASSERT_TRUE(s.fish[i].baseSpeed > 0.0f);
  }
  for (int i = 0; i < AQUA_MAX_JELLY; i++) {
    TEST_ASSERT_TRUE(s.jelly[i].x > 0.0f && s.jelly[i].x < AQUA_W);
    TEST_ASSERT_TRUE(s.jelly[i].y > AQUA_SURFACE_Y && s.jelly[i].y < AQUA_FLOOR_Y);
  }
}

void test_aquarium_lighting_diurnal_and_moon(void) {
  AquariumEnv day;
  day.timeValid = true;
  day.hour = 13;
  day.minute = 0;
  day.moonValid = true;
  day.moonIllumPct = 98;
  AquariumLighting ld = aquariumComputeLighting(day);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, ld.dayFactor);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, ld.nightFactor);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, ld.moonBeam);

  AquariumEnv dusk = day;
  dusk.hour = 18;
  dusk.minute = 15;
  AquariumLighting ldu = aquariumComputeLighting(dusk);
  TEST_ASSERT_TRUE(ldu.duskFactor > 0.5f);

  AquariumEnv night = day;
  night.hour = 23;
  night.minute = 30;
  AquariumLighting ln = aquariumComputeLighting(night);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, ln.nightFactor);
  TEST_ASSERT_TRUE(ln.bioGlow > ld.bioGlow);
  TEST_ASSERT_TRUE(ln.moonBeam > 0.8f);
  TEST_ASSERT_TRUE(ln.swimPace < ld.swimPace);

  // Agent running boosts swim pace even at night.
  night.agentRunning = true;
  AquariumLighting lna = aquariumComputeLighting(night);
  TEST_ASSERT_TRUE(lna.swimPace > ln.swimPace);
}

void test_aquarium_step_keeps_bounds_and_moves(void) {
  AquariumState s;
  aquariumInit(s, 42u);
  float x0 = s.fish[0].x;
  AquariumEnv env;
  env.timeValid = true;
  env.hour = 14;
  for (int i = 0; i < 120; i++) {
    aquariumStep(s, 33, env);
  }
  TEST_ASSERT_TRUE(s.timeSec > 3.5f);
  TEST_ASSERT_TRUE(s.fish[0].x != x0);
  for (int i = 0; i < AQUA_MAX_FISH; i++) {
    TEST_ASSERT_TRUE(s.fish[i].x >= 30.0f && s.fish[i].x <= AQUA_W - 30.0f);
    TEST_ASSERT_TRUE(s.fish[i].y >= AQUA_SURFACE_Y && s.fish[i].y <= AQUA_FLOOR_Y);
  }
}

void test_aquarium_agent_done_drops_golden_food_and_fish_eat(void) {
  AquariumState s;
  aquariumInit(s, 99u);
  AquariumEnv env;
  env.timeValid = true;
  env.hour = 15;
  env.agentDoneCount = 1;

  aquariumStep(s, 33, env);

  int goldenCount = 0;
  for (int i = 0; i < AQUA_MAX_FOOD; i++) {
    if (s.food[i].active && s.food[i].golden) goldenCount++;
  }
  TEST_ASSERT_TRUE(goldenCount >= 5);

  // Simulate several seconds: fish should chase and eat at least one pellet.
  for (int i = 0; i < 300; i++) {
    aquariumStep(s, 33, env);
  }
  int remaining = 0;
  for (int i = 0; i < AQUA_MAX_FOOD; i++) {
    if (s.food[i].active) remaining++;
  }
  TEST_ASSERT_TRUE(remaining < goldenCount);
}

void test_aquarium_rain_and_agent_bubbles(void) {
  AquariumState s;
  aquariumInit(s, 7u);
  AquariumEnv env;
  env.raining = true;
  env.agentRunning = true;

  for (int i = 0; i < 60; i++) {
    aquariumStep(s, 33, env);
  }

  int ripples = 0;
  for (int i = 0; i < AQUA_MAX_RIPPLES; i++) {
    if (s.ripples[i].active) ripples++;
  }
  int dataBubbles = 0;
  for (int i = 0; i < AQUA_MAX_BUBBLES; i++) {
    if (s.bubbles[i].active && s.bubbles[i].agentData) dataBubbles++;
  }
  TEST_ASSERT_TRUE(ripples > 0);
  TEST_ASSERT_TRUE(dataBubbles > 0);
}

void test_aquarium_tap_puffs_pufferfish(void) {
  AquariumState s;
  aquariumInit(s, 11u);
  int pufferIdx = -1;
  for (int i = 0; i < AQUA_MAX_FISH; i++) {
    if (s.fish[i].species == AQUA_PUFFER) { pufferIdx = i; break; }
  }
  TEST_ASSERT_TRUE(pufferIdx >= 0);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, s.fish[pufferIdx].puff);

  aquariumTap(s, s.fish[pufferIdx].x + 10.0f, s.fish[pufferIdx].y);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, s.fish[pufferIdx].puff);

  // Puff decays gradually over time.
  AquariumEnv env;
  for (int i = 0; i < 60; i++) aquariumStep(s, 33, env);
  TEST_ASSERT_TRUE(s.fish[pufferIdx].puff < 0.8f);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_aquarium_init_bounds);
  RUN_TEST(test_aquarium_lighting_diurnal_and_moon);
  RUN_TEST(test_aquarium_step_keeps_bounds_and_moves);
  RUN_TEST(test_aquarium_agent_done_drops_golden_food_and_fish_eat);
  RUN_TEST(test_aquarium_rain_and_agent_bubbles);
  RUN_TEST(test_aquarium_tap_puffs_pufferfish);
  return UNITY_END();
}
