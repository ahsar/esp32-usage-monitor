// Full-color bioluminescent Cyber Aquarium renderer.
// Draws directly into the 368x448 PSRAM RGB565 framebuffer for ~30 FPS
// performance without partial-blit or per-pixel GFX call overhead.
// Pure black (0x0000) background keeps the AMOLED invisible inside a 40mm
// 50:50 AR beam-splitter prism so glowing tropical species float in mid-air.
#include "usage_display.h"
#include "aquarium/aquarium_sim.h"
#include "aquarium/aquarium_sprites.h"
#include "hw/display.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace {

constexpr int W = HW_CANVAS_W;
constexpr int H = HW_CANVAS_H;

static inline uint16_t pack565(int r8, int g8, int b8) {
  if (r8 < 0) r8 = 0; else if (r8 > 255) r8 = 255;
  if (g8 < 0) g8 = 0; else if (g8 > 255) g8 = 255;
  if (b8 < 0) b8 = 0; else if (b8 > 255) b8 = 255;
  return (uint16_t)(((r8 & 0xF8) << 8) | ((g8 & 0xFC) << 3) | (b8 >> 3));
}

// Fast 5-bit alpha blend (a5 in 0..32) using parallel R|B + G channel math.
static inline uint16_t blend565(uint16_t dst, uint16_t src, uint32_t a5) {
  if (a5 == 0) return dst;
  if (a5 >= 32) return src;
  uint32_t inv = 32u - a5;
  uint32_t rb = ((src & 0xF81Fu) * a5 + (dst & 0xF81Fu) * inv) >> 5;
  uint32_t g  = ((src & 0x07E0u) * a5 + (dst & 0x07E0u) * inv) >> 5;
  return (uint16_t)((rb & 0xF81Fu) | (g & 0x07E0u));
}

// Saturating additive RGB565 glow (r5 in 0..31, g6 in 0..63, b5 in 0..31).
static inline uint16_t add565(uint16_t dst, int r5, int g6, int b5) {
  int r = (dst >> 11) + r5;
  int g = ((dst >> 5) & 0x3F) + g6;
  int b = (dst & 0x1F) + b5;
  if (r > 31) r = 31;
  if (g > 63) g = 63;
  if (b > 31) b = 31;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline void putAdd(uint16_t* fb, int x, int y, int r5, int g6, int b5) {
  if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) return;
  fb[y * W + x] = add565(fb[y * W + x], r5, g6, b5);
}

static inline void putBlend(uint16_t* fb, int x, int y, uint16_t c, uint32_t a5) {
  if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) return;
  fb[y * W + x] = blend565(fb[y * W + x], c, a5);
}

// Soft additive radial bioluminescent halo behind a creature or pellet.
void drawRadialGlow(uint16_t* fb, int cx, int cy, int rx, int ry,
                    int r5, int g6, int b5) {
  if (rx <= 0 || ry <= 0) return;
  int x0 = cx - rx, x1 = cx + rx;
  int y0 = cy - ry, y1 = cy + ry;
  if (x1 < 0 || x0 >= W || y1 < 0 || y0 >= H) return;
  if (x0 < 0) x0 = 0;
  if (x1 >= W) x1 = W - 1;
  if (y0 < 0) y0 = 0;
  if (y1 >= H) y1 = H - 1;

  // Step by 2 px in x/y? No, 1 px is still tiny (<1000 px for small halo) and smooth.
  const float invRx2 = 1.0f / (float)(rx * rx);
  const float invRy2 = 1.0f / (float)(ry * ry);
  for (int y = y0; y <= y1; y++) {
    float dy = (float)(y - cy);
    float dy2 = dy * dy * invRy2;
    uint16_t* row = fb + y * W;
    for (int x = x0; x <= x1; x++) {
      float dx = (float)(x - cx);
      float d2 = dx * dx * invRx2 + dy2;
      if (d2 >= 1.0f) continue;
      float f = 1.0f - d2;
      f *= f;  // smooth quadratic falloff
      int ar = (int)(r5 * f);
      int ag = (int)(g6 * f);
      int ab = (int)(b5 * f);
      if (ar | ag | ab) row[x] = add565(row[x], ar, ag, ab);
    }
  }
}

