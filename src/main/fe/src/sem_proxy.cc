//************************************************************************
//   proxy application v.0.0.1
//
//  semproxy.cpp: the main interface of  proxy application
//
//************************************************************************

#include "sem_proxy.h"

#include <cartesian_struct_builder.h>
#include <cartesian_unstruct_builder.h>
#include <sem_solver_acoustic.h>
#include <source_and_receiver_utils.h>

#include <algorithm>
#include <chrono>
#include <cxxopts.hpp>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <utility>
#include <variant>
#include <vector>

#include "ppm.h"

using namespace SourceAndReceiverUtils;

SEMproxy::SEMproxy(const SemProxyOptions& opt)
{
  const int order = opt.order;
  nb_elements_[0] = opt.ex;
  nb_elements_[1] = opt.ey;
  nb_elements_[2] = opt.ez;
  nb_nodes_[0] = opt.ex * order + 1;
  nb_nodes_[1] = opt.ey * order + 1;
  nb_nodes_[2] = opt.ez * order + 1;

  const float spongex = opt.boundaries_size;
  const float spongey = opt.boundaries_size;
  const float spongez = opt.boundaries_size;
  const std::array<float, 3> sponge_size = {spongex, spongey, spongez};
  src_coord_[0] = opt.srcx;
  src_coord_[1] = opt.srcy;
  src_coord_[2] = opt.srcz;

  domain_size_[0] = opt.lx;
  domain_size_[1] = opt.ly;
  domain_size_[2] = opt.lz;

  rcv_coord_[0] = opt.rcvx;
  rcv_coord_[1] = opt.rcvy;
  rcv_coord_[2] = opt.rcvz;

  bool isModelOnNodes = opt.isModelOnNodes;
  isElastic_ = opt.isElastic;
  cout << boolalpha;
  bool isElastic = isElastic_;

  snapshots_opt = {opt.saveSnapshot, opt.snapshotInterval};
  snap_path_ = opt.snapshotPath;
  snapshot_save_binary_ = opt.snapshotSaveBinary;
  snapshot_quantisation_level_ = opt.snapshotQuantisationLevel;
  snapshot_rle_ = opt.snapshotRLE;
  snapshot_rle_threshold_ = opt.snapshotRLEThreshold;

  sismos_opt = {opt.saveSismos, opt.sismosInterval};
  sismos_positions_path_ = opt.sismosPosPath;
  snapshot_image_output_folder_ = opt.snapshotImageOutputFolder;
  if (opt.saveSnapshotImage)
  {
    std::filesystem::create_directories(snapshot_image_output_folder_);
    if (!std::filesystem::is_directory(snapshot_image_output_folder_))
      throw std::runtime_error(
          "Snapshot image output path is not a directory: " +
          snapshot_image_output_folder_);
  }
  const int firstAxis = opt.ppmPlane == "yz" ? 1 : 0;
  const int secondAxis = opt.ppmPlane == "xy" ? 1 : 2;
  const int fixedAxis =
      opt.ppmPlane == "xy" ? 2 : (opt.ppmPlane == "xz" ? 1 : 0);
  if (opt.ppmPosition >= 0.f && opt.ppmPosition > domain_size_[fixedAxis])
    throw std::invalid_argument("ppm-position is outside the selected axis");
  ppm_render_config_ = {
      .elementCounts = {nb_elements_[0], nb_elements_[1], nb_elements_[2]},
      .domainSizes = {domain_size_[0], domain_size_[1], domain_size_[2]},
      .firstAxis = firstAxis,
      .secondAxis = secondAxis,
      .fixedAxis = fixedAxis,
      .fixedPosition = opt.ppmPosition >= 0.f
                           ? opt.ppmPosition
                           : domain_size_[fixedAxis] * 0.5f,
      .width = opt.ppmWidth > 0 ? opt.ppmWidth : nb_nodes_[firstAxis],
      .height = opt.ppmHeight > 0 ? opt.ppmHeight : nb_nodes_[secondAxis],
      .palette = parseColorPalette(opt.ppmPalette),
      .runningNormalization = opt.ppmNormalization == "running",
      .fixedNormalization = opt.ppmNormalization == "fixed",
      .runningMax = 0.f,
      .fixedMax = opt.ppmVmax,
      .useKokkos = opt.parallel,
      .binary = opt.ppmBinary
    };

  sismos_output_file_ = opt.sismosOutputFile;
  sismos_time_interval_ = opt.sismosInterval;
  sismos_save_binary_ = opt.sismosSaveBinary;
  sismos_rle_ = opt.sismosRLE;
  sismos_rle_min_distance_ = opt.sismosRLEMinDistance;

  is_histogram_ = opt.saveHistogram;
  histogram_min_ = opt.histogramMin;
  histogram_max_ = opt.histogramMax;
  histogram_interval_ = opt.histogramInterval;
  histogram_file_ = opt.histogramFile;

  min_opt = {opt.saveMin, opt.minInterval};
  max_opt = {opt.saveMax, opt.maxInterval};
  mean_opt = {opt.saveMean, opt.meanInterval};
  variance_opt = {opt.saveVariance, opt.varianceInterval};
  snapshot_image_opt = {opt.saveSnapshotImage, opt.snapshotImageInterval};

  parallel_ = opt.parallel;

  const SolverFactory::methodType methodType = getMethod(opt.method);
  const SolverFactory::implemType implemType = getImplem(opt.implem);
  const SolverFactory::meshType meshType = getMesh(opt.mesh);
  const SolverFactory::modelLocationType modelLocation =
      isModelOnNodes ? SolverFactory::modelLocationType::OnNodes
                     : SolverFactory::modelLocationType::OnElements;
  const SolverFactory::physicType physicType =
      SolverFactory::physicType::Acoustic;

  float lx = domain_size_[0];
  float ly = domain_size_[1];
  float lz = domain_size_[2];
  int ex = nb_elements_[0];
  int ey = nb_elements_[1];
  int ez = nb_elements_[2];

  if (meshType == SolverFactory::Struct)
  {
    switch (order)
    {
      case 1: {
        model::CartesianStructBuilder<float, int, 1> builder(
            ex, lx, ey, ly, ez, lz, isModelOnNodes);
        m_mesh = builder.getModel();
        break;
      }
      case 2: {
        model::CartesianStructBuilder<float, int, 2> builder(
            ex, lx, ey, ly, ez, lz, isModelOnNodes);
        m_mesh = builder.getModel();
        break;
      }
      case 3: {
        model::CartesianStructBuilder<float, int, 3> builder(
            ex, lx, ey, ly, ez, lz, isModelOnNodes);
        m_mesh = builder.getModel();
        break;
      }
      default:
        throw std::runtime_error(
            "Order other than 1 2 3 is not supported (semproxy)");
    }
  }
  else if (meshType == SolverFactory::Unstruct)
  {
    model::CartesianParams<float, int> param(order, ex, ey, ez, lx, ly, lz,
                                             isModelOnNodes);
    model::CartesianUnstructBuilder<float, int> builder(param);
    m_mesh = builder.getModel();
  }
  else
  {
    throw std::runtime_error("Incorrect mesh type (SEMproxy ctor.)");
  }

  // time parameters
  if (opt.autodt)
  {
    float cfl_factor = (order == 2) ? 0.5 : 0.7;
    dt_ = find_cfl_dt(cfl_factor);
  }
  else
  {
    dt_ = opt.dt;
  }
  timemax_ = opt.timemax;
  num_sample_ = timemax_ / dt_;

  m_solver = SolverFactory::createSolver(methodType, implemType, meshType,
                                         modelLocation, physicType, order);
  m_solver->computeFEInit(*m_mesh, sponge_size, opt.surface_sponge,
                          opt.taper_delta);

  initFiniteElem();

  std::cout << "Number of node is " << m_mesh->getNumberOfNodes() << std::endl;
  std::cout << "Number of element is " << m_mesh->getNumberOfElements()
            << std::endl;
  std::cout << "Launching the Method " << opt.method << ", the implementation "
            << opt.implem << " and the mesh is " << opt.mesh << std::endl;
  std::cout << "Model is on " << (isModelOnNodes ? "nodes" : "elements")
            << std::endl;
  std::cout << "Physics type is " << (isElastic ? "elastic" : "acoustic")
            << std::endl;
  std::cout << "Order of approximation will be " << order << std::endl;
  std::cout << "Time step is " << dt_ << "s" << std::endl;
  std::cout << "Simulated time is " << timemax_ << "s" << std::endl;

  std::cout << "Snapshots are " << (snapshots_opt.is_used ? "enabled" : "disabled") << std::endl;

  if (snapshots_opt.is_used) {
    std::ostringstream filename;
    filename << snap_path_ ;
    snap_path_= filename.str();

    if (snapshot_save_binary_){
        snap_file_.open(snap_path_, std::ios::binary);
    } else {
        snap_file_.open(snap_path_);
    }
    if (!snap_file_.is_open())
      throw std::runtime_error("Unable to open snapshot file: " + snap_path_);

    std::cout << "Snapshots are generated each " << snapshots_opt.interval << "frame(s)" << std::endl;
    std::cout << "Snapshots are saved in \"" << snap_path_ << "\"" << std::endl;
  }

  std::cout << "Sismos are " << (sismos_opt.is_used ? "enabled" : "disabled") << std::endl;
  if (sismos_opt.is_used) {
    init_sismos();
    std::cout << "Loaded " << sismosPositions.size() << " sismos positions from \"" << sismos_positions_path_ << "\"" << std::endl;
    std::cout << "Sismos are generated each " << sismos_opt.interval << " frame(s)" << std::endl;
    std::cout << "Sismos are saved in \"" << sismos_output_file_ << "\"" << std::endl;
  }

  if (is_histogram_) {
    init_histogram();
    std::cout << "Histogram is enabled: " + histogram_file_ << std::endl;
  } else {
    std::cout << "Histogram is disabled" << std::endl;
  }

  if (!opt.controlPath.empty()) {
    control_path_ = opt.controlPath;
    std::cout << "Control file is enabled: " + control_path_ << std::endl;
  } else {
    std::cout << "Control file is disabled" << std::endl;
  }
}

