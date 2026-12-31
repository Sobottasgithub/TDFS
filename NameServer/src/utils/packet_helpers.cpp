#include "packet_helpers.h"

#include <thread>
#include <random>
#include <chrono>
#include <cstdint>
#include <cstddef>
#include <functional>

namespace tdfs::packet::helpers {
  int generateProcessId(int length) {
    int start = 1;
    int end = 9;
    for (int index = 1; index < length; index++) {
      start = start * 10;
      end = end * 10 + 9;
    }

    std::random_device randomDevice;
    std::int64_t now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    std::size_t threadId = std::hash<std::thread::id>{}(std::this_thread::get_id());
    std::seed_seq seedData{
        randomDevice(),
        randomDevice(),
        static_cast<unsigned int>(now),
        static_cast<unsigned int>(now >> 32),
        static_cast<unsigned int>(threadId)
    };
    std::mt19937 generator = std::mt19937(seedData);
    std::uniform_int_distribution<int> distribution(start, end);
    return distribution(generator);

  }
}