// Subtle volumetric light rays descending from the water surface.
void drawLightRays(uint16_t* fb, int tx, int ty, const AquariumState& a) {
  const AquariumLighting& l = a.lighting;
  // Base ray tint: tropical aqua (day), warm gold-violet (dusk), deep blue (night).
  float rr = 2.0f * l.dayFactor + 9.0f * l.duskFactor + 1.0f * l.nightFactor;
  float rg = 13.0f * l.dayFactor + 6.0f * l.duskFactor + 4.0f * l.nightFactor;
  float rb = 12.0f * l.dayFactor + 8.0f * l.duskFactor + 9.0f * l.nightFactor;
  if (a.waitingPulse > 0.01f) {
    rr += 11.0f * a.waitingPulse;
    rg += 6.0f * a.waitingPulse;
  }

  const float rayX[3] = {
      88.0f + 16.0f * sinf(a.timeSec * 0.35f),
      196.0f + 20.0f * sinf(a.timeSec * 0.27f + 1.4f),
      292.0f + 14.0f * sinf(a.timeSec * 0.41f + 3.1f),
  };
  const float rayW[3] = { 34.0f, 44.0f, 30.0f };

  int yStart = (int)AQUA_SURFACE_Y + ty;
  int yEnd = 245 + ty;
  if (yStart < 0) yStart = 0;
  if (yEnd > H) yEnd = H;

  for (int y = yStart; y < yEnd; y += 2) {
    float ly = (float)(y - ty) - AQUA_SURFACE_Y;
    float vFade = 1.0f - ly / 215.0f;
    if (vFade <= 0.0f) continue;
    vFade *= vFade;
    uint16_t* row0 = fb + y * W;
    uint16_t* row1 = (y + 1 < H) ? (fb + (y + 1) * W) : nullptr;

    for (int r = 0; r < 3; r++) {
      float cx = rayX[r] + ly * 0.16f + (float)tx;
      float hw = rayW[r] + ly * 0.12f;
      int x0 = (int)(cx - hw);
      int x1 = (int)(cx + hw);
      if (x1 < 0 || x0 >= W) continue;
      if (x0 < 0) x0 = 0;
      if (x1 >= W) x1 = W - 1;
      float invHw = 1.0f / hw;
      for (int x = x0; x <= x1; x++) {
        float u = fabsf((float)x - cx) * invHw;
        if (u >= 1.0f) continue;
        float w = (1.0f - u) * vFade * 0.65f;
        int ar = (int)(rr * w);
        int ag = (int)(rg * w);
        int ab = (int)(rb * w);
        if (ar | ag | ab) {
          row0[x] = add565(row0[x], ar, ag, ab);
          if (row1) row1[x] = add565(row1[x], ar, ag, ab);
        }
      }
    }

    // Full-moon cool silver-white light shaft (MoonData linkage).
    if (l.moonBeam > 0.05f) {
      float mcx = 235.0f + ly * 0.08f + (float)tx;
      float mhw = 38.0f + ly * 0.14f;
      int x0 = (int)(mcx - mhw);
      int x1 = (int)(mcx + mhw);
      if (x1 >= 0 && x0 < W) {
        if (x0 < 0) x0 = 0;
        if (x1 >= W) x1 = W - 1;
        float invM = 1.0f / mhw;
        float mScale = l.moonBeam * vFade;
        for (int x = x0; x <= x1; x++) {
          float u = fabsf((float)x - mcx) * invM;
          if (u >= 1.0f) continue;
          float w = (1.0f - u * u) * mScale;
          int ar = (int)(9.0f * w);
          int ag = (int)(20.0f * w);
          int ab = (int)(13.0f * w);
          if (ar | ag | ab) {
            row0[x] = add565(row0[x], ar, ag, ab);
            if (row1) row1[x] = add565(row1[x], ar, ag, ab);
          }
        }
      }
    }
  }
}