void SEMproxy::run()
{
  time_point<system_clock> startComputeTime, startOutputTime, totalComputeTime,
      totalOutputTime;

  SEMsolverDataAcoustic solverData(i1, i2, myRHSTerm, pnGlobal, rhsElement,
                                   rhsWeights);

  std::chrono::steady_clock::duration snapshot_save_time{};

  std::chrono::steady_clock::duration sismos_save_time{};

  float min;
  std::chrono::steady_clock::duration min_computation_time{};

  std::chrono::steady_clock::duration max_computation_time{};

  int mean_iter = 0;
  std::chrono::steady_clock::duration mean_computation_time{};

  std::chrono::steady_clock::duration hist_computation_time{};

  float variance = 0;
  std::chrono::steady_clock::duration variance_computation_time{};

  std::chrono::steady_clock::duration ppm_save_time{};


  std::vector<int> operationOrder = {0, 1, 2, 3};
  std::mt19937 rng(std::random_device{}());

  std::vector<std::tuple<int, float>> rleData;
  if (sismos_opt.is_used && sismos_save_binary_ && sismos_rle_) {
      for (int posIdx = 0; posIdx < sismosPositions.size(); posIdx++){
          rleData.push_back(make_tuple(-1, 0));
      }
  }
  ///////////////////////////////////////////////////////////////////////////////
  for (int indexTimeSample = 0; indexTimeSample < num_sample_; indexTimeSample++)
  {
    control_update(indexTimeSample);

    startComputeTime = system_clock::now();
    m_solver->computeOneStep(dt_, indexTimeSample, solverData);
    totalComputeTime += system_clock::now() - startComputeTime;

    startOutputTime = system_clock::now();

    if (indexTimeSample % 50 == 0)
    {
      m_solver->outputSolutionValues(indexTimeSample, i1, rhsElement[0],
                                     pnGlobal, "pnGlobal");
    }

    // Save pressure at receiver
    const int order = m_mesh->getOrder();

    float varnp1 = 0.0;
    for (int i = 0; i < order + 1; i++)
    {
      for (int j = 0; j < order + 1; j++)
      {
        for (int k = 0; k < order + 1; k++)
        {
          int nodeIdx = m_mesh->globalNodeIndex(rhsElementRcv[0], i, j, k);
          int globalNodeOnElement =
              i + j * (order + 1) + k * (order + 1) * (order + 1);
          varnp1 +=
              pnGlobal(nodeIdx, i2) * rhsWeightsRcv(0, globalNodeOnElement);
        }
      }
    }

    pnAtReceiver(0, indexTimeSample) = varnp1;

    if (snapshots_opt.test(indexTimeSample)){
        auto t0 = std::chrono::steady_clock::now();
        snapshot_rle_ = m_solver->saveSnapshot(indexTimeSample, i1, pnGlobal, snapshot_save_binary_, snapshot_quantisation_level_, snapshot_rle_, snapshot_rle_threshold_, parallel_, snap_file_);
        auto t1 = std::chrono::steady_clock::now();
        snapshot_save_time += (t1 - t0);
    }

    if (sismos_opt.test(indexTimeSample)){
        auto t0 = std::chrono::steady_clock::now();
        m_solver->saveSismos(indexTimeSample, num_sample_, i1, pnGlobal, sismosPositions, sismosNodeIdx, sismos_save_binary_, sismos_rle_, sismos_rle_min_distance_, rleData, sismos_file_);
        auto t1 = std::chrono::steady_clock::now();
        sismos_save_time += (t1 - t0);
    }

    std::shuffle(operationOrder.begin(), operationOrder.end(), rng);
    for (int op : operationOrder)
    {
      if (op == 0 && min_opt.test(indexTimeSample))
      {
        auto t0 = std::chrono::steady_clock::now();
        float local_min = m_solver->computeMin(i1, pnGlobal, parallel_);
        if (indexTimeSample == 0 || local_min < min) min = local_min;
        Kokkos::fence();
        auto t1 = std::chrono::steady_clock::now();
        min_computation_time += (t1 - t0);
      }

      else if (op == 1 && max_opt.test(indexTimeSample))
      {
        auto t0 = std::chrono::steady_clock::now();
        float local_max = m_solver->computeMax(i1, pnGlobal, parallel_);
        if (indexTimeSample == 0 || local_max > max) max = local_max;
        Kokkos::fence();
        auto t1 = std::chrono::steady_clock::now();
        max_computation_time += (t1 - t0);
      }

      else if (op == 2 && mean_opt.test(indexTimeSample))
      {
        auto t0 = std::chrono::steady_clock::now();
        float local_mean = m_solver->computeMean(i1, pnGlobal, parallel_);
        mean += (local_mean - mean) / (++mean_iter);
        Kokkos::fence();
        auto t1 = std::chrono::steady_clock::now();
        mean_computation_time += (t1 - t0);
      }
      else if (op == 3 && variance_opt.test(indexTimeSample))
      {
        auto t0 = std::chrono::steady_clock::now();
        variance = m_solver->computeVariance(i1, pnGlobal, parallel_);
        Kokkos::fence();
        auto t1 = std::chrono::steady_clock::now();
        variance_computation_time += (t1 - t0);
      }
    }

    if (snapshot_image_opt.test(indexTimeSample))
    {
        auto t0 = std::chrono::steady_clock::now();
        savePpmImage(snapshot_image_output_folder_, indexTimeSample, pnGlobal, i1,
                   m_mesh->getOrder(), ppm_render_config_,
                   [this](float x, float y, float z) {
                     return getPressureAtPoint(x, y, z);
                   });
        auto t1 = std::chrono::steady_clock::now();
        ppm_save_time += (t1 - t0);
    }

    if(is_histogram_)
    {
        auto t0 = std::chrono::steady_clock::now();
        m_solver->updateHistogram(i1, pnGlobal, histo, parallel_);
        auto t1 = std::chrono::steady_clock::now();
        hist_computation_time += (t1 - t0);
    }

    swap(i1, i2);

    auto tmp = solverData.m_i1;
    solverData.m_i1 = solverData.m_i2;
    solverData.m_i2 = tmp;

    totalOutputTime += system_clock::now() - startOutputTime;
  }
  ///////////////////////////////////////////////////////////////////////////////

  if (snapshots_opt.is_used){
    snap_file_.close();
    std::cout << "------------------------------------------------\n" << std::endl;
    std::cout << "Snapshot save time: " << std::chrono::duration_cast<std::chrono::milliseconds>(snapshot_save_time).count() << "ms" << std::endl;
  }

  if (sismos_opt.is_used){
      sismos_file_.close();
      std::cout << "------------------------------------------------\n" << std::endl;
      std::cout << "Sismos save time: " << std::chrono::duration_cast<std::chrono::milliseconds>(sismos_save_time).count() << "ms" << std::endl;
  }

  if(snapshot_image_opt.is_used) {
 	std::cout << "------------------------------------------------\n" << std::endl;
  	std::cout << "PPM slice save time: " << std::chrono::duration_cast<std::chrono::milliseconds>(ppm_save_time).count() << "ms" << std::endl;
  }

  if (min_opt.is_used || max_opt.is_used || mean_opt.is_used ||
      variance_opt.is_used)
  {
    std::cout << "------------------------------------------------\n"
              << std::endl;
    if (min_opt.is_used)
    {
      std::cout << "Min: " << min << std::endl;
      std::cout << "Min computation time: "
                << std::chrono::duration_cast<std::chrono::milliseconds>(
                       min_computation_time)
                       .count()
                << "ms" << std::endl;
    }
    if (max_opt.is_used)
    {
      std::cout << "Max: " << max << std::endl;
      std::cout << "Max computation time: "
                << std::chrono::duration_cast<std::chrono::milliseconds>(
                       max_computation_time)
                       .count()
                << "ms" << std::endl;
    }
    if (mean_opt.is_used)
    {
      std::cout << "Mean: " << mean << std::endl;
      std::cout << "Mean computation time: "
                << std::chrono::duration_cast<std::chrono::milliseconds>(
                       mean_computation_time)
                       .count()
                << "ms" << std::endl;
    }
    if (variance_opt.is_used)
    {
      std::cout << "Variance: " << variance << std::endl;
      std::cout << "Variance computation time: "
                << std::chrono::duration_cast<std::chrono::milliseconds>(
                       variance_computation_time)
                       .count()
                << "ms" << std::endl;
    }
  }

  if (is_histogram_){
    std::cout << "------------------------------------------------\n" << std::endl;
    auto t0 = std::chrono::steady_clock::now();
    histo.save(histogram_file_);
    auto t1 = std::chrono::steady_clock::now();
    hist_computation_time += (t1 - t0);

    std::cout << "Histogram commutation time: " << std::chrono::duration_cast<std::chrono::milliseconds>(hist_computation_time).count() << "ms" << std::endl;
  }

  float kerneltime_ms = time_point_cast<microseconds>(totalComputeTime)
                            .time_since_epoch()
                            .count();
  float outputtime_ms =
      time_point_cast<microseconds>(totalOutputTime).time_since_epoch().count();

  cout << "------------------------------------------------ " << endl;
  cout << "\n---- Elapsed Kernel Time : " << kerneltime_ms / 1E6 << " seconds."
       << endl;
  cout << "---- Elapsed Output Time : " << outputtime_ms / 1E6 << " seconds."
       << endl;
  cout << "------------------------------------------------ " << endl;
}

