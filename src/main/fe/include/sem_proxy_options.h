#pragma once

#include <cxxopts.hpp>
#include <stdexcept>
#include <string>

class SemProxyOptions
{
 public:
  // Defaults
  int order = 2;
  int ex = 50, ey = 50, ez = 50;
  float lx = 2000.f, ly = 2000.f, lz = 2000.f;
  float srcx = 1010.f, srcy = 1010.f, srcz = 1010.f;
  float rcvx = 1410.f, rcvy = 1010.f, rcvz = 1010.f;
  std::string implem = "makutu";  // makutu|shiva
  std::string method = "sem";     // sem|dg
  std::string mesh = "cartesian";
  float dt = 0.001;
  float timemax = 1.5;
  bool autodt = false;
  // sponge boundaries parameters
  float boundaries_size = 0;
  bool surface_sponge = false;
  float taper_delta = 0.015;
  // Boolean to tell if the model is charged on nodes or on element
  bool isModelOnNodes = false;
  bool isElastic = false;

  bool saveSnapshot = false;
  int snapshotInterval = 1;
  std::string snapshotFolder = ".";

  std::string snapshotImageOutputFolder = ".";

  std::string snapshotPath = "./snapshot";
  bool snapshotSaveBinary = false;
  int snapshotQuantisationLevel = 0;
  bool snapshotRLE = false;
  float snapshotRLEThreshold = 1.05;

  bool saveSismos = false;
  int sismosInterval = 1;
  std::string sismosOutputFile = "./sismos.csv";
  std::string sismosPosPath = "sismos_coords.csv";
  bool sismosSaveBinary = false;
  bool sismosRLE = false;
  float sismosRLEMinDistance = 0;

  bool saveHistogram = false;
  double histogramMin = -10;
  double histogramMax = 10;
  double histogramInterval = 0.2;
  std::string histogramFile = "histogram.csv";

  bool saveMin = false;
  int minInterval = 1;
  bool saveMax = false;
  int maxInterval = 1;
  bool saveMean = false;
  int meanInterval = 1;
  bool saveVariance = false;
  int varianceInterval = 1;

  bool saveSnapshotImage = false;
  int snapshotImageInterval = 1;
  std::string ppmPlane = "xy";
  float ppmPosition = -1.f;
  int ppmWidth = 0;
  int ppmHeight = 0;
  std::string ppmPalette = "coolwarm";
  std::string ppmNormalization = "local";
  float ppmVmax = 1.f;
  bool ppmBinary = false;

  bool parallel = false;

  std::string controlPath = "";

  void validate() const
  {
    if (order < 1) throw std::runtime_error("order must be >= 1");
    if (ex <= 0 || ey <= 0 || ez <= 0)
      throw std::runtime_error("ex/ey/ez must be > 0");
    if (lx <= 0 || ly <= 0 || lz <= 0)
      throw std::runtime_error("lx/ly/lz must be > 0");
    if (snapshotImageInterval <= 0)
      throw std::runtime_error("snapshot-image-interval must be > 0");
    if (ppmPlane != "xy" && ppmPlane != "xz" && ppmPlane != "yz")
      throw std::runtime_error("ppm-plane must be xy, xz, or yz");
    if (!std::isfinite(ppmPosition) || ppmPosition < -1.f)
      throw std::runtime_error("ppm-position must be -1 (mid-plane) or >= 0");
    if (ppmWidth < 0 || ppmHeight < 0)
      throw std::runtime_error("ppm-width and ppm-height must be >= 0");
    if (ppmPalette != "jet" && ppmPalette != "viridis" &&
        ppmPalette != "coolwarm")
      throw std::runtime_error("ppm-palette must be jet, viridis, or coolwarm");
    if (ppmNormalization != "local" && ppmNormalization != "running" &&
        ppmNormalization != "fixed")
      throw std::runtime_error(
          "ppm-normalization must be local, running, or fixed");
    if (ppmNormalization == "fixed" &&
        (!std::isfinite(ppmVmax) || ppmVmax <= 0.f))
      throw std::runtime_error("ppm-vmax must be > 0 in fixed mode");
  }

