#include "distribution_logic.h"

#include "file_manager.h"
#include "config/config.h"

#include <string>
#include <ttp2/network_helpers.h>
#include <ttp2/packet_types.h>
#include <ttp2/peer_session_controller.h>
#include <ttp2/tdfs_packet_types.h>

#include <variant>
#include <memory>

#include <tablog.h>
#include <tablog_registry.h>

namespace tdfs {
  DistributionLogic::DistributionLogic(ComputeCore *computeCore, std::shared_ptr<ttp2::PeerSessionController> peerSessionController, std::shared_ptr<FileManager> fileManager) {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");
    this->logger->log(tablog::DEBUG, "Init distribution logic");
    this->peerSessionController = peerSessionController;
    this->fileManager = fileManager;
    this->computeCore = computeCore;
  }

  void DistributionLogic::handleDistributionSession() {
    // INFO: This vector consists of the processIds that are currently already handled by another thread.
    //       If the processId is already handled the handleDistribution session does not open another thread
    //       to handle that packet.
    std::vector<int> handledProcessIds = {};
    std::mutex handleProcessIdsMutex;
    while (this->peerSessionController->isConnected()) {
      // FIXME WARNING: This causes busy waiting
      if (this->peerSessionController->hasPacket()) {
        // INFO: Check if processId is already being handled;
        for (int index = 0; index < this->peerSessionController->receiveQueueSize(); index++) {
          ttp2::PeerSessionController::PacketInfo packetInfo = this->peerSessionController->peekReceivedQueue(index);
          {
            bool isAlreadyHandled = false;
            std::lock_guard<std::mutex> lock(handleProcessIdsMutex);
            for (int index = 0; index < handledProcessIds.size(); index++) {
              if (handledProcessIds.at(index) == packetInfo.processId) {
                handledProcessIds.erase(handledProcessIds.begin() + index);
                isAlreadyHandled = true;
                break;
              }
            }
            if (!isAlreadyHandled) {
              std::thread handlePacketThread([this, &handledProcessIds, &handleProcessIdsMutex, index]() {
                ttp2::PeerSessionController::AddressedPacket addressedPacket = peerSessionController->popReceivedPacket(index);
                ttp2::Packet::Packet packet = addressedPacket.packet;
                const int processId = packet.processId;
                {
                  std::lock_guard<std::mutex> lock(handleProcessIdsMutex);
                  handledProcessIds.emplace_back(processId);
                }
                std::visit([this, &addressedPacket, &processId](const auto& payload) {
                  using PacketType = std::decay_t<decltype(payload)>;
                  logger->log(tablog::INFO, "Handle new processId " + std::to_string(processId) + " of type " + typeid(PacketType).name());
                  if constexpr (std::is_same_v<PacketType, ttp2::Packet::tdfs::CopyFromLocal>) {
                    handleCopyFromLocal(addressedPacket);
                  } else if constexpr (std::is_same_v<PacketType, ttp2::Packet::tdfs::LsSolution>) {
                    handleLs(addressedPacket);
                  } else if constexpr (std::is_same_v<PacketType, ttp2::Packet::tdfs::Mkdir>) {
                    handleMkdir(addressedPacket);
                  } else if constexpr (std::is_same_v<PacketType, ttp2::Packet::tdfs::Cd>) {
                    handleCd(addressedPacket);
                  } else if constexpr (std::is_same_v<PacketType, ttp2::Packet::tdfs::FloatingNode>) {
                    handleFloatingNode(addressedPacket);
                  } else if constexpr (std::is_same_v<PacketType, ttp2::Packet::tdfs::Rm>) {
                    handleRm(addressedPacket);
                  } else if constexpr (std::is_same_v<PacketType, ttp2::Packet::tdfs::Error>) {
                    handleError(addressedPacket);
                  } else if constexpr (std::is_same_v<PacketType, ttp2::Packet::tdfs::Snippet>) {
                    handleSnippet(addressedPacket);
                  } else if constexpr (std::is_same_v<PacketType, ttp2::Packet::tdfs::Replication>) {
                    handleReplication(addressedPacket);
                  }
                }, addressedPacket.packet.payload);
                {
                  std::lock_guard<std::mutex> lock(handleProcessIdsMutex);
                  for (int index = 0; index < handledProcessIds.size(); index++) {
                    if (handledProcessIds.at(index) == processId) {
                      logger->log(tablog::INFO, "Terminate process with id " + std::to_string(handledProcessIds.at(index)));
                      handledProcessIds.erase(handledProcessIds.begin() + index);
                      break;
                    }
                  }
                }
              });
              handlePacketThread.detach();
            }
          }
        } 
      }
    }
  }