// Initialize arrays
void SEMproxy::init_arrays()
{
  cout << "Allocate host memory for source and pressure values ..." << endl;

  rhsElement = allocateVector<vectorInt>(myNumberOfRHS, "rhsElement");
  rhsWeights = allocateArray2D<arrayReal>(
      myNumberOfRHS, m_mesh->getNumberOfPointsPerElement(), "RHSWeight");
  myRHSTerm = allocateArray2D<arrayReal>(myNumberOfRHS, num_sample_, "RHSTerm");
  pnGlobal =
      allocateArray2D<arrayReal>(m_mesh->getNumberOfNodes(), 2, "pnGlobal");
  pnAtReceiver = allocateArray2D<arrayReal>(1, num_sample_, "pnAtReceiver");
  // Receiver
  rhsElementRcv = allocateVector<vectorInt>(1, "rhsElementRcv");
  rhsWeightsRcv = allocateArray2D<arrayReal>(
      1, m_mesh->getNumberOfPointsPerElement(), "RHSWeightRcv");
}

// load the sismos positions from a csv file with "," as separator
// culumns: x, y, z (in this exact order).
// the header can be anything, it will be ignored.
void SEMproxy::init_sismos()
{
  if (sismos_positions_path_.empty()) return;

  std::ifstream pos_input(sismos_positions_path_);

  if (!pos_input)
    throw std::runtime_error("Unable to open sismos position file: " +
                             sismos_positions_path_);

  std::string line_buffer;

  std::getline(pos_input, line_buffer);  // Skip the header

  while (std::getline(pos_input, line_buffer))
  {
    std::stringstream line_stream(line_buffer);
    std::string entry;
    std::array<float, 3> row;
    int node = -1;

    for (int i = 0; i < 3; i++)
    {
      if (!std::getline(line_stream, entry, ','))
      {
        throw std::runtime_error("Invalid sismos position file format");
      }
      row[i] = std::stod(entry);
    }

    for (int nodeIdx = 0; nodeIdx < m_mesh->getNumberOfNodes(); nodeIdx++)
    {
      if (m_mesh->nodeCoord(nodeIdx, 0) == row[0] &&
          m_mesh->nodeCoord(nodeIdx, 1) == row[1] &&
          m_mesh->nodeCoord(nodeIdx, 2) == row[2])
      {
        node = nodeIdx;
        break;
      }
    }
    sismosPositions.push_back(row);
    sismosNodeIdx.push_back(node);

    if (node == -1)
    {
      std::cerr << "Node " << row[0] << ',' << row[1] << ',' << row[2]
                << " ignored as it doesn't correspond to a node (interpolation "
                   "is not implemented)\n";
    }
  }

  sismos_file_.open(sismos_output_file_);
  if (!sismos_file_)
    throw std::runtime_error("Unable to open sismos save file: " + sismos_output_file_);
}

