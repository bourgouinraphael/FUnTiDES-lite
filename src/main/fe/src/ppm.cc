#include "ppm.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace
{

struct PpmRenderResult
{
  std::vector<RGB> pixels;
  float imageMaxAbs = 0.f;
};

}  // namespace

#if defined(USE_KOKKOS)
#include <finiteElement/makutu/Qk_Hexahedron_Lagrange_GaussLobatto.hpp>

namespace
{

template <int ORDER>
KOKKOS_INLINE_FUNCTION float interpolatePressureOnGrid(arrayReal pressure,
                                                       int timeIndex, float x,
                                                       float y, float z, int ex,
                                                       int ey, int ez, float lx,
                                                       float ly, float lz)
{
  using Basis =
      typename Qk_Hexahedron_Lagrange_GaussLobatto_Selector<ORDER>::type;
  constexpr int nodeCount = Basis::numNodes;
  const float elementSizes[3] = {lx / ex, ly / ey, lz / ez};
  const float coordinates[3] = {x, y, z};
  const int elements[3] = {ex, ey, ez};
  const int nodesX = ex * ORDER + 1;
  const int nodesY = ey * ORDER + 1;
  int elementIndex[3];
  double referenceCoords[3];

  for (int axis = 0; axis < 3; ++axis)
  {
    elementIndex[axis] =
        static_cast<int>(coordinates[axis] / elementSizes[axis]);
    if (elementIndex[axis] >= elements[axis])
      elementIndex[axis] = elements[axis] - 1;
    referenceCoords[axis] =
        2.0 * (coordinates[axis] - elementIndex[axis] * elementSizes[axis]) /
            elementSizes[axis] -
        1.0;
  }

  double weights[nodeCount]{};
  Basis::calcN(referenceCoords, weights);

  float value = 0.f;
  for (int k = 0; k <= ORDER; ++k)
    for (int j = 0; j <= ORDER; ++j)
      for (int i = 0; i <= ORDER; ++i)
      {
        const int nodeX = elementIndex[0] * ORDER + i;
        const int nodeY = elementIndex[1] * ORDER + j;
        const int nodeZ = elementIndex[2] * ORDER + k;
        const int globalNode = nodeX + nodeY * nodesX + nodeZ * nodesX * nodesY;
        const int localNode =
            i + j * (ORDER + 1) + k * (ORDER + 1) * (ORDER + 1);
        value += static_cast<float>(weights[localNode]) *
                 pressure(globalNode, timeIndex);
      }
  return value;
}

template <int ORDER>
PpmRenderResult renderPpmAtOrder(const arrayReal& pnGlobal, int timeIndex,
                                 const PpmRenderConfig& config)
{
  using MemorySpace = typename arrayReal::memory_space;
  using PressureImage = Kokkos::View<float*, MemorySpace>;
  using PixelBytes = Kokkos::View<unsigned char*, MemorySpace>;
  using Policy = Kokkos::RangePolicy<Kokkos::DefaultExecutionSpace,
                                     Kokkos::IndexType<std::size_t>>;

  const int ex = config.elementCounts[0];
  const int ey = config.elementCounts[1];
  const int ez = config.elementCounts[2];
  const float lx = config.domainSizes[0];
  const float ly = config.domainSizes[1];
  const float lz = config.domainSizes[2];
  const int width = config.width;
  const int height = config.height;
  const int firstAxis = config.firstAxis;
  const int secondAxis = config.secondAxis;
  const int fixedAxis = config.fixedAxis;
  const float fixedPosition = config.fixedPosition;
  const float firstLength = config.domainSizes[firstAxis];
  const float secondLength = config.domainSizes[secondAxis];
  const std::size_t pixelCount = static_cast<std::size_t>(width) * height;
  const Policy policy(0, pixelCount);
  PressureImage pressureImage("ppmPressure", pixelCount);
  const arrayReal pressure = pnGlobal;

  Kokkos::parallel_for(
      "PPM pressure interpolation", policy,
      KOKKOS_LAMBDA(const std::size_t pixel) {
        const int px = static_cast<int>(pixel % width);
        const int py = static_cast<int>(pixel / width);
        const float first =
            width == 1 ? firstLength * 0.5f
                       : firstLength * static_cast<float>(px) / (width - 1);
        const float second =
            height == 1
                ? secondLength * 0.5f
                : secondLength * (1.f - static_cast<float>(py) / (height - 1));
        float coordinates[3];
        coordinates[firstAxis] = first;
        coordinates[secondAxis] = second;
        coordinates[fixedAxis] = fixedPosition;
        pressureImage(pixel) = interpolatePressureOnGrid<ORDER>(
            pressure, timeIndex, coordinates[0], coordinates[1], coordinates[2],
            ex, ey, ez, lx, ly, lz);
      });

  int invalidCount = 0;
  const float largestFinite = std::numeric_limits<float>::max();
  Kokkos::parallel_reduce(
      "Validate PPM pressure", policy,
      KOKKOS_LAMBDA(const std::size_t pixel, int& count) {
        const float value = pressureImage(pixel);
        if (!(value >= -largestFinite && value <= largestFinite)) ++count;
      },
      invalidCount);
  if (invalidCount > 0)
    throw std::runtime_error("Non-finite pressure while rendering PPM");

  float imageMaxAbs = 0.f;
  Kokkos::parallel_reduce(
      "Find PPM pressure range", policy,
      KOKKOS_LAMBDA(const std::size_t pixel, float& maxAbs) {
        const float value = pressureImage(pixel);
        const float magnitude = value < 0.f ? -value : value;
        if (magnitude > maxAbs) maxAbs = magnitude;
      },
      Kokkos::Max<float>(imageMaxAbs));

  float normalization = imageMaxAbs;
  if (config.runningNormalization)
    normalization = std::max(config.runningMax, imageMaxAbs);
  else if (config.fixedNormalization)
    normalization = config.fixedMax;

  PixelBytes pixelBytes("ppmPixels", pixelCount * 3);
  const ColorPalette palette = config.palette;
  Kokkos::parallel_for(
      "PPM color mapping", policy, KOKKOS_LAMBDA(const std::size_t pixel) {
        const RGB color = ppm_detail::colorizePressure(pressureImage(pixel),
                                                       normalization, palette);
        pixelBytes(pixel * 3) = static_cast<unsigned char>(color.r);
        pixelBytes(pixel * 3 + 1) = static_cast<unsigned char>(color.g);
        pixelBytes(pixel * 3 + 2) = static_cast<unsigned char>(color.b);
      });

  auto hostPixels = Kokkos::create_mirror_view(Kokkos::HostSpace{}, pixelBytes);
  Kokkos::deep_copy(hostPixels, pixelBytes);

  std::vector<RGB> pixels(pixelCount);
  for (std::size_t pixel = 0; pixel < pixelCount; ++pixel)
    pixels[pixel] = {hostPixels(pixel * 3), hostPixels(pixel * 3 + 1),
                     hostPixels(pixel * 3 + 2)};
  return {std::move(pixels), imageMaxAbs};
}

}  // namespace
#endif

