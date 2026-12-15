#include "sem_proxy.h"

#include <finiteElement/makutu/Qk_Hexahedron_Lagrange_GaussLobatto.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{

template <int ORDER>
float interpolatePressureAtPoint(const model::ModelApi<float, int>& mesh,
                                 const arrayReal& pressure, int timeIndex,
                                 int element,
                                 const double (&referenceCoords)[3])
{
  using Basis =
      typename Qk_Hexahedron_Lagrange_GaussLobatto_Selector<ORDER>::type;
  constexpr int nodeCount = Basis::numNodes;
  double weights[nodeCount]{};
  Basis::calcN(referenceCoords, weights);

  float value = 0.f;
  for (int k = 0; k <= ORDER; ++k)
    for (int j = 0; j <= ORDER; ++j)
      for (int i = 0; i <= ORDER; ++i)
      {
        const int node = mesh.globalNodeIndex(element, i, j, k);
        const int localNode =
            i + j * (ORDER + 1) + k * (ORDER + 1) * (ORDER + 1);
        value += static_cast<float>(weights[localNode]) *
                 pressure(node, timeIndex);
      }
  return value;
}

}  // namespace

float SEMproxy::getPressureAtPoint(float x, float y, float z) const
{
  const float coords[3] = {x, y, z};
  int elementIndex[3];
  double referenceCoords[3];
  for (int axis = 0; axis < 3; ++axis)
  {
    if (!std::isfinite(coords[axis]) || coords[axis] < 0.f ||
        coords[axis] > domain_size_[axis])
      throw std::out_of_range(
          "Pressure query is outside the simulation domain");

    const float elementSize = domain_size_[axis] / nb_elements_[axis];
    elementIndex[axis] =
        std::min(static_cast<int>(coords[axis] / elementSize),
                 nb_elements_[axis] - 1);
    referenceCoords[axis] =
        2.0 * (coords[axis] - elementIndex[axis] * elementSize) / elementSize -
        1.0;
  }

  const int element = elementIndex[0] + elementIndex[1] * nb_elements_[0] +
                      elementIndex[2] * nb_elements_[0] * nb_elements_[1];
  switch (m_mesh->getOrder())
  {
    case 1:
      return interpolatePressureAtPoint<1>(*m_mesh, pnGlobal, i1, element,
                                           referenceCoords);
    case 2:
      return interpolatePressureAtPoint<2>(*m_mesh, pnGlobal, i1, element,
                                           referenceCoords);
    case 3:
      return interpolatePressureAtPoint<3>(*m_mesh, pnGlobal, i1, element,
                                           referenceCoords);
    default:
      throw std::runtime_error("Unsupported mesh order for pressure query");
  }
}