void SEMproxy::init_histogram()
{
    histo.min = histogram_min_;
    histo.max = histogram_max_;
    histo.interval = histogram_interval_;
    histo.len = static_cast<int>(std::ceil((histo.max - histo.min) / histo.interval));

    histo.array = Kokkos::View<int*>("Histogram", histo.len);
    Kokkos::deep_copy(histo.array, 0);

    if (parallel_)
    {
      histo.nodesPerBloc = 256;
      histo.blocsNumber = (m_mesh->getNumberOfNodes() + histo.nodesPerBloc - 1) / histo.nodesPerBloc;

      histo.partial = Kokkos::View<int**>("PartialHistogram", histo.blocsNumber, histo.len);
      Kokkos::deep_copy(histo.partial, 0);
    }
}

void SEMproxy::control_update(const int indexTimeSample)
{
  if (control_path_.empty()) {
    return;
  }

  std::error_code error_code;
  std::filesystem::file_time_type current_mod_time = std::filesystem::last_write_time(control_path_, error_code);

  if (error_code) {
      throw std::runtime_error("Unable to open control file: " + control_path_);
  }

  if (control_last_mod_time_.has_value() && (current_mod_time == control_last_mod_time_.value())) {
      return;
  }

  std::ifstream control_file(control_path_);

  if (!control_file) {
      throw std::runtime_error("Unable to open control file: " + control_path_);
  }

  std::string control_line;

  std::cout << "" << std::endl;
  std::cout << "-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-" << std::endl;
  std::cout << "Updating program parameters from control file..." << std::endl;

  while (std::getline(control_file, control_line)) {

    if (control_line.empty() || control_line[0] == '#') {
        continue;
    }

    std::istringstream iss(control_line);
    std::string key;
    std::string value;

    if (std::getline(iss, key, '=') && std::getline(iss, value)) {

      if (key == "stop" && (value == "yes" || value == "y" || value == "true" || value == "t"))
        num_sample_ = indexTimeSample;

      else if (key == "snapshots-interval")
        snapshots_opt.interval = std::stoi(value);
      else if (key == "sismos-interval")
        sismos_opt.interval = std::stoi(value);

      else if (key == "min-interval")
        min_opt.interval = std::stoi(value);
      else if (key == "max-interval")
        max_opt.interval = std::stoi(value);
      else if (key == "mean-interval")
        mean_opt.interval = std::stoi(value);
      else if (key == "variance-interval")
        variance_opt.interval = std::stoi(value);

      else if (key == "snapshot-image-interval")
        snapshot_image_opt.interval = std::stoi(value);
    }
  }

  control_file.close();
  control_last_mod_time_ = current_mod_time;

  std::cout << "Program parameters successfully updated" << std::endl;
  std::cout << "-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-" << std::endl;
  std::cout << "" << std::endl;
}