// Low-contrast distant reef silhouette along the bottom for depth framing.
void drawDistantReef(uint16_t* fb, int tx, int ty, const AquariumLighting& l) {
  int x0 = tx < 0 ? 0 : tx;
  int x1 = (tx + W) > W ? W : (tx + W);
  uint16_t reefCol = pack565(4 + (int)(4 * l.duskFactor),
                             14 + (int)(8 * l.dayFactor),
                             26 + (int)(10 * l.nightFactor));
  for (int x = x0; x < x1; x++) {
    float lx = (float)(x - tx);
    float mound = 14.0f * sinf(lx * 0.021f + 0.6f) +
                  9.0f * cosf(lx * 0.048f - 0.8f) +
                  5.0f * sinf(lx * 0.095f);
    int topY = (int)(AQUA_FLOOR_Y - 12.0f - mound) + ty;
    int botY = (int)(AQUA_FLOOR_Y + 12.0f) + ty;
    if (topY < 0) topY = 0;
    if (botY > H) botY = H;
    for (int y = topY; y < botY; y++) {
      // Fade cleanly back to pure black at the bottom edge so prism edges vanish.
      int distBot = botY - y;
      uint32_t a5 = distBot < 10 ? (uint32_t)(distBot * 2) : 20u;
      fb[y * W + x] = blend565(fb[y * W + x], reefCol, a5);
    }
  }
}

// Spine-wave deformed RGB565+Alpha sprite blitter.
// All fish sprites face RIGHT (head at sx = w-1, tail at sx = 0).
void blitFishSprite(uint16_t* fb, const AquariumSprite& sp,
                    int cx, int cy, float scale, bool facingRight,
                    float wavePhase, float waveAmp, float pitch,
                    uint8_t globalAlpha) {
  const int dw = (int)(sp.w * scale + 0.5f);
  const int dh = (int)(sp.h * scale + 0.5f);
  if (dw <= 2 || dh <= 2) return;

  const int x0 = cx - dw / 2;
  const int y0 = cy - dh / 2;
  if (x0 >= W || x0 + dw <= 0 || y0 >= H + 16 || y0 + dh <= -16) return;

  const int sxStart = x0 < 0 ? -x0 : 0;
  const int sxEnd   = (x0 + dw > W) ? (W - x0) : dw;

  const float invDw = 1.0f / (float)(dw - 1);
  const float invDh = 1.0f / (float)dh;
  const float halfDw = 0.5f * (float)dw;

  for (int dx = sxStart; dx < sxEnd; dx++) {
    // Source X coordinate (flip horizontally when swimming left)
    float fx = (float)dx * invDw;
    int srcX = facingRight ? (int)(fx * (sp.w - 1) + 0.5f)
                           : (int)((1.0f - fx) * (sp.w - 1) + 0.5f);
    if (srcX < 0) srcX = 0; else if (srcX >= sp.w) srcX = sp.w - 1;

    // u = 0 at head, 1 at tail regardless of facing direction
    float u = facingRight ? (1.0f - fx) : fx;
    float spineDy = waveAmp * (u * u) * sinf(u * 4.8f - wavePhase);
    float pitchDy = pitch * ((float)dx - halfDw) * (facingRight ? 1.0f : -1.0f);
    int colYOff = (int)lroundf(spineDy + pitchDy);

    const int dstX = x0 + dx;
    for (int dy = 0; dy < dh; dy++) {
      const int dstY = y0 + dy + colYOff;
      if ((unsigned)dstY >= (unsigned)H) continue;
      int srcY = (int)((float)dy * invDh * sp.h);
      if (srcY >= sp.h) srcY = sp.h - 1;
      int idx = srcY * sp.w + srcX;
      uint8_t a8 = sp.alpha[idx];
      if (a8 < 8) continue;
      uint32_t a5 = ((uint32_t)a8 * (uint32_t)globalAlpha) >> 11;  // 0..31
      if (a5 == 0) continue;
      uint16_t* dst = &fb[dstY * W + dstX];
      *dst = blend565(*dst, sp.rgb565[idx], a5);
    }
  }
}

