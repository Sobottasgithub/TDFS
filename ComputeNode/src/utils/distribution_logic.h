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
      DistributionLogic(ComputeCore *computeCore, std::shared_ptr<ttp2::PeerSessionController> peerSessionController, std::shared_ptr<FileManager> fileManager);
      void handleDistributionSession();

    private:
      std::shared_ptr<tablog::Tablog> logger;
      std::shared_ptr<ttp2::PeerSessionController> peerSessionController;
      std::shared_ptr<FileManager> fileManager;
      ComputeCore *computeCore;
      std::mutex packetQueueMutex;

      void handleCopyFromLocal(ttp2::PeerSessionController::AddressedPacket &addressedPacket);
      void handleLs(ttp2::PeerSessionController::AddressedPacket &addressedPacket);
      void handleMkdir(ttp2::PeerSessionController::AddressedPacket &addressedPacket);
      void handleCd(ttp2::PeerSessionController::AddressedPacket &addressedPacket);
      void handleFloatingNode(ttp2::PeerSessionController::AddressedPacket &addressedPacket);
      void handleRm(ttp2::PeerSessionController::AddressedPacket &addressedPacket);
      void handleError(ttp2::PeerSessionController::AddressedPacket &addressedPacket);
      void handleCopyToLocal(ttp2::PeerSessionController::AddressedPacket &addressedPacket);
      void handleReplication(ttp2::PeerSessionController::AddressedPacket &addressedPacket);

      std::tuple<bool, int> waitForUdpResponse(const std::string& ip, const int& port, const int& processId);
  };
}

#endif