// Initialize sources
void SEMproxy::init_source()
{
  arrayReal myRHSLocation = allocateArray2D<arrayReal>(1, 3, "RHSLocation");
  // std::cout << "All source are currently are coded on element 50." <<
  // std::endl;
  std::cout << "All source are currently are coded on middle element."
            << std::endl;
  int ex = nb_elements_[0];
  int ey = nb_elements_[1];
  int ez = nb_elements_[2];

  int lx = domain_size_[0];
  int ly = domain_size_[1];
  int lz = domain_size_[2];

  // Get source element index

  int source_index = floor((src_coord_[0] * ex) / lx) +
                     floor((src_coord_[1] * ey) / ly) * ex +
                     floor((src_coord_[2] * ez) / lz) * ey * ex;

  for (int i = 0; i < 1; i++)
  {
    rhsElement[i] = source_index;
  }

  // Get coordinates of the corners of the sourc element
  float cornerCoords[8][3];
  int I = 0;
  int nodes_corner[2] = {0, m_mesh->getOrder()};
  for (int k : nodes_corner)
  {
    for (int j : nodes_corner)
    {
      for (int i : nodes_corner)
      {
        int nodeIdx = m_mesh->globalNodeIndex(rhsElement[0], i, j, k);
        cornerCoords[I][0] = m_mesh->nodeCoord(nodeIdx, 0);
        cornerCoords[I][2] = m_mesh->nodeCoord(nodeIdx, 2);
        cornerCoords[I][1] = m_mesh->nodeCoord(nodeIdx, 1);
        I++;
      }
    }
  }

  // initialize source term
  vector<float> sourceTerm =
      myUtils.computeSourceTerm(num_sample_, dt_, f0, sourceOrder);
  for (int j = 0; j < num_sample_; j++)
  {
    myRHSTerm(0, j) = sourceTerm[j];
    if (j % 100 == 0)
      cout << "Sample " << j << "\t: sourceTerm = " << sourceTerm[j] << endl;
  }

  // get element number of source term
  myElementSource = rhsElement[0];
  cout << "Element number for the source location: " << myElementSource << endl;

  int order = m_mesh->getOrder();

  switch (order)
  {
    case 1:
      SourceAndReceiverUtils::ComputeRHSWeights<1>(cornerCoords, src_coord_,
                                                   rhsWeights);
      break;
    case 2:
      SourceAndReceiverUtils::ComputeRHSWeights<2>(cornerCoords, src_coord_,
                                                   rhsWeights);
      break;
    case 3:
      SourceAndReceiverUtils::ComputeRHSWeights<3>(cornerCoords, src_coord_,
                                                   rhsWeights);
      break;
    default:
      throw std::runtime_error("Unsupported order: " + std::to_string(order));
  }

  // Receiver computation
  int receiver_index = floor((rcv_coord_[0] * ex) / lx) +
                       floor((rcv_coord_[1] * ey) / ly) * ex +
                       floor((rcv_coord_[2] * ez) / lz) * ey * ex;

  for (int i = 0; i < 1; i++)
  {
    rhsElementRcv[i] = receiver_index;
  }

  // Get coordinates of the corners of the receiver element
  float cornerCoordsRcv[8][3];
  I = 0;
  for (int k : nodes_corner)
  {
    for (int j : nodes_corner)
    {
      for (int i : nodes_corner)
      {
        int nodeIdx = m_mesh->globalNodeIndex(rhsElementRcv[0], i, j, k);
        cornerCoordsRcv[I][0] = m_mesh->nodeCoord(nodeIdx, 0);
        cornerCoordsRcv[I][2] = m_mesh->nodeCoord(nodeIdx, 2);
        cornerCoordsRcv[I][1] = m_mesh->nodeCoord(nodeIdx, 1);
        I++;
      }
    }
  }

  switch (order)
  {
    case 1:
      SourceAndReceiverUtils::ComputeRHSWeights<1>(cornerCoordsRcv, rcv_coord_,
                                                   rhsWeightsRcv);
      break;
    case 2:
      SourceAndReceiverUtils::ComputeRHSWeights<2>(cornerCoordsRcv, rcv_coord_,
                                                   rhsWeightsRcv);
      break;
    case 3:
      SourceAndReceiverUtils::ComputeRHSWeights<3>(cornerCoordsRcv, rcv_coord_,
                                                   rhsWeightsRcv);
      break;
    default:
      throw std::runtime_error("Unsupported order: " + std::to_string(order));
  }
}

