#include <data_type.h>

#include <array>
#include <cstdlib>

#include <sstream>
#include <iomanip>

#include "fe/Integrals.hpp"
#include "sem_solver_acoustic.h"

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    computeFEInit(model::ModelApi<float, int> &mesh_in,
                  const std::array<float, 3> &sponge_size,
                  const bool surface_sponge, const float taper_delta)
{
  if (auto *typed_mesh = dynamic_cast<MESH_TYPE *>(&mesh_in))
  {
    m_mesh = *typed_mesh;
  }
  else
  {
    throw std::runtime_error("Incompatible mesh type in solver");
  }

  sponge_size_[0] = sponge_size[0];
  sponge_size_[1] = sponge_size[1];
  sponge_size_[2] = sponge_size[2];
  surface_sponge_ = surface_sponge;
  taper_delta_ = taper_delta;

  allocateFEarrays();
  initFEarrays();
  computeGlobalMassMatrix();
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    computeOneStep(const float &dt, const int &timeSample,
                   SolverBase::DataStruct &data)
{
  // Cast to the specific DataStruct type
  auto &myData = dynamic_cast<SEMsolverDataAcoustic &>(data);

  int const &i1 = myData.m_i1;
  int const &i2 = myData.m_i2;
  ARRAY_REAL_VIEW const &rhsTerm = myData.m_rhsTerm;
  ARRAY_REAL_VIEW const &pnGlobal = myData.m_pnGlobal;
  VECTOR_INT_VIEW const &rhsElement = myData.m_rhsElement;
  ARRAY_REAL_VIEW const &rhsWeights = myData.m_rhsWeights;

  resetGlobalVectors(m_mesh.getNumberOfNodes());
  FENCE
  applyRHSTerm(timeSample, dt, i2, rhsTerm, rhsElement, rhsWeights);
  FENCE
  computeElementContributions(i2, pnGlobal);
  FENCE
  updatePressureField(dt, i1, i2, pnGlobal);
  FENCE
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE,
                       IS_MODEL_ON_NODES>::resetGlobalVectors(int numNodes)
{
  LOOPHEAD(numNodes, i) { yGlobal[i] = 0; }
  LOOPEND
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    applyRHSTerm(int timeSample, float dt, int i2,
                 const ARRAY_REAL_VIEW &rhsTerm,
                 const VECTOR_INT_VIEW &rhsElement,
                 const ARRAY_REAL_VIEW &rhsWeights)
{
  float const dt2 = dt * dt;
  int nb_rhs_element = rhsElement.extent(0);
  LOOPHEAD(nb_rhs_element, i)
  {
    for (int z = 0; z < ORDER + 1; z++)
    {
      for (int y = 0; y < ORDER + 1; y++)
      {
        for (int x = 0; x < ORDER + 1; x++)
        {
          int localNodeId = x + y * (ORDER + 1) + z * (ORDER + 1) * (ORDER + 1);
          int nodeRHS = m_mesh.globalNodeIndex(rhsElement[i], x, y, z);
          float source = rhsTerm(i, timeSample) * rhsWeights(i, localNodeId);
          yGlobal(nodeRHS) -= source;
        }
      }
    }
  }
  LOOPEND
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    computeElementContributions(int i2, const ARRAY_REAL_VIEW &pnGlobal)
{
  MAINLOOPHEAD(m_mesh.getNumberOfElements(), elementNumber)

  // Guard for extra threads (Kokkos might launch more than needed)
  if (elementNumber >= m_mesh.getNumberOfElements()) return;

  float pnLocal[nPointsElement] = {0};
  float Y[nPointsElement] = {0};

  int dim = m_mesh.getOrder() + 1;
  for (int i = 0; i < m_mesh.getNumberOfPointsPerElement(); ++i)
  {
    int x = i % dim;
    int z = (i / dim) % dim;
    int y = i / (dim * dim);
    int const globalIdx = m_mesh.globalNodeIndex(elementNumber, x, y, z);
    pnLocal[i] = pnGlobal(globalIdx, i2);
  }

  float cornerCoords[8][3];
  int I = 0;
  int nodes_corner[2] = {0, m_mesh.getOrder()};
  for (int k : nodes_corner)
  {
    for (int j : nodes_corner)
    {
      for (int i : nodes_corner)
      {
        int nodeIdx = m_mesh.globalNodeIndex(elementNumber, i, j, k);
        cornerCoords[I][0] = m_mesh.nodeCoord(nodeIdx, 0);
        cornerCoords[I][2] = m_mesh.nodeCoord(nodeIdx, 2);
        cornerCoords[I][1] = m_mesh.nodeCoord(nodeIdx, 1);
        I++;
      }
    }
  }

  real_t inv_density = 0.0f;
  if constexpr (!IS_MODEL_ON_NODES)
  {
    inv_density = 1.0f / m_mesh.getModelRhoOnElement(elementNumber);
  }

  INTEGRAL_TYPE::computeStiffnessTerm(
      cornerCoords, [&](const int qa, const int qb, const int qc, const int i,
                        const int j, const real_t val) {
        if constexpr (IS_MODEL_ON_NODES)
        {
          int const gIndex = m_mesh.globalNodeIndex(elementNumber, qa, qb, qc);
          inv_density = 1.0f / m_mesh.getModelRhoOnNodes(gIndex);
        }
        float localIncrement = inv_density * val * pnLocal[j];
        Y[i] += localIncrement;
      });

  for (int i = 0; i < m_mesh.getNumberOfPointsPerElement(); ++i)
  {
    int x = i % dim;
    int z = (i / dim) % dim;
    int y = i / (dim * dim);
    int const gIndex = m_mesh.globalNodeIndex(elementNumber, x, y, z);
    ATOMICADD(yGlobal[gIndex], Y[i]);
  }

  MAINLOOPEND
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    updatePressureField(float dt, int i1, int i2,
                        const ARRAY_REAL_VIEW &pnGlobal)
{
  float const dt2 = dt * dt;
  LOOPHEAD(m_mesh.getNumberOfNodes(), I)
  {
    pnGlobal(I, i1) = 2 * pnGlobal(I, i2) - pnGlobal(I, i1) -
                      dt2 * yGlobal[I] / massMatrixGlobal[I];
    pnGlobal(I, i1) *= spongeTaperCoeff(I);
    pnGlobal(I, i2) *= spongeTaperCoeff(I);
  }
  LOOPEND
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    outputSolutionValues(const int &indexTimeStep, int &i1,
                         int &myElementSource,
                         const ARRAY_REAL_VIEW &fieldGlobal,
                         const char *fieldName)  // ← Nouveau paramètre
{
  cout << "TimeStep=" << indexTimeStep << ";  " << fieldName
       << " @ elementSource location " << myElementSource
       << " after computeOneStep = "
       << fieldGlobal(m_mesh.globalNodeIndex(myElementSource, 0, 0, 0), i1)
       << endl;
}

template <typename INT_TYPE, typename FLOAT_TYPE>
INT_TYPE quantise(FLOAT_TYPE value, FLOAT_TYPE min, FLOAT_TYPE max){
    return (value - min) * ((1 << (sizeof(INT_TYPE)*8)) - 1) / (max - min);
}

struct RleStats {
    std::size_t bytes_written = 0;
    std::size_t bytes_without_rle = 0;
};

template <typename T, typename Getter>
RleStats writeRle(std::ostream &file, int numberOfNodes, Getter &&getValue) {
    RleStats stats;
    stats.bytes_without_rle = sizeof(T) * numberOfNodes;

    T lastValue{};
    std::int32_t count = 0;

    auto flush = [&] {
        file.write(reinterpret_cast<const char *>(&lastValue), sizeof(lastValue));
        file.write(reinterpret_cast<const char *>(&count), sizeof(count));
        stats.bytes_written += sizeof(lastValue) + sizeof(count);
    };

    for (int node = 0; node < numberOfNodes; ++node){
        const T value = getValue(node);
        if (count == 0){
            lastValue = value;
            count = 1;
        } else if (value == lastValue) {
            count++;
        } else {
            flush();
            lastValue = value;
            count = 1;
        }
    }

    if (count > 0) flush();

    return stats;
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
bool SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    saveSnapshot(const int &indexTimeStep,
                 int &i1,
                 const ARRAY_REAL_VIEW &fieldGlobal,
                 bool saveBinary,
                 int quantisationLevel,
                 bool rle,
                 float rle_threshold,
                 const bool parallelMinMax,
                 std::ofstream &file)
{

    bool current_rle_status = rle;
    if (!saveBinary){
        if (indexTimeStep == 0){
            file << "iteration,node_id,x,y,z,pressure\n";
        }
        const int numberOfNodes = m_mesh.getNumberOfNodes();

        for (int node = 0; node < numberOfNodes; ++node) {
            const auto x = m_mesh.nodeCoord(node, 0);
            const auto y = m_mesh.nodeCoord(node, 1);
            const auto z = m_mesh.nodeCoord(node, 2);
            const auto pressure = fieldGlobal(node, i1);
            file << indexTimeStep << ',' << node << ',' << x << ',' << y << ',' << z << ',' << pressure << '\n';
        }
    } else {
        const auto pressure_min = computeMin(i1, fieldGlobal, parallelMinMax);
        const auto pressure_max = computeMax(i1, fieldGlobal, parallelMinMax);
        const unsigned int numberOfNodes = m_mesh.getNumberOfNodes();

        // The binary file is in 3 parts
        // - A header containing some info on data sizes, quantisation level, if rle is enabled, and the number of nodes
        // - The correspondance between node index and coordinates
        // - The measured pressures for each node at each iteration

        if (indexTimeStep == 0){

            // The header
            char coord_data_size = sizeof(m_mesh.nodeCoord(0, 0));
            char quantisationLevelChar = quantisationLevel;
            char pressure_data_size = sizeof(fieldGlobal(0, i1));
            if (quantisationLevel != 0){
                pressure_data_size = quantisationLevel / 8;
            }

            file.write(reinterpret_cast<const char*>(&coord_data_size), sizeof(coord_data_size));
            file.write(reinterpret_cast<const char*>(&pressure_data_size), sizeof(pressure_data_size));
            file.write(reinterpret_cast<const char *>(&quantisationLevelChar), sizeof(quantisationLevelChar));
            file.write(reinterpret_cast<const char *>(&numberOfNodes), sizeof(numberOfNodes));


            // node index to coordinates (<node1x><node1y><node1z><node2x>...)
            for (int node = 0; node < numberOfNodes; ++node) {
                const auto x = m_mesh.nodeCoord(node, 0);
                const auto y = m_mesh.nodeCoord(node, 1);
                const auto z = m_mesh.nodeCoord(node, 2);
                file.write(reinterpret_cast<const char *>(&x), sizeof(x));
                file.write(reinterpret_cast<const char *>(&y), sizeof(y));
                file.write(reinterpret_cast<const char *>(&z), sizeof(z));
            }
        }

        char rle_enabled = rle;
        file.write(reinterpret_cast<const char *>(&rle_enabled), sizeof(rle_enabled));
        file.write(reinterpret_cast<const char *>(&pressure_min), sizeof(pressure_min));
        file.write(reinterpret_cast<const char *>(&pressure_max), sizeof(pressure_max));
        file.write(reinterpret_cast<const char *>(&indexTimeStep), sizeof(indexTimeStep));
        if (rle){
            RleStats stats;

            // Each iteration has the form <rle_enabled><pressure_min><pressure_max><indexTimeStep><pressureValue1><pressureCount1><pressureValue2><pressureCount2>...
            switch (quantisationLevel) {
                case 0:
                    stats = writeRle<float>(file, numberOfNodes, [&](int node) {
                            return fieldGlobal(node, i1);
                            });
                    break;
                case 8:
                    stats = writeRle<unsigned char>(file, numberOfNodes, [&](int node){
                            return quantise<unsigned char, const float>(fieldGlobal(node, i1), pressure_min, pressure_max);
                            });
                    break;
                case 16:
                    stats = writeRle<unsigned short>(file, numberOfNodes, [&](int node){
                            return quantise<unsigned short, const float>(fieldGlobal(node, i1), pressure_min, pressure_max);
                            });
                    break;
            }

            std::cout << "Bytes written: " << stats.bytes_written << std::endl;
            std::cout << "Bytes written without rle: " << stats.bytes_without_rle<< std::endl;
            std::cout << "RLE Compression ratio: " << (float)stats.bytes_written/ stats.bytes_without_rle << std::endl;
            if ((float)stats.bytes_written/ stats.bytes_without_rle > rle_threshold){
                current_rle_status = false;
                std::cout << "RLE compression disabled because compression factor is above " << rle_threshold << std::endl;
            }
        } else {
            // Each iteration has the form <rle_disabled><pressure_min><pressure_max><indexTimeStep><pressureNode1><pressureNode2>...
            for (int node = 0; node < numberOfNodes; ++node) {
                const auto pressure = fieldGlobal(node, i1);
                if (quantisationLevel == 0){
                    file.write(reinterpret_cast<const char *>(&pressure), sizeof(pressure));
                } else  if (quantisationLevel == 8) {
                    const unsigned char pressure_quantised = quantise<unsigned char, const float>(pressure, pressure_min, pressure_max);
                    file.write(reinterpret_cast<const char *>(&pressure_quantised), sizeof(pressure_quantised));
                } else if (quantisationLevel == 16) {
                    const unsigned short int pressure_quantised = quantise<unsigned short int, const float>(pressure, pressure_min, pressure_max);
                    file.write(reinterpret_cast<const char *>(&pressure_quantised), sizeof(pressure_quantised));
                }
            }
        }
    }

    if (!file)
        throw std::runtime_error("Error writing snapshot file");

    return current_rle_status;
}

// saves the sismos data in a csv file with "," as separator
// columns: x,y,z,pressure
template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE, bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    saveSismos(const int &indexTimeStep, const int &maxTimeStep, int &i1,
               const ARRAY_REAL_VIEW &fieldGlobal,
               std::vector<std::array<float, 3>> &sismosPositions,
               std::vector<int> &sismosNodeIdx,
               bool saveBinary,
               bool rle,
               float rle_min_distance,
               std::vector<std::tuple<int, float>> &rleData,
               std::ofstream &file)
{
    if (!saveBinary){
        if (indexTimeStep == 0){
            file << "iteration,node_id,x,y,z,pressure" << std::endl;
        }

        for (int posIdx = 0; posIdx < sismosPositions.size(); posIdx++){
            // If the nodeidx doesn't correspond to any nodeIdx, ignore it
            int nodeIdx = sismosNodeIdx[posIdx];
            if (nodeIdx == -1) continue;

            const auto& sismoPos = sismosPositions[posIdx];

            auto pressure = fieldGlobal(nodeIdx, i1);

            file << indexTimeStep << ',' << nodeIdx << ',' << sismoPos[0] << ','
                << sismoPos[1] << ',' << sismoPos[2] << ',' << pressure << std::endl;
        }
    } else {
        // The file is divided in 3 parts
        // - A header container some information
        // - The list of positions associated to sismos
        // - The pressures

        if (indexTimeStep == 0){
            // To not count invalid sismos
            int numberOfSismos = 0;
            for (int posIdx = 0; posIdx < sismosPositions.size(); posIdx++){
                int nodeIdx = sismosNodeIdx[posIdx];
                if (nodeIdx != -1) numberOfSismos++;
            }

            // The header: the coordinate data size, pressure size, if rle is enabled and the number of sismos
            char coord_data_size = sizeof(m_mesh.nodeCoord(0, 0));
            char pressure_data_size = sizeof(fieldGlobal(0, i1));
            char rle_enabled = rle;

            file.write(reinterpret_cast<const char*>(&coord_data_size), sizeof(coord_data_size));
            file.write(reinterpret_cast<const char*>(&pressure_data_size), sizeof(pressure_data_size));
            file.write(reinterpret_cast<const char*>(&rle_enabled), sizeof(rle_enabled));
            file.write(reinterpret_cast<const char*>(&numberOfSismos), sizeof(numberOfSismos));

            // Coordinates of the sismos (<sismos1x><sismos1y><sismos1z><sismos2x>...)
            for (int posIdx = 0; posIdx < sismosPositions.size(); posIdx++){
                int nodeIdx = sismosNodeIdx[posIdx];
                if (nodeIdx == -1) continue;

                const auto &sismoPos = sismosPositions[posIdx];

                file.write(reinterpret_cast<const char*>(&sismoPos[0]), sizeof(sismoPos[0]));
                file.write(reinterpret_cast<const char*>(&sismoPos[1]), sizeof(sismoPos[1]));
                file.write(reinterpret_cast<const char*>(&sismoPos[2]), sizeof(sismoPos[2]));
            }
        }

        if (rle){
            // Each record is of the shape <sismoIdx><indexTimeStep><count><pressure>
            for (int posIdx = 0; posIdx < sismosPositions.size(); posIdx++){
                int nodeIdx = sismosNodeIdx[posIdx];
                if (nodeIdx == -1) continue;

                const auto &sismoPos = sismosPositions[posIdx];
                const auto pressure = fieldGlobal(nodeIdx, i1);

                // auto& [current_count, current_pressure] = rleData.at(posIdx);
                auto& data = rleData.at(posIdx);
                auto& current_count = std::get<0>(data);
                auto& current_pressure = std::get<1>(data);

                auto flush = [&](int timeStep){
                    file.write(reinterpret_cast<const char*>(&posIdx), sizeof(posIdx));
                    file.write(reinterpret_cast<const char*>(&timeStep), sizeof(timeStep));
                    file.write(reinterpret_cast<const char*>(&current_count), sizeof(current_count));
                    file.write(reinterpret_cast<const char*>(&current_pressure), sizeof(current_pressure));
                };

                if (current_count == -1){
                    current_pressure = pressure;
                    current_count = 1;
                } else if (fabs(pressure - current_pressure) <= rle_min_distance) {
                    current_count++;
                } else {
                    flush(indexTimeStep - 1);
                    current_pressure = pressure;
                    current_count = 1;
                }

                if (indexTimeStep == maxTimeStep - 1 && current_count > 0){
                    flush(indexTimeStep);
                }
            }
        } else {
            // Each iteration has the form <indexTimeStep><pressureSismo1><pressureSismo2>...
            file.write(reinterpret_cast<const char *>(&indexTimeStep), sizeof(indexTimeStep));
            for (int posIdx = 0; posIdx < sismosPositions.size(); posIdx++){
                int nodeIdx = sismosNodeIdx[posIdx];
                if (nodeIdx == -1) continue;

                const auto &sismoPos = sismosPositions[posIdx];
                const auto pressure = fieldGlobal(nodeIdx, i1);

                file.write(reinterpret_cast<const char*>(&pressure), sizeof(pressure));
            }
        }
    }

}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE, bool IS_MODEL_ON_NODES>
float SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    computeMin(int &i1, const ARRAY_REAL_VIEW &fieldGlobal, const bool &parallel)
{
  float min;
  const int numberOfNodes = m_mesh.getNumberOfNodes();

  if (parallel) {
    Kokkos::parallel_reduce(numberOfNodes, KOKKOS_LAMBDA (const int& node, float& lmin) {
      lmin = Kokkos::min(lmin, fieldGlobal(node, i1));
    }, Kokkos::Min<float>(min));
  }

  else {
    for (int node = 0; node < numberOfNodes; ++node) {
      const auto pressure = fieldGlobal(node, i1);
      if (node == 0 || pressure < min)
        min = pressure;
    }
  }

  return min;
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE, bool IS_MODEL_ON_NODES>
float SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    computeMax(int &i1, const ARRAY_REAL_VIEW &fieldGlobal, const bool &parallel)
{
  float max;
  const int numberOfNodes = m_mesh.getNumberOfNodes();

  if (parallel) {
    Kokkos::parallel_reduce(numberOfNodes, KOKKOS_LAMBDA (const int& node, float& lmax) {
      lmax = Kokkos::max(lmax, fieldGlobal(node, i1));
    }, Kokkos::Max<float>(max));
  }

  else {
    for (int node = 0; node < numberOfNodes; ++node) {
      const auto pressure = fieldGlobal(node, i1);
      if (node == 0 || pressure > max)
        max = pressure;
    }
  }

  return max;
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE, bool IS_MODEL_ON_NODES>
float SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    computeMean(int &i1, const ARRAY_REAL_VIEW &fieldGlobal, const bool &parallel)
{
  float sum;
  const int numberOfNodes = m_mesh.getNumberOfNodes();

  if (parallel) {
    Kokkos::parallel_reduce(numberOfNodes, KOKKOS_LAMBDA (const int& node, float& lsum) {
      lsum += fieldGlobal(node, i1);
    }, Kokkos::Sum<float>(sum));
  }

  else {
    sum = 0;
    for (int node = 0; node < numberOfNodes; ++node) {
      sum += fieldGlobal(node, i1);;
    }
  }

  return sum / m_mesh.getNumberOfNodes();
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE, bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    updateHistogram(int &i1, const ARRAY_REAL_VIEW &fieldGlobal, histogram &histo, const bool &parallel)
{
  if (parallel) {
    histo.add_parallel(m_mesh.getNumberOfNodes(), i1, fieldGlobal);
  }

  else {
    histo.add_seq(m_mesh.getNumberOfNodes(), i1, fieldGlobal);
  }
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE, bool IS_MODEL_ON_NODES>
float SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE, IS_MODEL_ON_NODES>::
    computeVariance(int &i1, const ARRAY_REAL_VIEW &fieldGlobal, const bool &parallel)
{
  Welford result = {};
  const int numberOfNodes = m_mesh.getNumberOfNodes();

  if(parallel){
    Kokkos::parallel_reduce(
            "welford", numberOfNodes,
            KOKKOS_LAMBDA(const int i, Welford& acc) { acc.push(fieldGlobal(i,i1)); },
            WelfordReducer<>(result)
    );
  } else {
    for (int node = 0; node < numberOfNodes; ++node) {
      result.push(fieldGlobal(node,i1));
    }
  }
  return result.variance();
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE,
                       IS_MODEL_ON_NODES>::initFEarrays()
{
  initSpongeValues();
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE,
                       IS_MODEL_ON_NODES>::computeGlobalMassMatrix()
{
  MAINLOOPHEAD(m_mesh.getNumberOfElements(), elementNumber)

  // Guard for extra threads (Kokkos might launch more than needed)
  if (elementNumber >= m_mesh.getNumberOfElements()) return;

  float massMatrixLocal[nPointsElement] = {0};

  int dim = m_mesh.getOrder() + 1;

  float cornerCoords[8][3];
  int I = 0;
  int nodes_corner[2] = {0, m_mesh.getOrder()};
  for (int k : nodes_corner)
  {
    for (int j : nodes_corner)
    {
      for (int i : nodes_corner)
      {
        int nodeIdx = m_mesh.globalNodeIndex(elementNumber, i, j, k);
        cornerCoords[I][0] = m_mesh.nodeCoord(nodeIdx, 0);
        cornerCoords[I][2] = m_mesh.nodeCoord(nodeIdx, 2);
        cornerCoords[I][1] = m_mesh.nodeCoord(nodeIdx, 1);
        I++;
      }
    }
  }

  real_t inv_model2 = 0.0f;
  if constexpr (!IS_MODEL_ON_NODES)
  {
    inv_model2 = 1.0f / (m_mesh.getModelVpOnElement(elementNumber) *
                         m_mesh.getModelVpOnElement(elementNumber) *
                         m_mesh.getModelRhoOnElement(elementNumber));
  }

  INTEGRAL_TYPE::computeMassTerm(
      cornerCoords,
      [&](const int j, const real_t val) { massMatrixLocal[j] += val; });

  for (int i = 0; i < m_mesh.getNumberOfPointsPerElement(); ++i)
  {
    int x = i % dim;
    int z = (i / dim) % dim;
    int y = i / (dim * dim);
    int const gIndex = m_mesh.globalNodeIndex(elementNumber, x, y, z);
    if constexpr (IS_MODEL_ON_NODES)
    {
      inv_model2 = 1.0f / (m_mesh.getModelVpOnNodes(gIndex) *
                           m_mesh.getModelVpOnNodes(gIndex) *
                           m_mesh.getModelRhoOnNodes(gIndex));
    }
    massMatrixLocal[i] *= inv_model2;
    ATOMICADD(massMatrixGlobal[gIndex], massMatrixLocal[i]);
  }

  MAINLOOPEND
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE,
                       IS_MODEL_ON_NODES>::allocateFEarrays()
{
  int nbQuadraturePoints = (m_mesh.getOrder() + 1) * (m_mesh.getOrder() + 1) *
                           (m_mesh.getOrder() + 1);

  // shared arrays
  massMatrixGlobal = allocateVector<VECTOR_REAL_VIEW>(m_mesh.getNumberOfNodes(),
                                                      "massMatrixGlobal");
  yGlobal =
      allocateVector<VECTOR_REAL_VIEW>(m_mesh.getNumberOfNodes(), "yGlobal");

  // sponge allocation
  spongeTaperCoeff = allocateVector<VECTOR_REAL_VIEW>(m_mesh.getNumberOfNodes(),
                                                      "spongeTaperCoeff");
}

template <int ORDER, typename INTEGRAL_TYPE, typename MESH_TYPE,
          bool IS_MODEL_ON_NODES>
void SEMsolverAcoustic<ORDER, INTEGRAL_TYPE, MESH_TYPE,
                       IS_MODEL_ON_NODES>::initSpongeValues()
{
  const double sigma_max = 0.15;
  for (int n = 0; n < m_mesh.getNumberOfNodes(); n++)
  {
    const double x = m_mesh.nodeCoord(n, 0);
    const double y = m_mesh.nodeCoord(n, 1);
    const double z = m_mesh.nodeCoord(n, 2);
    const double distToFrontierX = (surface_sponge_)
                                       ? m_mesh.domainSize(0) - x
                                       : min(m_mesh.domainSize(0) - x, x);
    const double distToFrontierY = min(m_mesh.domainSize(1) - y, y);
    const double distToFrontierZ = min(m_mesh.domainSize(2) - z, z);

    double minDistToFrontier = max(
        m_mesh.domainSize(0), max(m_mesh.domainSize(1), m_mesh.domainSize(2)));

    bool is_sponge = false;
    if (distToFrontierX < sponge_size_[0])
    {
      is_sponge = true;
      minDistToFrontier = min(minDistToFrontier, distToFrontierX);
    }
    if (distToFrontierY < sponge_size_[1])
    {
      is_sponge = true;
      minDistToFrontier = min(minDistToFrontier, distToFrontierY);
    }
    if (distToFrontierZ < sponge_size_[2])
    {
      is_sponge = true;
      minDistToFrontier = min(minDistToFrontier, distToFrontierZ);
    }

    // Compute taper coefficient using the original Gaussian formula
    if (is_sponge)
    {
      // d = distance from absorption boundary
      double d = minDistToFrontier;
      // δ = characteristic width of the Gaussian
      double delta = taper_delta_;
      // σ(d) = σ_max * exp(-(d/δ)²)
      double sigma = sigma_max * std::exp(-((d / delta) * (d / delta)));
      // Convert to taper coefficient
      spongeTaperCoeff(n) = 1.0 / (1.0 + sigma);
    }
    else
    {
      // No damping in physical domain
      spongeTaperCoeff(n) = 1.0;
    }
  }

  FENCE
}
