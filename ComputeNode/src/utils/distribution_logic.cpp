#include "distribution_logic.h"

#include "file_manager.h"
#include "config/config.h"

#include <ttp2/network_helpers.h>
#include <ttp2/packet_types.h>
#include <ttp2/peer_session_controller.h>
#include <ttp2/tdfs_packet_types.h>

#include <variant>
#include <memory>

#include <tablog.h>
#include <tablog_registry.h>

namespace tdfs {
  DistributionLogic::DistributionLogic(std::shared_ptr<ttp2::PeerSessionController> peerSessionController, std::shared_ptr<FileManager> fileManager) {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");
    this->logger->log(tablog::DEBUG, "Init distribution logic");
    this->peerSessionController = peerSessionController;
    this->fileManager = fileManager;
  }

  void DistributionLogic::handleDistributionSession(ComputeCore &computeCore) {
    tdfs::Config& config = tdfs::Config::getInstance();
    while (this->peerSessionController->isConnected()) {
      ttp2::PeerSessionController::AddressedPacket addressedPacket = peerSessionController->popReceivedPacket();
      ttp2::Packet::Packet packet = addressedPacket.packet;
      if (std::holds_alternative<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload)) {
        ttp2::Packet::tdfs::CopyFromLocal copyFromLocal = std::get<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload);
        this->fileManager->storeFile(copyFromLocal);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::LsSolution>(packet.payload)) {
        ttp2::Packet::tdfs::LsSolution lsSolution = std::get<ttp2::Packet::tdfs::LsSolution>(packet.payload);
        computeCore.pushSolutionToApiSocket(packet.requestId, packet);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Mkdir>(packet.payload)) {
        ttp2::Packet::tdfs::Mkdir mkdir = std::get<ttp2::Packet::tdfs::Mkdir>(packet.payload);
        if (mkdir.createOnNode) {
          mkdir.status = this->fileManager->createDirectory(mkdir.dirPath);
          packet.payload = mkdir;
          addressedPacket.packet = packet;
          addressedPacket.port = addressedPacket.port-1;
          this->peerSessionController->sendPacket(addressedPacket);
          logger->log(tablog::DEBUG, "Confirm!");
        } else {
          computeCore.pushSolutionToApiSocket(packet.requestId, packet);
        }
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Cd>(packet.payload)) {
        ttp2::Packet::tdfs::Cd cd = std::get<ttp2::Packet::tdfs::Cd>(packet.payload);
        computeCore.pushSolutionToApiSocket(packet.requestId, packet);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::FloatingNode>(packet.payload)) {
        ttp2::Packet::tdfs::FloatingNode floatingNode = std::get<ttp2::Packet::tdfs::FloatingNode>(packet.payload);
        floatingNode.isFloating = config.getIsFloatingNode();
        packet.payload = floatingNode;
        addressedPacket.packet = packet;
        addressedPacket.port = addressedPacket.port-1;
        this->peerSessionController->sendPacket(addressedPacket);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Rm>(packet.payload)) {
        ttp2::Packet::tdfs::Rm rm = std::get<ttp2::Packet::tdfs::Rm>(packet.payload);
        // INFO: Check if file
        if (std::filesystem::path(rm.path).has_extension()) {
          rm.status = this->fileManager->rmFile(rm.path);
        } else {
          rm.status = this->fileManager->rmDir(rm.path);
        }
        packet.payload = rm;
        addressedPacket.packet = packet;
        addressedPacket.port = addressedPacket.port-1;
        this->peerSessionController->sendPacket(addressedPacket);  
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Error>(packet.payload)) {
        ttp2::Packet::tdfs::Error error = std::get<ttp2::Packet::tdfs::Error>(packet.payload);
        computeCore.pushSolutionToApiSocket(packet.requestId, packet);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Snippet>(packet.payload)) {
        ttp2::Packet::tdfs::Snippet snippetPacket = std::get<ttp2::Packet::tdfs::Snippet>(packet.payload);

        // FIXME!
        // addressedPacket.ip = this->clientDiscovery->getDiscoveredAddresses().at(0);
        addressedPacket.port = config.getNameServerPort();
        ttp2::Packet::tdfs::Replication replicationPacket;
        replicationPacket.filePath = snippetPacket.filePath;
        int replicationId = 0;
        for (const int& snippetId : snippetPacket.snippetIds) {
          // INFO: Get replication information from Name Server
          replicationPacket.snippetId = snippetId;
          replicationPacket.replicationId = replicationId;
          packet.payload = replicationPacket;
          addressedPacket.packet = packet;
          this->peerSessionController->sendPacket(addressedPacket);

          const auto &[status, index] = waitForUdpResponse(addressedPacket.ip, addressedPacket.port, packet.processId);
          if (!status) {
            continue;
          }
          ttp2::PeerSessionController::AddressedPacket resultAddressedPacket = this->peerSessionController->popReceivedPacket(index);
          if (!std::holds_alternative<ttp2::Packet::tdfs::Replication>(resultAddressedPacket.packet.payload)) {
            logger->log(tablog::ERROR, "Expected replication as packet result!");
            break; // TODO: Send error to CLI that copyToLocal can not be satisfied
          }
          // INFO: Get replication from Compute Node
          ttp2::Packet::tdfs::Replication resultReplication = std::get<ttp2::Packet::tdfs::Replication>(resultAddressedPacket.packet.payload);
          ttp2::PeerSessionController::AddressedPacket computeNodeAddressedPacket;
          computeNodeAddressedPacket.ip = resultReplication.ip;
          computeNodeAddressedPacket.port = resultReplication.port;
          computeNodeAddressedPacket.packet = resultAddressedPacket.packet;
          this->peerSessionController->sendPacket(computeNodeAddressedPacket);
        }
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Replication>(packet.payload)){
        logger->log(tablog::DEBUG, "Received Replication Packet");
      }
      logger->log(tablog::DEBUG, "Received packet in handle response session");
    }
  }

  std::tuple<bool, int> DistributionLogic::waitForUdpResponse(const std::string& ip, const int& port, const int& processId) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    bool hasPacketResponse = false;
    int matchingPacketIndex = -1;
    while (std::chrono::steady_clock::now() < deadline) {
      int receivedQueueSize = this->peerSessionController->receiveQueueSize();
      for (int index = 0; index < receivedQueueSize; index++) {
        ttp2::PeerSessionController::PacketInfo packetInfo = this->peerSessionController->peekReceivedQueue(index);
        if (packetInfo.ip == ip &&
            packetInfo.port-1 == port &&
            packetInfo.processId == processId) {
          matchingPacketIndex = index;
          hasPacketResponse = true;
          break;
        }
      }

      if (hasPacketResponse) {
        break;
      }

      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    if (!hasPacketResponse) {
      logger->log(tablog::WARNING, "NameServer " + ip + " timed out");
      return {false, 0};
    }

    return {true, matchingPacketIndex};
  }
}