// Pulsing bioluminescent jellyfish with procedural waving trailing tentacles.
void drawJellyfish(uint16_t* fb, int tx, int ty, const AquariumJelly& j,
                   float bioGlow, float waitingPulse) {
  const int cx = (int)lroundf(j.x) + tx;
  const int cy = (int)lroundf(j.y) + ty;

  // Soft outer bioluminescent aura (violet-cyan, shifting amber when waiting).
  int gr = (int)((4.0f + 10.0f * waitingPulse) * bioGlow);
  int gg = (int)((12.0f + 6.0f * waitingPulse) * bioGlow);
  int gb = (int)((14.0f * (1.0f - 0.5f * waitingPulse)) * bioGlow);
  drawRadialGlow(fb, cx, cy - (int)(6 * j.scale),
                 (int)(38 * j.scale), (int)(36 * j.scale), gr, gg, gb);

  // 4 slender glowing tentacles trailing below the bell.
  const float tentOffsets[4] = { -11.0f, -4.0f, 4.0f, 11.0f };
  const int tentLen = (int)(44.0f * j.scale);
  for (int t = 0; t < 4; t++) {
    uint16_t tCol = (waitingPulse > 0.25f)
                        ? pack565(255, 175, 45)
                        : ((t == 1 || t == 2) ? pack565(235, 105, 255)
                                              : pack565(40, 240, 255));
    for (int k = 0; k < tentLen; k++) {
      float frac = (float)k / (float)tentLen;
      float sway = (4.0f + 9.0f * frac) *
                   sinf(j.tentPhase - frac * 4.4f + (float)t * 1.15f);
      int px = cx + (int)lroundf(tentOffsets[t] * j.scale + sway);
      int py = cy + (int)(12.0f * j.scale) + k;
      uint32_t a5 = (uint32_t)((1.0f - frac) * 20.0f);
      putBlend(fb, px, py, tCol, a5);
      if (a5 > 8) putBlend(fb, px + 1, py, tCol, a5 >> 1);
    }
  }

  // Bell dome with subtle radial contraction/expansion on pulsePhase.
  float pulse = sinf(j.pulsePhase);
  float scaleX = j.scale * (1.0f + 0.09f * pulse);
  float scaleY = j.scale * (1.0f - 0.08f * pulse);
  const AquariumSprite& sp = SPR_JELLYFISH;
  const int dw = (int)(sp.w * scaleX + 0.5f);
  const int dh = (int)(sp.h * scaleY + 0.5f);
  const int x0 = cx - dw / 2;
  const int y0 = cy - dh / 2;
  if (x0 >= W || x0 + dw <= 0 || y0 >= H || y0 + dh <= 0) return;

  const int sxStart = x0 < 0 ? -x0 : 0;
  const int sxEnd   = (x0 + dw > W) ? (W - x0) : dw;
  const float invDw = 1.0f / (float)dw;
  const float invDh = 1.0f / (float)dh;

  for (int dx = sxStart; dx < sxEnd; dx++) {
    int srcX = (int)((float)dx * invDw * sp.w);
    if (srcX >= sp.w) srcX = sp.w - 1;
    int dstX = x0 + dx;
    for (int dy = 0; dy < dh; dy++) {
      int dstY = y0 + dy;
      if ((unsigned)dstY >= (unsigned)H) continue;
      int srcY = (int)((float)dy * invDh * sp.h);
      if (srcY >= sp.h) srcY = sp.h - 1;
      int idx = srcY * sp.w + srcX;
      uint8_t a8 = sp.alpha[idx];
      if (a8 < 8) continue;
      uint32_t a5 = (uint32_t)(a8 >> 3);
      fb[dstY * W + dstX] = blend565(fb[dstY * W + dstX], sp.rgb565[idx], a5);
    }
  }
}

// Shimmering water surface refraction ribbon near the top.
void drawWaterSurface(uint16_t* fb, int tx, int ty, const AquariumState& a) {
  const AquariumLighting& l = a.lighting;
  uint16_t cHi = (a.waitingPulse > 0.2f)
                     ? pack565(255, 195, 70)
                     : pack565((int)(70 + 150 * l.duskFactor),
                               (int)(220 - 40 * l.nightFactor),
                               (int)(255 - 30 * l.duskFactor));
  uint16_t cLo = pack565(12, 75, 115);

  int x0 = tx < 0 ? 0 : tx;
  int x1 = (tx + W) > W ? W : (tx + W);
  for (int x = x0; x < x1; x++) {
    float lx = (float)(x - tx);
    float w1 = 2.6f * sinf(lx * 0.036f + a.timeSec * 1.9f) +
               1.4f * cosf(lx * 0.082f - a.timeSec * 1.3f);
    float w2 = 2.0f * sinf(lx * 0.052f - a.timeSec * 1.5f + 1.2f);
    int y1 = (int)lroundf(AQUA_SURFACE_Y + w1) + ty;
    int y2 = (int)lroundf(AQUA_SURFACE_Y + 3.5f + w2) + ty;

    // Fade softly toward left/right edges so no hard bar hits the prism bezel.
    float edge = 1.0f;
    if (lx < 28.0f) edge = lx / 28.0f;
    else if (lx > AQUA_W - 28.0f) edge = (AQUA_W - lx) / 28.0f;
    uint32_t aHi = (uint32_t)(22.0f * edge);
    uint32_t aLo = (uint32_t)(12.0f * edge);
    putBlend(fb, x, y1, cHi, aHi);
    putBlend(fb, x, y1 + 1, cLo, aLo);
    putBlend(fb, x, y2, cLo, aLo);
  }
}