SolverFactory::implemType SEMproxy::getImplem(string implemArg)
{
  if (implemArg == "makutu") return SolverFactory::MAKUTU;
  if (implemArg == "shiva") return SolverFactory::SHIVA;

  throw std::invalid_argument(
      "Implentation type does not follow any valid type.");
}

SolverFactory::meshType SEMproxy::getMesh(string meshArg)
{
  if (meshArg == "cartesian") return SolverFactory::Struct;
  if (meshArg == "ucartesian") return SolverFactory::Unstruct;

  std::cout << "Mesh type found is " << meshArg << std::endl;
  throw std::invalid_argument("Mesh type does not follow any valid type.");
}

SolverFactory::methodType SEMproxy::getMethod(string methodArg)
{
  if (methodArg == "sem") return SolverFactory::SEM;
  if (methodArg == "dg") return SolverFactory::DG;

  throw std::invalid_argument("Method type does not follow any valid type.");
}

float SEMproxy::find_cfl_dt(float cfl_factor)
{
  float sqrtDim3 = 1.73;  // to change for 2d
  float min_spacing = m_mesh->getMinSpacing();
  float v_max = m_mesh->getMaxSpeed();

  float dt = cfl_factor * min_spacing / (sqrtDim3 * v_max);

  return dt;
}
