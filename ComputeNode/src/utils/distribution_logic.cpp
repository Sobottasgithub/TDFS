#include "distribution_logic.h"

#include <tablog.h>
#include <tablog_registry.h>

namespace tdfs {
  DistributionLogic::DistributionLogic() {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");
    this->logger->log(tablog::DEBUG, "Init distribution logic");
  }
}
