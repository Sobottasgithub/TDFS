#ifndef DISTRIBUTION_LOGIC_H
#define DISTRIBUTION_LOGIC_H

#include <memory>

#include <tablog.h>

namespace tdfs {
  class DistributionLogic {
    public:
      DistributionLogic();
    private:
      std::shared_ptr<tablog::Tablog> logger;
  };
}

#endif