ColorPalette parseColorPalette(const std::string& name)
{
  if (name == "jet") return ColorPalette::Jet;
  if (name == "viridis") return ColorPalette::Viridis;
  if (name == "coolwarm") return ColorPalette::Coolwarm;
  throw std::invalid_argument("Unsupported PPM palette: " + name);
}

#if defined(USE_KOKKOS)
namespace
{

PpmRenderResult renderPpmWithKokkos(const arrayReal& pressure, int timeIndex,
                                    int order, const PpmRenderConfig& config)
{
  if (config.width <= 0 || config.height <= 0)
    throw std::invalid_argument("Invalid PPM dimensions");

  switch (order)
  {
    case 1:
      return renderPpmAtOrder<1>(pressure, timeIndex, config);
    case 2:
      return renderPpmAtOrder<2>(pressure, timeIndex, config);
    case 3:
      return renderPpmAtOrder<3>(pressure, timeIndex, config);
    default:
      throw std::runtime_error("Unsupported mesh order for PPM rendering");
  }
}

}  // namespace
#endif

void savePpmImage(
    const std::string& outputFolder, int frame, const arrayReal& pressure,
    int timeIndex, int order, PpmRenderConfig& config,
    const std::function<float(float, float, float)>& pressureAtPoint)
{
  if (config.width <= 0 || config.height <= 0)
    throw std::invalid_argument("Invalid PPM dimensions");

  PpmRenderResult rendered;
#if defined(USE_KOKKOS)
  if (config.useKokkos)
  {
    rendered = renderPpmWithKokkos(pressure, timeIndex, order, config);
  }
  else
#endif
  {
    const std::size_t pixelCount =
        static_cast<std::size_t>(config.width) * config.height;
    std::vector<float> pressures(pixelCount);
    for (int py = 0; py < config.height; ++py)
    {
      const float second =
          config.height == 1
              ? config.domainSizes[config.secondAxis] * 0.5f
              : config.domainSizes[config.secondAxis] *
                    (1.f - static_cast<float>(py) / (config.height - 1));
      for (int px = 0; px < config.width; ++px)
      {
        const float first =
            config.width == 1 ? config.domainSizes[config.firstAxis] * 0.5f
                              : config.domainSizes[config.firstAxis] *
                                    static_cast<float>(px) / (config.width - 1);
        float coordinates[3];
        coordinates[config.firstAxis] = first;
        coordinates[config.secondAxis] = second;
        coordinates[config.fixedAxis] = config.fixedPosition;
        const float value =
            pressureAtPoint(coordinates[0], coordinates[1], coordinates[2]);
        if (!std::isfinite(value))
          throw std::runtime_error("Non-finite pressure while rendering PPM");
        pressures[static_cast<std::size_t>(py) * config.width + px] = value;
        rendered.imageMaxAbs = std::max(rendered.imageMaxAbs, std::abs(value));
      }
    }

    float normalization = rendered.imageMaxAbs;
    if (config.runningNormalization)
      normalization = std::max(config.runningMax, rendered.imageMaxAbs);
    else if (config.fixedNormalization)
      normalization = config.fixedMax;

    rendered.pixels.reserve(pixelCount);
    for (float value : pressures)
      rendered.pixels.push_back(
          ppm_detail::colorizePressure(value, normalization, config.palette));
  }

  if (config.runningNormalization)
    config.runningMax = std::max(config.runningMax, rendered.imageMaxAbs);

  std::ostringstream filename;
  filename << outputFolder << "/image" << std::setw(6) << std::setfill('0')
           << frame << ".ppm";
  writePpm(filename.str(), config.width, config.height, rendered.pixels,
           config.binary);
  std::cout << "saving image to " << filename.str() << std::endl;
}

