#ifndef PPM_HPP_
#define PPM_HPP_

#include <common_macros.h>
#include <data_type.h>

#include <array>
#include <functional>
#include <string>
#include <vector>
#ifdef USE_KOKKOS
#include <Kokkos_Core.hpp>
#endif

struct RGB
{
  int r, g, b;
};

enum class ColorPalette
{
  Jet,
  Viridis,
  Coolwarm
};

namespace ppm_detail
{

#ifdef USE_KOKKOS
#define PPM_INLINE_FUNCTION KOKKOS_INLINE_FUNCTION
#else
#define PPM_INLINE_FUNCTION inline
#endif

PPM_INLINE_FUNCTION float clampUnit(float value)
{
  if (value < 0.0f) return 0.0f;
  if (value > 1.0f) return 1.0f;
  return value;
}

PPM_INLINE_FUNCTION int mixChannel(int lower, int upper, float weight)
{
  return static_cast<int>(lower + (upper - lower) * weight + 0.5f);
}

PPM_INLINE_FUNCTION RGB mixColors(RGB lower, RGB upper, float weight)
{
  return {mixChannel(lower.r, upper.r, weight),
          mixChannel(lower.g, upper.g, weight),
          mixChannel(lower.b, upper.b, weight)};
}

PPM_INLINE_FUNCTION RGB colorizePressure(float value, float maxAbsValue,
                                         ColorPalette palette)
{
  float normalized = maxAbsValue > 0.0f ? value / maxAbsValue : 0.0f;
  if (normalized < -1.0f) normalized = -1.0f;
  if (normalized > 1.0f) normalized = 1.0f;
  const float position = (normalized + 1.0f) * 0.5f;

  if (palette == ColorPalette::Coolwarm)
  {
    if (position <= 0.5f)
      return mixColors({40, 70, 180}, {255, 255, 255}, position * 2.0f);
    return mixColors({255, 255, 255}, {180, 4, 38}, (position - 0.5f) * 2.0f);
  }

  if (palette == ColorPalette::Viridis)
  {
    if (position <= 0.25f)
      return mixColors({68, 1, 84}, {59, 82, 139}, position * 4.0f);
    if (position <= 0.5f)
      return mixColors({59, 82, 139}, {33, 145, 140}, (position - 0.25f) * 4.0f);
    if (position <= 0.75f)
      return mixColors({33, 145, 140}, {94, 201, 98}, (position - 0.5f) * 4.0f);
    return mixColors({94, 201, 98}, {253, 231, 37}, (position - 0.75f) * 4.0f);
  }

  const float red =
      clampUnit(1.5f - (position * 4.0f - 3.0f < 0.0f ? 3.0f - position * 4.0f
                                                     : position * 4.0f - 3.0f));
  const float green =
      clampUnit(1.5f - (position * 4.0f - 2.0f < 0.0f ? 2.0f - position * 4.0f
                                                     : position * 4.0f - 2.0f));
  const float blue =
      clampUnit(1.5f - (position * 4.0f - 1.0f < 0.0f ? 1.0f - position * 4.0f
                                                     : position * 4.0f - 1.0f));
  return {static_cast<int>(red * 255.0f + 0.5f),
          static_cast<int>(green * 255.0f + 0.5f),
          static_cast<int>(blue * 255.0f + 0.5f)};
}

#undef PPM_INLINE_FUNCTION
}  // namespace ppm_detail

struct PpmRenderConfig
{
  std::array<int, 3> elementCounts{};
  std::array<float, 3> domainSizes{};
  int firstAxis = 0;
  int secondAxis = 1;
  int fixedAxis = 2;
  float fixedPosition = 0.0f;
  int width = 0;
  int height = 0;
  ColorPalette palette = ColorPalette::Coolwarm;
  bool runningNormalization = false;
  bool fixedNormalization = false;
  float runningMax = 0.0f;
  float fixedMax = 1.0f;
  bool useKokkos = false;
  bool binary = false;
};

ColorPalette parseColorPalette(const std::string& name);

void savePpmImage(const std::string& outputFolder, int frame,
                  const arrayReal& pressure, int timeIndex, int order,
                  PpmRenderConfig& config,
                  const std::function<float(float, float, float)>&
                      pressureAtPoint);

void writePpm(const std::string& path, int width, int height,
              const std::vector<RGB>& pixels, bool binary);

#endif /* PPM_HPP_ */