//************************************************************************
//   proxy application v.0.0.1
//
//  semproxy.hpp: the main interface of SEM proxy application
//
//************************************************************************

#ifndef SEMPROXY_HPP_
#define SEMPROXY_HPP_

#include <data_type.h>
#include <model_struct.h>
#include <model_unstruct.h>
#include <solver_factory.h>
#include <utils.h>

#include <memory>
#include <string>
#include <variant>
#include "ppm.h"


#include "sem_proxy_options.h"
#include "histogram.h"

struct interval_option {
  bool is_used;
  int interval;

  bool test(int frame){
    return is_used && (frame % interval == 0);
  }
};
#include "welford_variance.h"

/**
 * @class SEMproxy
 */

class SEMproxy
{
 public:
  /**
   * @brief Constructor of the SEMproxy class
   */
  SEMproxy(const SemProxyOptions& cfg);

  /**
   * @brief Destructor of the SEMproxy class
   */
  ~SEMproxy() {};

  /**
   * @brief Initialize the simulation.
   * @post run()
   */
  void initFiniteElem()
  {
    init_arrays();
    init_source();
  };

  /**
   * @brief Run the simulation.
   * @pre This must be called after init()
   * @post Optional printout performance resutls
   */
  void run();
  float getPressureAtPoint(float x, float y, float z) const;

  /**
   * @brief Computes optimal time step using CFL stability condition for seismic
   * wave propagation
   *
   * Calculates the maximum stable time step for explicit finite difference
   * schemes using the CFL condition: dt ≤ CFL_factor × min_spacing / (√D ×
   * v_max) where D is the number of dimension.
   *
   * @param cfl_factor Stability factor (0.5-0.7 for 2nd-order, 0.3-0.4 for
   * higher-order schemes)
   * @return dt the max timestep.
   *
   * @note Typical values: 0.5-0.7 for 2nd-order, 0.3-0.4 for higher-order
   * schemes
   * @warning Must be called before time-stepping loop to ensure numerical
   * stability
   *
   */
  float find_cfl_dt(float cfl_factor);

  void saveSnapshot(int timestep);

 private:
  int i1 = 0;
  int i2 = 1;

  // proper to cartesian mesh
  // or any structured mesh
  int nb_elements_[3] = {0};
  int nb_nodes_[3] = {0};
  std::array<float, 3> src_coord_ = {0};
  std::array<float, 3> rcv_coord_ = {0};
  float domain_size_[3] = {0};

  // snapshots
  interval_option snapshots_opt;
  std::string snap_path_;
  std::ofstream snap_file_;
  bool snapshot_save_binary_;
  int snapshot_quantisation_level_;
  bool snapshot_rle_;
  float snapshot_rle_threshold_;

  // sismo
  interval_option sismos_opt;
  std::string sismos_positions_path_;
  std::string snapshot_image_output_folder_;
  PpmRenderConfig ppm_render_config_;
  std::string sismos_output_file_;
  std::ofstream sismos_file_;
  int sismos_time_interval_;
  bool sismos_save_binary_;
  bool sismos_rle_;
  float sismos_rle_min_distance_;

  // histogram
  bool is_histogram_;
  double histogram_min_;
  double histogram_max_;
  double histogram_interval_;
  std::string histogram_file_;

  // min, max, mean
  interval_option min_opt;
  interval_option max_opt;
  interval_option mean_opt;
  interval_option variance_opt;
  interval_option snapshot_image_opt;

  bool parallel_;

  std::string control_path_;
  std::optional<std::filesystem::file_time_type> control_last_mod_time_;

  // physics
  bool isElastic_;

  // time parameters
  float dt_;
  float timemax_;
  int num_sample_;
  // source parameters
  const int myNumberOfRHS = 1;
  const float f0 = 5.;
  const int sourceOrder = 2;
  int myElementSource = 0;


  float max = 0;
  float min = 0;
  float mean = 0;

  std::shared_ptr<model::ModelApi<float, int>> m_mesh;
  std::unique_ptr<SEMSolverBase> m_solver;
  SolverUtils myUtils;

  // arrays
  arrayReal myRHSTerm;
  arrayReal pnGlobal;
  vectorInt rhsElement;
  vectorInt rhsElementRcv;
  arrayReal rhsWeights;
  arrayReal rhsWeightsRcv;
  arrayReal pnAtReceiver;
  std::vector<std::array<float, 3>> sismosPositions;
  std::vector<int> sismosNodeIdx;

  histogram histo;

  // initialize source and RHS
  void init_source();

  // allocate arrays and vectors
  void init_arrays();

  // read the sismos from a file to an array containing their coordinates
  void init_sismos();

  // initialize the necessary structures and variables for histogram
  void init_histogram();

  // update program parameters based on control file
  void control_update(const int indexTimeSample);

  // private methods to pars argv options
  int getPhysic(string physicArg);

  SolverFactory::implemType getImplem(string implemArg);
  SolverFactory::methodType getMethod(string methodArg);
  SolverFactory::meshType getMesh(string meshArg);
};

#endif /* SEMPROXY_HPP_ */
