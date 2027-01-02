#include "name_server_core.h"
#include "config/config.h"
#include "file_distribution_manager.h"
#include "packet_helpers.h"

#include <ttp2/network_helpers.h>
#include <ttp2/packet_types.h>
#include <ttp2/peer_session_controller.h>
#include <ttp2/tdfs_packet_types.h>

#include <string>
#include <thread>
#include <filesystem>
#include <variant>

#include <tablog_registry.h>
#include <tablog.h>

namespace tdfs {
  NameServer::NameServer() {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");

    this->logger->log(tablog::DEBUG, "Init nameServer");

    std::promise<void> udpDiscoveryInitDone;
    std::future<void> udpDiscoveryInitFuture = udpDiscoveryInitDone.get_future();
    std::thread discoveryThread([this, udpInitDone = std::move(udpDiscoveryInitDone)]() mutable {
      udpDiscoverySession(std::move(udpInitDone));
    });

    std::promise<void> peerInitDone;
    std::future<void> peerInitFuture = peerInitDone.get_future();
    std::thread peerControlletThread([this, peerInitDone = std::move(peerInitDone)]() mutable {
      peerControllerSession(std::move(peerInitDone));
    });

    // INFO: Wait for Udp to finish setup before passing the instance
    udpDiscoveryInitFuture.wait();
    peerInitFuture.wait();
    FileDistributionManager fileDistributionManager(this->peerSessionController);

    while (this->peerSessionController->isConnected()) {
      ttp2::PeerSessionController::AddressedPacket addressedPacket = peerSessionController->popReceivedPacket();
      ttp2::Packet::Packet packet = addressedPacket.packet;
      if (std::holds_alternative<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload)) {
        ttp2::Packet::tdfs::CopyFromLocal copyFromLocal = std::get<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload);

        std::vector<std::string> discoveredComputeNodes = getComputeNodes();
        bool status = fileDistributionManager.addFile(copyFromLocal.payload, copyFromLocal.fromFilePath, discoveredComputeNodes);

        ttp2::Packet::tdfs::Error error;
        error.message = status ? "" : "Could not store file: no compute nodes available or file already exists";
        error.status = status;
        addressedPacket.packet.payload = error;
        addressedPacket.port = addressedPacket.port - 1; // INFO: subtract send port -1 to get receive port
        this->peerSessionController->sendPacket(addressedPacket);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Ls>(packet.payload)) {
        ttp2::Packet::tdfs::Ls ls = std::get<ttp2::Packet::tdfs::Ls>(packet.payload);
        auto [status, content] = fileDistributionManager.ls(ls.directory);
        ttp2::Packet::tdfs::LsSolution lsSolution;
        lsSolution.content = content;
        lsSolution.status = status;

        addressedPacket.packet.payload = lsSolution;
        addressedPacket.port = addressedPacket.port - 1; // INFO: subtract send port -1 to get receive port
        this->peerSessionController->sendPacket(addressedPacket);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Mkdir>(packet.payload)) {
        ttp2::Packet::tdfs::Mkdir mkdir = std::get<ttp2::Packet::tdfs::Mkdir>(packet.payload);
        const auto [status, newDirPath] = fileDistributionManager.mkdir(mkdir.currentDirPath, mkdir.dirPath, getComputeNodes());

        mkdir.status = status;
        mkdir.currentDirPath = newDirPath;
        mkdir.dirPath = newDirPath;
        addressedPacket.packet.payload = mkdir;
        addressedPacket.port = addressedPacket.port - 1; // INFO: subtract send port -1 to get receive port
        this->peerSessionController->sendPacket(addressedPacket);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Cd>(packet.payload)) {
        ttp2::Packet::tdfs::Cd cd = std::get<ttp2::Packet::tdfs::Cd>(packet.payload);
        auto [status, currentDirPath] = fileDistributionManager.cd(cd.currentDirPath, cd.dirPath);
        cd.status = status;
        cd.currentDirPath = currentDirPath;

        addressedPacket.packet.payload = cd;
        addressedPacket.port = addressedPacket.port - 1; // INFO: subtract send port -1 to get receive port
        this->peerSessionController->sendPacket(addressedPacket);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Rm>(packet.payload)) {
        ttp2::Packet::tdfs::Rm rm = std::get<ttp2::Packet::tdfs::Rm>(packet.payload);
        std::vector<std::string> discoveredComputeNodes = getComputeNodes();
        auto [status, message] = fileDistributionManager.rm(rm.path, rm.recursive, discoveredComputeNodes);
        ttp2::Packet::tdfs::Error error;
        error.status = status;
        error.message = message;
        addressedPacket.packet.payload = error;
        addressedPacket.port = addressedPacket.port - 1; // INFO: subtract send port -1 to get receive port
        this->peerSessionController->sendPacket(addressedPacket);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::CopyToLocal>(packet.payload)) {
        addressedPacket.port = addressedPacket.port - 1;
        this->peerSessionController->sendPacket(addressedPacket);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Snippet>(packet.payload)) {
        ttp2::Packet::tdfs::Snippet snippet = std::get<ttp2::Packet::tdfs::Snippet>(packet.payload);
        std::vector<std::string> discoveredComputeNodes = getComputeNodes();
        auto [status, snippetPacket] = fileDistributionManager.copyToLocal(snippet.filePath, discoveredComputeNodes);
        if (status) {
          addressedPacket.packet.payload = snippetPacket;
        } else {
          ttp2::Packet::tdfs::Error error;
          error.status = false;
          error.message = "File or directory does not exist";
          addressedPacket.packet.payload = error;
        }

        addressedPacket.port = addressedPacket.port - 1; // INFO: subtract send port -1 to get receive port
        this->peerSessionController->sendPacket(addressedPacket);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Replication>(packet.payload)) {
        ttp2::Packet::tdfs::Replication replication = std::get<ttp2::Packet::tdfs::Replication>(packet.payload);
        bool status = fileDistributionManager.getReplicationByIndex(replication);
        packet.payload = replication;
        addressedPacket.packet = packet;
        addressedPacket.port = addressedPacket.port - 1;
        this->peerSessionController->sendPacket(addressedPacket);
      }
    }

    if (discoveryThread.joinable()) {
      discoveryThread.join();
    }
    
    if (peerControlletThread.joinable()) {
      peerControlletThread.join();
    }
  }

  void NameServer::udpDiscoverySession(std::promise<void> udpInitDone) {
    tdfs::Config& config = tdfs::Config::getInstance();

    std::string interface = config.getUdpDiscoveryInterface();
    int port = config.getUdpDiscoveryPort();
    this->serverDiscovery = std::make_shared<tud::ServerDiscovery>(interface, port, port, "TDFS");
    auto serverDiscovery = this->serverDiscovery;
    std::thread serverDiscoveryThread([serverDiscovery]() {
      serverDiscovery->discoveryCycle();
    });
    udpInitDone.set_value();

    if (serverDiscoveryThread.joinable()) {
      serverDiscoveryThread.join();
    }
  }

  void NameServer::peerControllerSession(std::promise<void> peerInitDone) {
    tdfs::Config& config = tdfs::Config::getInstance();

    const std::string interface = config.getUdpInterface();
    const int port = config.getUpdPort();
    const std::string ipV4 = ttp2::helpers::getLocalIpAddress(interface);
    this->peerSessionController = std::make_shared<ttp2::PeerSessionController>(ipV4.c_str(), port);
    auto peerSessionController = this->peerSessionController;
    std::thread networkingSession([peerSessionController]() {
      peerSessionController->networkingSession();
    });
    peerInitDone.set_value();

    if (networkingSession.joinable()) {
      networkingSession.join();
    }
  }

  std::vector<std::string> NameServer::getComputeNodes() {
    tdfs::Config& config = tdfs::Config::getInstance();

    ttp2::PeerSessionController::AddressedPacket addressedPacket;
    ttp2::Packet::Packet packet;
    ttp2::Packet::tdfs::FloatingNode floatingNode;
    packet.payload = floatingNode;
    packet.processId = tdfs::packet::helpers::generateProcessId(4);
    addressedPacket.packet = packet;
    addressedPacket.port = config.getNodePort();

    std::vector<std::string> computeNodes = {};
    std::vector<std::string> nodes = this->serverDiscovery->getDiscoveredAddresses();
    for (int index = 0; index < nodes.size(); index++) {
      addressedPacket.ip = nodes.at(index);
      this->peerSessionController->sendPacket(addressedPacket);

      // INFO: Wait for at least one packet
      while (!this->peerSessionController->hasPacket()) {}

      ttp2::Packet::Packet receivedPacket;
      bool hasFloatingPacketResponse = false;
      int lastPeekedPacketIndex = 0;
      while (!hasFloatingPacketResponse) {
        // INFO: Check if all received Packets have already been checked
        int receivedQueueSize = this->peerSessionController->receiveQueueSize();
        if (receivedQueueSize > lastPeekedPacketIndex) {
          for (int index = lastPeekedPacketIndex; index < receivedQueueSize; index++) {
            ttp2::PeerSessionController::PacketInfo packetInfo = this->peerSessionController->peekReceivedQueue(index);
            // INFO: Check if packet is from correct node
            if (!packetInfo.ip.compare(addressedPacket.ip) && packetInfo.port-1 == addressedPacket.port) {
              if (std::holds_alternative<ttp2::Packet::tdfs::FloatingNode>(packetInfo.payloadType)) {
                receivedPacket = this->peerSessionController->popReceivedPacket(index).packet;
                hasFloatingPacketResponse = true;
                continue;
              }
            }
            lastPeekedPacketIndex++;
          }
        }
      }

      if (!std::holds_alternative<ttp2::Packet::tdfs::FloatingNode>(receivedPacket.payload)) {
        logger->log(tablog::ERROR, "Expected FloatingNode packet!");
        return {};
      }

      ttp2::Packet::tdfs::FloatingNode floatingNode = std::get<ttp2::Packet::tdfs::FloatingNode>(receivedPacket.payload);
      if (!floatingNode.isFloating) {
        computeNodes.emplace_back(nodes.at(index));
      }
    }
    return computeNodes;
  }
}