// Gently swaying translucent bottom seaweed fronds (framing corners only).
void drawSeaweed(uint16_t* fb, int tx, int ty, float timeSec, float bioGlow) {
  struct Frond { float baseX; int height; float freq; float phase; bool coralTint; };
  const Frond fronds[6] = {
      {  26.0f, 76, 1.35f, 0.2f, false },
      {  44.0f, 56, 1.70f, 1.5f, true  },
      {  66.0f, 44, 1.50f, 2.8f, false },
      { 304.0f, 48, 1.60f, 0.9f, false },
      { 326.0f, 68, 1.40f, 2.2f, true  },
      { 344.0f, 82, 1.25f, 3.6f, false },
  };

  for (int f = 0; f < 6; f++) {
    const Frond& fr = fronds[f];
    for (int k = 0; k < fr.height; k++) {
      float frac = (float)k / (float)fr.height;  // 0 at root, 1 at tip
      float sway = (frac * frac) * 14.0f * sinf(timeSec * fr.freq + fr.phase - frac * 2.1f);
      int cx = (int)lroundf(fr.baseX + sway) + tx;
      int cy = (int)AQUA_FLOOR_Y - k + ty;
      if ((unsigned)cy >= (unsigned)H) continue;

      int halfW = (int)(3.5f * (1.0f - frac * 0.65f) + 1.0f);
      uint16_t col = fr.coralTint
                         ? pack565((int)(25 + 140 * frac), (int)(65 + 75 * frac), (int)(110 + 115 * frac))
                         : pack565((int)(8 + 20 * frac), (int)(68 + 135 * frac), (int)(58 + 115 * frac));
      uint32_t a5 = (uint32_t)((12.0f + 10.0f * frac) * (0.85f + 0.15f * bioGlow));
      if (a5 > 26) a5 = 26;
      for (int dx = -halfW; dx <= halfW; dx++) {
        uint32_t wa = (dx == -halfW || dx == halfW) ? (a5 >> 1) : a5;
        putBlend(fb, cx + dx, cy, col, wa);
      }
    }
  }
}

void drawBubbles(uint16_t* fb, int tx, int ty, const AquariumState& a) {
  for (int i = 0; i < AQUA_MAX_BUBBLES; i++) {
    const AquariumBubble& b = a.bubbles[i];
    if (!b.active) continue;
    int cx = (int)lroundf(b.x) + tx;
    int cy = (int)lroundf(b.y) + ty;
    int r = (int)lroundf(b.r);
    if (r < 2) r = 2;

    if (b.agentData) {
      drawRadialGlow(fb, cx, cy, r + 4, r + 4, 2, 16, 18);
    }
    uint16_t rimCol = b.agentData ? pack565(70, 245, 255) : pack565(135, 215, 245);
    int r2 = r * r;
    int inner2 = (r - 1) * (r - 1);
    for (int dy = -r; dy <= r; dy++) {
      for (int dx = -r; dx <= r; dx++) {
        int d2 = dx * dx + dy * dy;
        if (d2 <= r2 && d2 >= inner2) {
          putBlend(fb, cx + dx, cy + dy, rimCol, b.agentData ? 24u : 15u);
        }
      }
    }
    // Crisp white specular dot on upper-left of bubble.
    putBlend(fb, cx - r / 2, cy - r / 2, 0xFFFF, 24u);
  }
}

