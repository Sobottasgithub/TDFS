#include "compute_core.h"

#include "config/config.h"
#include "distribution_logic.h"

#include <ttp2/network_helpers.h>
#include <ttp2/packet_types.h>
#include <ttp2/peer_session_controller.h>
#include <ttp2/tdfs_packet_types.h>

#include <mutex>
#include <client_discovery.h>
#include <string>
#include <thread>
#include <random>
#include <chrono>
#include <cstdint>
#include <cstddef>
#include <functional>
#include <variant>

#include <tablog.h>
#include <tablog_registry.h>

namespace tdfs {
  ComputeCore::ComputeCore() {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");
    this->fileManager = std::make_shared<FileManager>();
  }

  void ComputeCore::computeCoreCycle() {
    std::thread discoveryThread([this]() {
      udpDiscoverySession();
    });

    std::thread peerSessionThread([this]() {
      peerControllerSession();
    });

    if (discoveryThread.joinable()) {
      discoveryThread.join();
    }

    if (peerSessionThread.joinable()) {
      peerSessionThread.join();
    }
  }

  void ComputeCore::udpDiscoverySession() {
    tdfs::Config& config = tdfs::Config::getInstance();

    std::string interface = config.getUdpDiscoveryInterface();
    int port = config.getUdpDiscoveryPort();
    this->clientDiscovery = std::make_shared<tud::ClientDiscovery>(interface, port, port, "TDFS");
    auto clientDiscovery = this->clientDiscovery;
    std::thread clientDiscoveryThread([clientDiscovery]() {
      clientDiscovery->discoveryCycle();
    });

    // DEBUG ONLY
    // WARNING: REMOVE LATER
    // logger->log(tablog::INFO, "~~ Discovered Addresses ~~");
    // std::vector<std::string> discoveredAddresses;
    // while(true) {
    //   std::vector<std::string> newDiscoveries = clientDiscovery->getDiscoveredAddresses();
    //   for (int index = 0; index < newDiscoveries.size(); index++) {
    //     if(std::find(discoveredAddresses.begin(), discoveredAddresses.end(), newDiscoveries[index]) == discoveredAddresses.end()) {
    //       logger->log(tablog::INFO, "--> " + newDiscoveries[index]);
    //       discoveredAddresses.push_back(newDiscoveries[index]);
    //     }
    //   }
      
    //   std::this_thread::yield();
    // }

    if (clientDiscoveryThread.joinable()) {
      clientDiscoveryThread.join();
    }
  }

  void ComputeCore::peerControllerSession() {
    tdfs::Config& config = tdfs::Config::getInstance();

    const std::string interface = config.getUdpInterface();
    const int port = config.getUpdPort();
    const std::string ipV4 = ttp2::helpers::getLocalIpAddress(interface);
    this->peerSessionController = std::make_shared<ttp2::PeerSessionController>(ipV4.c_str(), port);
    auto peerSessionController = this->peerSessionController;
    std::thread networkingSession([peerSessionController]() {
      peerSessionController->networkingSession();
    });

    std::thread handleApiRequestThread([this]() {
      handleApiRequestSession();
     });

    DistributionLogic distributionLogic;
    std::thread handleNameServerResponseThread([this]() {
      handleNameServerResponseSession();
    });

    if (handleNameServerResponseThread.joinable()) {
      handleNameServerResponseThread.join();
    }

    if (handleApiRequestThread.joinable()) {
      handleApiRequestThread.join();
    }

    if (networkingSession.joinable()) {
      networkingSession.join();
    }
  }

