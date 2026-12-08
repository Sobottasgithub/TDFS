#include "name_server_core.h"

#include <network_helpers.h>
#include <packet_types.h>
#include <peer_session_controller.h>
#include <string>
#include <tablog.h>
#include <tdfs_packet_types.h>
#include <thread>

#include "config/config.h"
#include "file_distribution_manager.h"

#include <tablog_registry.h>
#include <variant>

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
    FileDistributionManager fileDistributionManager(this->serverDiscovery, this->peerSessionController);

    // TODO: Refactor later!!!!
    while (true) {
      if (this->peerSessionController->hasPacket()) {
        ttp2::PeerSessionController::AddressedPacket addressedPacket = peerSessionController->popReceivedPacket();
        ttp2::Packet::Packet packet = addressedPacket.packet;
        if (std::holds_alternative<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload)) {
          ttp2::Packet::tdfs::CopyFromLocal copyFromLocal = std::get<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload);
          fileDistributionManager.addFile(copyFromLocal.payload, copyFromLocal.filePath);
        } else if (std::holds_alternative<ttp2::Packet::tdfs::Ls>(packet.payload)) {
          ttp2::Packet::tdfs::Ls ls = std::get<ttp2::Packet::tdfs::Ls>(packet.payload);
          auto [status, content] = fileDistributionManager.ls(ls.directory);
          ttp2::Packet::tdfs::LsSolution lsSolution;
          lsSolution.requestId = ls.requestId;
          lsSolution.content = content;
          lsSolution.status = status;

          addressedPacket.packet.payload = lsSolution; 
          addressedPacket.port = addressedPacket.port - 1; // INFO: subtract send port -1 to get receive port
          this->peerSessionController->sendPacket(addressedPacket);
        } else if (std::holds_alternative<ttp2::Packet::tdfs::Mkdir>(packet.payload)) {
          ttp2::Packet::tdfs::Mkdir mkdir = std::get<ttp2::Packet::tdfs::Mkdir>(packet.payload);
          mkdir.status = fileDistributionManager.mkdir(mkdir.currentDirPath, mkdir.dirPath);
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
        }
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
}