  void DistributionLogic::handleCopyFromLocal(ttp2::PeerSessionController::AddressedPacket &addressedPacket) {
    ttp2::Packet::tdfs::CopyFromLocal copyFromLocal = std::get<ttp2::Packet::tdfs::CopyFromLocal>(addressedPacket.packet.payload);
    this->fileManager->storeFile(copyFromLocal);
  }

  void DistributionLogic::handleLs(ttp2::PeerSessionController::AddressedPacket &addressedPacket) {
    ttp2::Packet::Packet packet = addressedPacket.packet;
    ttp2::Packet::tdfs::LsSolution lsSolution = std::get<ttp2::Packet::tdfs::LsSolution>(packet.payload);
    this->computeCore->pushSolutionToApiSocket(packet.requestId, packet);
  }

  void DistributionLogic::handleMkdir(ttp2::PeerSessionController::AddressedPacket &addressedPacket) {
    ttp2::Packet::Packet packet = addressedPacket.packet;
    ttp2::Packet::tdfs::Mkdir mkdir = std::get<ttp2::Packet::tdfs::Mkdir>(packet.payload);
    if (mkdir.createOnNode) {
      mkdir.status = this->fileManager->createDirectory(mkdir.dirPath);
      packet.payload = mkdir;
      addressedPacket.packet = packet;
      addressedPacket.port = addressedPacket.port-1;
      this->peerSessionController->sendPacket(addressedPacket);
      logger->log(tablog::DEBUG, "Confirm!");
    } else {
      this->computeCore->pushSolutionToApiSocket(packet.requestId, packet);
    }
  }

  void DistributionLogic::handleCd(ttp2::PeerSessionController::AddressedPacket &addressedPacket) {
    ttp2::Packet::Packet packet = addressedPacket.packet;
    ttp2::Packet::tdfs::Cd cd = std::get<ttp2::Packet::tdfs::Cd>(packet.payload);
    this->computeCore->pushSolutionToApiSocket(packet.requestId, packet);
  }

  void DistributionLogic::handleFloatingNode(ttp2::PeerSessionController::AddressedPacket &addressedPacket) {
    ttp2::Packet::Packet packet = addressedPacket.packet;
    ttp2::Packet::tdfs::FloatingNode floatingNode = std::get<ttp2::Packet::tdfs::FloatingNode>(packet.payload);
    floatingNode.isFloating = tdfs::Config::getInstance().getIsFloatingNode();
    packet.payload = floatingNode;
    addressedPacket.packet = packet;
    addressedPacket.port = addressedPacket.port-1;
    this->peerSessionController->sendPacket(addressedPacket);
  }

  void DistributionLogic::handleRm(ttp2::PeerSessionController::AddressedPacket &addressedPacket) {
    ttp2::Packet::Packet packet = addressedPacket.packet;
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
  }

  void DistributionLogic::handleError(ttp2::PeerSessionController::AddressedPacket &addressedPacket) {
    ttp2::Packet::Packet packet = addressedPacket.packet;
    ttp2::Packet::tdfs::Error error = std::get<ttp2::Packet::tdfs::Error>(packet.payload);
    this->computeCore->pushSolutionToApiSocket(packet.requestId, packet);
  }

  void DistributionLogic::handleSnippet(ttp2::PeerSessionController::AddressedPacket &addressedPacket) {
    ttp2::Packet::Packet packet = addressedPacket.packet;
    ttp2::Packet::tdfs::Snippet snippetPacket = std::get<ttp2::Packet::tdfs::Snippet>(packet.payload);

    addressedPacket.ip = this->computeCore->getNameServerIp();
    addressedPacket.port = tdfs::Config::getInstance().getNameServerPort();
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
  }

  void DistributionLogic::handleReplication(ttp2::PeerSessionController::AddressedPacket &addressedPacket) {
    logger->log(tablog::DEBUG, "Received Replication Packet");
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
