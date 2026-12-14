#ifndef __HISTOGRAM_H__
#define __HISTOGRAM_H__

#include <utils.h>
#include <iomanip>

struct histogram {
  Kokkos::View<int*> array;
  double min;
  double max;
  double interval;
  int len;

  Kokkos::View<int**> partial;
  int nodesPerBloc;
  int blocsNumber;

  void add_parallel(const int numberOfNodes, const int i1, const ARRAY_REAL_VIEW &fieldGlobal)
  {
    auto arrayShallow = array;
    const double minShallow = min;
    const double maxShallow = max;
    const double intervalShallow = interval;
    const int lenShallow = len;

    auto partialShallow = partial;
    const int nodesPerBlocShallow = nodesPerBloc;
    const int blocsNumberShallow = blocsNumber;

    using TeamPolicy = Kokkos::TeamPolicy<>;
    using MemberType = TeamPolicy::member_type;

    Kokkos::parallel_for(
      "Histogram",
      TeamPolicy(blocsNumberShallow, Kokkos::AUTO()),
      KOKKOS_LAMBDA(const MemberType& team)
      {
        const int blocId = team.league_rank();

        Kokkos::parallel_for(
          Kokkos::TeamThreadRange(team, nodesPerBlocShallow),
          [&](const int threadId)
          {
            const int nodeId = blocId * nodesPerBlocShallow + threadId;
            if (nodeId >= numberOfNodes) {
              return;
            }

            const double value = fieldGlobal(nodeId, i1);
            if (value < minShallow || value >= maxShallow) {
              return;
            }

            const int pos = static_cast<int>((value - minShallow) / intervalShallow);
            if (pos >= 0 && pos < lenShallow)
            {
              Kokkos::atomic_increment(&partialShallow(blocId, pos));
            }
          }
        );
      }
    );

    Kokkos::fence();

    Kokkos::parallel_for(
      "MergeHistogram",
      Kokkos::RangePolicy<>(0, lenShallow),
      KOKKOS_LAMBDA(const int bin)
      {
        int sum = 0;

        for (int bloc = 0; bloc < blocsNumberShallow; bloc++)
        {
          sum += partialShallow(bloc, bin);
        }
                
        arrayShallow(bin) += sum;
      }
    );

    Kokkos::fence();
    Kokkos::deep_copy(partialShallow, 0);
  }
  
  void add_seq(const int numberOfNodes, int &i1, const ARRAY_REAL_VIEW &fieldGlobal)
  {
    for(int i = 0; i < numberOfNodes; i++)
    {
      double value = fieldGlobal(i, i1);
      if (value < min || value >= max)
      {
        continue;
      }

      int pos = static_cast<int>((value - min) / interval);
      if (pos >= 0 && pos < len)
      {
        array(pos) += 1;
      }
    }
  }

  void save(std::string filename)
  {
    std::ofstream file(filename);

    if (!file) 
    {
        throw std::runtime_error("Unable to open histogram save file: " + filename);
    }

    file << "from,to,count" << std::endl;

    auto array_host = Kokkos::create_mirror_view_and_copy(Kokkos::HostSpace(), array);
    double current_bin = min;

    for (size_t i = 0; i < array.extent(0); i++)
    {
        file << std::fixed << std::setprecision(2) << current_bin;
        current_bin += interval;
        file << ',' << current_bin << ','  << array_host(i) << std::endl;
    }
  }
};

#endif // __HISTOGRAM_H__