void drawRipples(uint16_t* fb, int tx, int ty, const AquariumState& a) {
  uint16_t col = pack565(130, 235, 255);
  for (int i = 0; i < AQUA_MAX_RIPPLES; i++) {
    const AquariumRipple& rp = a.ripples[i];
    if (!rp.active) continue;
    int cx = (int)lroundf(rp.x) + tx;
    int cy = (int)lroundf(rp.y) + ty;
    uint32_t a5 = (uint32_t)(rp.alpha * 22.0f);
    if (a5 == 0) continue;
    float rx = rp.r;
    float ry = rp.r * 0.30f;
    int steps = (int)(rx * 2.5f) + 12;
    if (steps > 64) steps = 64;
    for (int s = 0; s < steps; s++) {
      float ang = (6.2831853f * (float)s) / (float)steps;
      int px = cx + (int)lroundf(cosf(ang) * rx);
      int py = cy + (int)lroundf(sinf(ang) * ry);
      putBlend(fb, px, py, col, a5);
    }
  }
}

void drawFoodAndSparkles(uint16_t* fb, int tx, int ty, const AquariumState& a) {
  for (int i = 0; i < AQUA_MAX_FOOD; i++) {
    const AquariumFood& fd = a.food[i];
    if (!fd.active) continue;
    int cx = (int)lroundf(fd.x) + tx;
    int cy = (int)lroundf(fd.y) + ty;
    if (fd.golden) {
      drawRadialGlow(fb, cx, cy, 8, 8, 22, 34, 4);
      putBlend(fb, cx, cy, pack565(255, 245, 130), 32);
      putBlend(fb, cx + 1, cy, pack565(255, 210, 60), 28);
      putBlend(fb, cx, cy + 1, pack565(255, 210, 60), 28);
      putBlend(fb, cx + 1, cy + 1, pack565(255, 180, 30), 24);
    } else {
      drawRadialGlow(fb, cx, cy, 6, 6, 16, 22, 4);
      putBlend(fb, cx, cy, pack565(255, 215, 110), 32);
      putBlend(fb, cx + 1, cy, pack565(240, 175, 70), 24);
      putBlend(fb, cx, cy + 1, pack565(240, 175, 70), 24);
    }
  }

  for (int i = 0; i < AQUA_MAX_SPARKLES; i++) {
    const AquariumSparkle& sp = a.sparkles[i];
    if (!sp.active) continue;
    int cx = (int)lroundf(sp.x) + tx;
    int cy = (int)lroundf(sp.y) + ty;
    int s = (int)(sp.life * 26.0f);
    if (sp.golden) putAdd(fb, cx, cy, s, s * 2, s / 4);
    else           putAdd(fb, cx, cy, s / 2, s * 2, s);
  }
}

void drawPlanktonLayer(uint16_t* fb, int tx, int ty, const AquariumState& a, uint8_t depth) {
  float glow = a.lighting.bioGlow;
  for (int i = 0; i < AQUA_MAX_PLANKTON; i++) {
    const AquariumPlankton& p = a.plankton[i];
    if (p.depth != depth) continue;
    int cx = (int)lroundf(p.x) + tx;
    int cy = (int)lroundf(p.y) + ty;
    float twinkle = 0.45f + 0.55f * sinf(p.phase * 1.7f);
    int r5 = (int)((depth == 2 ? 4 : 2) * twinkle * glow);
    int g6 = (int)((depth == 2 ? 22 : (depth == 1 ? 14 : 8)) * twinkle * glow);
    int b5 = (int)((depth == 2 ? 15 : (depth == 1 ? 10 : 6)) * twinkle * glow);
    putAdd(fb, cx, cy, r5, g6, b5);
    if (depth >= 1) {
      putAdd(fb, cx + 1, cy, r5 >> 1, g6 >> 1, b5 >> 1);
      putAdd(fb, cx, cy + 1, r5 >> 1, g6 >> 1, b5 >> 1);
    }
  }
}

const AquariumSprite& spriteForSpecies(AquariumSpecies sp) {
  switch (sp) {
    case AQUA_NEON_TETRA: return SPR_NEON_TETRA;
    case AQUA_BLUE_TANG:  return SPR_BLUE_TANG;
    case AQUA_CLOWNFISH:  return SPR_CLOWNFISH;
    case AQUA_PUFFER:     return SPR_PUFFER;
    default:              return SPR_NEON_TETRA;
  }
}