  void ComputeCore::handleNameServerResponseSession() {
    tdfs::Config& config = tdfs::Config::getInstance();
    while (this->peerSessionController->isConnected()) {
      ttp2::PeerSessionController::AddressedPacket addressedPacket = peerSessionController->popReceivedPacket();
      ttp2::Packet::Packet packet = addressedPacket.packet;
      if (std::holds_alternative<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload)) {
        ttp2::Packet::tdfs::CopyFromLocal copyFromLocal = std::get<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload);
        this->fileManager->storeFile(copyFromLocal);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::LsSolution>(packet.payload)) {
        ttp2::Packet::tdfs::LsSolution lsSolution = std::get<ttp2::Packet::tdfs::LsSolution>(packet.payload);
        pushSolutionToApiSocket(packet.requestId, packet);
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
          pushSolutionToApiSocket(packet.requestId, packet);
        }
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Cd>(packet.payload)) {
        ttp2::Packet::tdfs::Cd cd = std::get<ttp2::Packet::tdfs::Cd>(packet.payload);
        pushSolutionToApiSocket(packet.requestId, packet);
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
        pushSolutionToApiSocket(packet.requestId, packet);
      } else if (std::holds_alternative<ttp2::Packet::tdfs::Snippet>(packet.payload)) {
        ttp2::Packet::tdfs::Snippet snippetPacket = std::get<ttp2::Packet::tdfs::Snippet>(packet.payload);

        addressedPacket.ip = this->clientDiscovery->getDiscoveredAddresses().at(0);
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

  void ComputeCore::handleApiRequestSession() {
    tdfs::Config& config = tdfs::Config::getInstance();
    while (this->peerSessionController->isConnected()) {
      {
        std::unique_lock<std::mutex> lock(apiRequestMutex);
        apiRequestConditionalVariable.wait(lock, [this] {
          return !this->apiRequests.empty() || !this->peerSessionController->isConnected();
        });

        if (!this->peerSessionController->isConnected()) {
          break;
        }

        std::vector<std::string> discoveredNameServers = this->clientDiscovery->getDiscoveredAddresses();
        const int nameServerPort = config.getNameServerPort();
        if (discoveredNameServers.size() > 0) {
          const std::string nameServerIp = discoveredNameServers.at(0);
          {
            while (!this->apiRequests.empty()) {
              ttp2::Packet::Packet currentPacket = apiRequests.at(0);
              apiRequests.erase(apiRequests.begin());
              currentPacket.processId = generateProcessId(4);

              ttp2::PeerSessionController::AddressedPacket addressedPacket;
              addressedPacket.ip = nameServerIp;
              addressedPacket.port = nameServerPort;
              addressedPacket.packet = currentPacket;
              this->peerSessionController->sendPacket(addressedPacket);
            }
          }
        }
      }
    }
  }

  void ComputeCore::pushApiRequest(ttp2::Packet::Packet packet) {
    {
      std::lock_guard<std::mutex> lock(apiRequestMutex);
      apiRequests.emplace_back(packet);
    }
    apiRequestConditionalVariable.notify_one();
  }

  void ComputeCore::registerApiSocket(const int socket) {
    std::lock_guard<std::mutex> lock(this->apiSolutionMutex);
    this->apiSolutionMap.try_emplace(socket, std::vector<ttp2::Packet::Packet>{});
  }

  void ComputeCore::pushSolutionToApiSocket(const int socket, ttp2::Packet::Packet packet) {
    {
      std::lock_guard<std::mutex> lock(this->apiSolutionMutex);
      this->apiSolutionMap[socket].emplace_back(packet);
    }
    nameResponseConditionalVariable.notify_all();
  }

  ttp2::Packet::Packet ComputeCore::getSolutionFromApiSocket(const int socket) {
    std::lock_guard<std::mutex> lock(this->apiSolutionMutex);
    if (this->apiSolutionMap[socket].size() > 0) {
      ttp2::Packet::Packet packet = this->apiSolutionMap[socket].at(0);
      this->apiSolutionMap[socket].erase(this->apiSolutionMap[socket].begin());
      return packet;
    } else {
      ttp2::Packet::Packet emptyPacket;
      return emptyPacket;
    }
  }

  int ComputeCore::getSolutionApiSocketSize(const int socket) {
    std::lock_guard<std::mutex> lock(this->apiSolutionMutex);
    return this->apiSolutionMap[socket].size();
  }

  bool ComputeCore::hasApiSocketSolution(const int socket) {
    std::unique_lock<std::mutex> lock(this->apiSolutionMutex);
    nameResponseConditionalVariable.wait(lock, [this, socket] {
      return this->apiSolutionMap[socket].size() > 0 
             || !this->peerSessionController->isConnected()
             || this->isApiSolutionTriggered;
    });

    if (this->isApiSolutionTriggered) {
      this->isApiSolutionTriggered = false;
      return false;
    }

    if (!this->peerSessionController->isConnected()) {
      return false;
    }

    if (this->apiSolutionMap[socket].size() > 0) {
      return true;
    }
    return false;
  }

  void ComputeCore::removeRegisteredApiSocket(const int socket) {
    std::lock_guard<std::mutex> lock(this->apiSolutionMutex);
    this->apiSolutionMap.erase(socket);
  }

  void ComputeCore::triggerCliNameServerResponseSession() {
    {
      std::lock_guard<std::mutex> lock(this->apiSolutionMutex);
      this->isApiSolutionTriggered = true;
    }
    nameResponseConditionalVariable.notify_all();
  }

  int ComputeCore::generateProcessId(int length) {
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

  std::tuple<bool, int> ComputeCore::waitForUdpResponse(const std::string& ip, const int& port, const int& processId) {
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