void writePpm(const std::string& path, int width, int height,
              const std::vector<RGB>& pixels, bool binary)
{
  if (width <= 0 || height <= 0 ||
      pixels.size() != static_cast<std::size_t>(width) * height)
    throw std::invalid_argument("Invalid PPM dimensions or pixel count");

  std::ofstream output(path, binary ? std::ios::binary : std::ios::out);
  if (!output)
    throw std::runtime_error("Unable to open PPM image file: " + path);

  output << (binary ? "P6\n" : "P3\n") << width << ' ' << height << "\n255\n";

  if (binary)
  {
    for (const RGB& pixel : pixels)
    {
      const unsigned char color[] = {
          static_cast<unsigned char>(std::clamp(pixel.r, 0, 255)),
          static_cast<unsigned char>(std::clamp(pixel.g, 0, 255)),
          static_cast<unsigned char>(std::clamp(pixel.b, 0, 255))};
      output.write(reinterpret_cast<const char*>(color), sizeof(color));
    }
  }
  else
  {
    for (const RGB& pixel : pixels)
      output << std::clamp(pixel.r, 0, 255) << ' '
             << std::clamp(pixel.g, 0, 255) << ' '
             << std::clamp(pixel.b, 0, 255) << '\n';
  }

  if (!output)
    throw std::runtime_error("Failed while writing PPM image file: " + path);
}