void glowForSpecies(AquariumSpecies sp, int& r5, int& g6, int& b5) {
  switch (sp) {
    case AQUA_NEON_TETRA: r5 = 4;  g6 = 16; b5 = 14; break;
    case AQUA_BLUE_TANG:  r5 = 2;  g6 = 12; b5 = 16; break;
    case AQUA_CLOWNFISH:  r5 = 11; g6 = 12; b5 = 2;  break;
    case AQUA_PUFFER:     r5 = 9;  g6 = 15; b5 = 7;  break;
    default:              r5 = 3;  g6 = 12; b5 = 12; break;
  }
}

}  // namespace

void uiDrawAquarium(const AquariumState& a, int ox, int oy) {
  uint16_t* fb = hwCanvas()->getFramebuffer();
  if (!fb) return;

  const int tx = ox * UI_SCALE;
  const int ty = oy * UI_SCALE;

  // Clear this tile to pure black (0x0000) so AMOLED pixels stay completely off
  // everywhere outside the glowing marine life.
  int x0 = tx < 0 ? 0 : tx;
  int x1 = (tx + W) > W ? W : (tx + W);
  if (x0 < x1) {
    if (x0 == 0 && x1 == W && ty == 0) {
      memset(fb, 0, (size_t)W * H * sizeof(uint16_t));
    } else {
      int y0 = ty < 0 ? 0 : ty;
      int y1 = (ty + H) > H ? H : (ty + H);
      for (int y = y0; y < y1; y++) {
        memset(fb + y * W + x0, 0, (size_t)(x1 - x0) * sizeof(uint16_t));
      }
    }
  }

  // ---- 1. Far Depth Layer ----
  drawLightRays(fb, tx, ty, a);
  drawDistantReef(fb, tx, ty, a.lighting);
  if (a.manta.active) {
    blitFishSprite(fb, SPR_MANTA,
                   (int)lroundf(a.manta.x) + tx,
                   (int)lroundf(a.manta.y) + ty,
                   1.05f, a.manta.vx >= 0.0f,
                   a.manta.wavePhase, 4.5f, 0.0f, 165);
  }
  drawPlanktonLayer(fb, tx, ty, a, 0);

  // ---- 2. Mid Hero Layer ----
  // Background jellyfish (index 1) first, then fish, then foreground jellyfish (index 0).
  drawJellyfish(fb, tx, ty, a.jelly[1], a.lighting.bioGlow, a.waitingPulse);

  for (int i = 0; i < AQUA_MAX_FISH; i++) {
    const AquariumFish& f = a.fish[i];
    const AquariumSprite& sp = spriteForSpecies(f.species);
    int cx = (int)lroundf(f.x) + tx;
    int cy = (int)lroundf(f.y) + ty;
    float sc = f.scale * (f.species == AQUA_PUFFER ? (1.0f + 0.28f * f.puff) : 1.0f);

    int gr, gg, gb;
    glowForSpecies(f.species, gr, gg, gb);
    float boost = a.lighting.bioGlow * (f.species == AQUA_PUFFER ? (1.0f + 0.4f * f.puff) : 1.0f);
    drawRadialGlow(fb, cx, cy, (int)(sp.w * sc * 0.62f), (int)(sp.h * sc * 0.72f),
                   (int)(gr * boost), (int)(gg * boost), (int)(gb * boost));

    float waveAmp = (f.species == AQUA_PUFFER) ? 2.6f : 5.2f;
    blitFishSprite(fb, sp, cx, cy, sc, f.facingRight, f.phase, waveAmp, f.pitch, 255);
  }

  drawJellyfish(fb, tx, ty, a.jelly[0], a.lighting.bioGlow, a.waitingPulse);
  drawFoodAndSparkles(fb, tx, ty, a);
  drawPlanktonLayer(fb, tx, ty, a, 1);

  // ---- 3. Foreground & Water Surface Layer ----
  drawWaterSurface(fb, tx, ty, a);
  drawRipples(fb, tx, ty, a);
  drawSeaweed(fb, tx, ty, a.timeSec, a.lighting.bioGlow);
  drawBubbles(fb, tx, ty, a);
  drawPlanktonLayer(fb, tx, ty, a, 2);
}