  // clang-format off
  // Bind CLI flags to this instance (no --help here)
  static void bind_cli(cxxopts::Options& opts, SemProxyOptions& o)
  {
    opts.add_options()
        ("o,order", "Order of approximation", cxxopts::value<int>(o.order))
        ("ex", "Number of elements on X (Cartesian mesh)", cxxopts::value<int>(o.ex))
        ("ey", "Number of elements on Y (Cartesian mesh)", cxxopts::value<int>(o.ey))
        ("ez", "Number of elements on Z (Cartesian mesh)", cxxopts::value<int>(o.ez))
        ("lx", "Domain size X (Cartesian)", cxxopts::value<float>(o.lx))
        ("ly", "Domain size Y (Cartesian)", cxxopts::value<float>(o.ly))
        ("lz", "Domain size Z (Cartesian)", cxxopts::value<float>(o.lz))
        ("implem", "Implementation: makutu|shiva", cxxopts::value<std::string>(o.implem))
        ("method", "Method: sem|dg", cxxopts::value<std::string>(o.method))
        ("mesh", "Mesh: cartesian|ucartesian", cxxopts::value<std::string>(o.mesh))
        ("dt", "Time step selection in s (default = 0.001s)", cxxopts::value<float>(o.dt))
        ("timemax", "Duration of the simulation in s (default = 1.5s)",cxxopts::value<float>(o.timemax))
        ("auto-dt", "Select automatique dt via CFL equation.", cxxopts::value<bool>(o.autodt))
        ("boundaries-size", "Size of absorbing boundaries (meters)", cxxopts::value<float>(o.boundaries_size))
        ("sponge-surface", "Considere the surface's nodes as non sponge nodes", cxxopts::value<bool>(o.surface_sponge))
        ("taper-delta", "Taper delta for sponge boundaries value", cxxopts::value<float>(o.taper_delta))
        ("is-model-on-nodes", "Boolean to tell if the model is charged on nodes (true) or on element (false)", cxxopts::value<bool>(o.isModelOnNodes))
        ("is-elastic", "Elastic simulation", cxxopts::value<bool>(o.isElastic))

        ("save-snapshot", "Enable snapshots (for each frame by default)", cxxopts::value<bool>(o.saveSnapshot))
        ("snapshot-interval", "Specify the snapshots frames interval", cxxopts::value<int>(o.snapshotInterval))
        ("snapshot-path", "Folder for snapshot file", cxxopts::value<std::string>(o.snapshotPath))
        ("snapshot-save-binary", "Wether to save the snapshot data in binary or not", cxxopts::value<bool>(o.snapshotSaveBinary))
        ("snapshot-quantisation-level", "The level of quantisation of the stored data (either 0, 8, or 16)", cxxopts::value<int>(o.snapshotQuantisationLevel))
        ("snapshot-rle", "Activate RLE compression on snapshots", cxxopts::value<bool>(o.snapshotRLE))
        ("snapshot-rle-threshold", "Automatically disable rle if after the compression ratio reaches this value (default 1.05)", cxxopts::value<float>(o.snapshotRLEThreshold))

        ("save-sismos", "Enable sismos (for each frame by default)", cxxopts::value<bool>(o.saveSismos))
        ("sismos-save-interval", "Specify the sismos save frames interval", cxxopts::value<int>(o.sismosInterval))
        ("sismos-save-file", "Specify the file in which the sismos positions will be saved", cxxopts::value<std::string>(o.sismosOutputFile))
        ("sismos-pos-file", "Specify the file storing the sismos positions", cxxopts::value<std::string>(o.sismosPosPath))
        ("sismos-save-binary", "Enable binary storage of sismos data", cxxopts::value<bool>(o.sismosSaveBinary))
        ("sismos-rle", "Enable rle on binary storage of sismos data", cxxopts::value<bool>(o.sismosRLE))
        ("sismos-rle-min-distance", "Minimum distance between pressures to consider them different for rle", cxxopts::value<float>(o.sismosRLEMinDistance))

        ("save-histogram", "Save an histogram-like data structure for pressure values", cxxopts::value<bool>(o.saveHistogram))
        ("histogram-min", "Specify the minimum pressure value", cxxopts::value<double>(o.histogramMin))
        ("histogram-max", "Specify the maximum pressure value", cxxopts::value<double>(o.histogramMax))
        ("histogram-interval", "Specify the size of the pressure intervals", cxxopts::value<double>(o.histogramInterval))
        ("histogram-file", "The name of the file in which the histogram is saved", cxxopts::value<std::string>(o.histogramFile))

        ("save-min", "Enable minimum computation (for each frame by default)", cxxopts::value<bool>(o.saveMin))
        ("min-interval", "Specify the minimum computation frames interval", cxxopts::value<int>(o.minInterval))
        ("save-max", "Enable maximum computation (for each frame by default)", cxxopts::value<bool>(o.saveMax))
        ("max-interval", "Specify the maximum computation frames interval", cxxopts::value<int>(o.maxInterval))
        ("save-mean", "Enable mean computation (for each frame by default)", cxxopts::value<bool>(o.saveMean))
        ("mean-interval", "Specify the mean computation frames interval", cxxopts::value<int>(o.meanInterval))
        ("save-variance", "Enable variance computation (for each frame by default)", cxxopts::value<bool>(o.saveVariance))
        ("variance-interval", "Specify the variance save frames interval", cxxopts::value<int>(o.varianceInterval))
        
        ("snapshot-image-interval", "Specify the snapshot's image save frames interval", cxxopts::value<int>(o.snapshotImageInterval))
        ("save-snapshot-image", "Enable snapshot image computation (for each frame by default)", cxxopts::value<bool>(o.saveSnapshotImage))
        ("snapshot-image-folder", "Folder for snapshot images", cxxopts::value<std::string>(o.snapshotImageOutputFolder))
        
        ("ppm-plane", "PPM slice plane: xy, xz, or yz", cxxopts::value<std::string>(o.ppmPlane))
        ("ppm-position", "PPM slice coordinate in meters (-1 selects the middle)", cxxopts::value<float>(o.ppmPosition))
        ("ppm-width", "PPM image width (0 uses the mesh node count)", cxxopts::value<int>(o.ppmWidth))
        ("ppm-height", "PPM image height (0 uses the mesh node count)", cxxopts::value<int>(o.ppmHeight))
        ("ppm-palette", "PPM color palette: jet, viridis, or coolwarm", cxxopts::value<std::string>(o.ppmPalette))
        ("ppm-norm", "PPM normalization: local, running, or fixed", cxxopts::value<std::string>(o.ppmNormalization))
        ("ppm-vmax", "Positive pressure bound for fixed PPM normalization", cxxopts::value<float>(o.ppmVmax))
        ("ppm-binary", "Write binary P6 PPM instead of text P3", cxxopts::value<bool>(o.ppmBinary))

        ("parallel", "Use Kokkos for parallel reductions for operations such as min, max, etc.", cxxopts::value<bool>(o.parallel))

        ("control-path", "The optionnal control file path", cxxopts::value<std::string>(o.controlPath));
  }
  // clang-format on
};
