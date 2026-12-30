#ifndef DISTRIBUTION_LOGIC_H
#define DISTRIBUTION_LOGIC_H

#include "compute_core.h"
#include "file_manager.h"

#include <memory>
#include <tuple>

#include <ttp2/peer_session_controller.h>

#include <tablog.h>

namespace tdfs {
  class DistributionLogic {
    public:
      DistributionLogic(std::shared_ptr<ttp2::PeerSessionController> peerSessionController, std::shared_ptr<FileManager> fileManager);
      void handleDistributionSession(ComputeCore &computeCore);

    private:
      std::shared_ptr<tablog::Tablog> logger;
      std::shared_ptr<ttp2::PeerSessionController> peerSessionController;
      std::shared_ptr<FileManager> fileManager;

      std::tuple<bool, int> waitForUdpResponse(const std::string& ip, const int& port, const int& processId);
  };
}

#endif
