#include "api_server.h"

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <sys/epoll.h>
#include <variant>

#include <ttp2/network_helpers.h>
#include <ttp2/packet_types.h>
#include <ttp2/tdfs_packet_types.h>

#include <tablog_registry.h>
#include <tablog.h>

namespace tdfs {
  ApiServer::ApiServer(std::string interface, int port, std::shared_ptr<tdfs::ComputeCore> computeCore) {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");
    this->computeCore = computeCore;

    if (!ttp2::helpers::isValidInterface(interface)) {
      this->logger->log(tablog::ERROR, "Please provide a correct interface");
      return;
    }

    std::string ip = ttp2::helpers::getLocalIpAddress(interface);
    sockaddr_in serverAddress;
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(port);
    serverAddress.sin_addr.s_addr = inet_addr(ip.c_str());

    int serverSocket = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if(bind(serverSocket, (struct sockaddr *)&serverAddress, sizeof(serverAddress)) < 0) {
      this->logger->log(tablog::ERROR, "Bind failed!");
      return;
    }

    // Create epoll
    int epollFd = epoll_create1(0);
    if (epollFd == -1) {
        this->logger->log(tablog::ERROR, "Failed to create epoll!");
    }
    // Set epoll action for server
    struct epoll_event serverEvents;
    serverEvents.events = EPOLLIN | EPOLLOUT;
    serverEvents.data.fd = serverSocket;
    if (epoll_ctl(epollFd, EPOLL_CTL_ADD, serverSocket, &serverEvents) == -1) {
        this->logger->log(tablog::ERROR, "Failed to set epoll_ctl!");
        return;
    }

    listen(serverSocket, 5);
    std::vector<std::thread> clientConnections;
    while (true) {
      const int MAX_EVENTS = 10;
      struct epoll_event events[MAX_EVENTS];
      int epollRequestCount = epoll_wait(epollFd, events, MAX_EVENTS, -1);
    
      for (int index = 0; index < epollRequestCount; ++index) {
        if (events[index].data.fd == serverSocket) {
          int clientSocket = accept4(serverSocket, nullptr, nullptr, SOCK_NONBLOCK);
          this->logger->log(tablog::INFO, "New cli socket: " + std::to_string(clientSocket));

          clientConnections.push_back(std::thread([this, serverSocket, clientSocket]() {
            this->clientManager(serverSocket, clientSocket);
          }));
        }
      }
    }
  }
  
  void ApiServer::clientManager(int serverSocket, int clientSocket) {
    auto serverSessionController = std::make_shared<ttp2::ServerSessionController>(serverSocket, clientSocket);

    std::thread networkingSession([serverSessionController]() {
        serverSessionController->networkingSession();
    });

    this->computeCore->registerApiSocket(clientSocket);

    std::shared_ptr<std::filesystem::path> currentDir = std::make_shared<std::filesystem::path>(std::filesystem::path("/"));

    // INFO: The variables are not private because they are unique for every client.
    std::shared_ptr<SharedSessionVariables> sharedSessionVariables = std::make_shared<SharedSessionVariables>();
    sharedSessionVariables->serverSessionController = serverSessionController;
    sharedSessionVariables->clientSocket = clientSocket;
    sharedSessionVariables->currentDir = currentDir;
    
    std::thread sendRequestSessionThread([this, sharedSessionVariables]() {
      sendRequestSession(sharedSessionVariables);
    });

    std::thread returnSolutionSessionThread([this, sharedSessionVariables]() {
      returnSolutionSession(sharedSessionVariables);
    });

    if (sendRequestSessionThread.joinable()) {
      sendRequestSessionThread.join();
    }

    // INFO: Trigger returnSolutionSession signal to check connection
    this->computeCore->triggerCliNameServerResponseSession();

    if (returnSolutionSessionThread.joinable()) {
      returnSolutionSessionThread.join();   
    }

    if (networkingSession.joinable()) {
      networkingSession.join();
    }

    this->logger->log(tablog::INFO, "Terminated cli socket: " + std::to_string(clientSocket));

    this->computeCore->removeRegisteredApiSocket(clientSocket);
  }

  void ApiServer::sendRequestSession(std::shared_ptr<SharedSessionVariables> sharedSessionVariables) {
    std::shared_ptr<ttp2::ServerSessionController> serverSessionController = sharedSessionVariables->serverSessionController;
    int clientSocket = sharedSessionVariables->clientSocket;
    
    while (serverSessionController->isConnected()) {
      ttp2::Packet::Packet packet = serverSessionController->popRequest();
      if (!serverSessionController->isConnected()) {
        return;
      }
      this->logger->log(tablog::DEBUG, "Received packet id: " + std::to_string(packet.id));

      if (std::holds_alternative<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload)) {
        {
          std::lock_guard<std::mutex> lock(sharedSessionVariables->currentDirMutex);
          ttp2::Packet::tdfs::CopyFromLocal copyFromLocal = std::get<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload);
          copyFromLocal.requestId = clientSocket;

          std::filesystem::path realPath = *sharedSessionVariables->currentDir;
          if (!copyFromLocal.toFilePath.empty()) {
            std::filesystem::path toFilePath(copyFromLocal.toFilePath);
            realPath = (*sharedSessionVariables->currentDir / toFilePath).lexically_normal();

            if (!realPath.has_extension()) {
              std::filesystem::path fromFilePath(copyFromLocal.fromFilePath);
              realPath = (realPath / fromFilePath.filename()).lexically_normal();
            }
          } else {
            std::filesystem::path copyFromLocalPath(copyFromLocal.fromFilePath);
            realPath = (realPath / copyFromLocalPath).lexically_normal();
          }
          copyFromLocal.fromFilePath = realPath; 
          packet.payload = copyFromLocal;
        }
      }

      if (std::holds_alternative<ttp2::Packet::tdfs::Ls>(packet.payload)) {
        {
          std::lock_guard<std::mutex> lock(sharedSessionVariables->currentDirMutex);
          ttp2::Packet::tdfs::Ls ls = std::get<ttp2::Packet::tdfs::Ls>(packet.payload);
          ls.requestId = clientSocket;
          if (ls.directory.size() == 0) {
            ls.directory = sharedSessionVariables->currentDir->string();
          } else {
            std::filesystem::path directory = (*sharedSessionVariables->currentDir / std::filesystem::path(ls.directory)).lexically_normal();
            if (!directory.has_filename() && directory.has_parent_path() && directory.parent_path() != directory) {
              directory = directory.parent_path();
            }

            ls.directory = directory;
            logger->log(tablog::DEBUG, "lsDir: " + ls.directory);
          }
          packet.payload = ls;
        }
      }

      if (std::holds_alternative<ttp2::Packet::tdfs::Mkdir>(packet.payload)) {
        {
          std::lock_guard<std::mutex> lock(sharedSessionVariables->currentDirMutex);
          ttp2::Packet::tdfs::Mkdir mkdir = std::get<ttp2::Packet::tdfs::Mkdir>(packet.payload);
          mkdir.requestId = clientSocket;
          mkdir.currentDirPath = sharedSessionVariables->currentDir->string();
          packet.payload = mkdir;
        }
      }

      if (std::holds_alternative<ttp2::Packet::tdfs::Cd>(packet.payload)) {
        {
          std::lock_guard<std::mutex> lock(sharedSessionVariables->currentDirMutex);
          ttp2::Packet::tdfs::Cd cd = std::get<ttp2::Packet::tdfs::Cd>(packet.payload);
          cd.requestId = clientSocket;
          cd.currentDirPath = sharedSessionVariables->currentDir->string();
          packet.payload = cd;
        }
      }

      if (std::holds_alternative<ttp2::Packet::tdfs::Rm>(packet.payload)) {
        {
          std::lock_guard<std::mutex> lock(sharedSessionVariables->currentDirMutex);
          ttp2::Packet::tdfs::Rm rm = std::get<ttp2::Packet::tdfs::Rm>(packet.payload);
          rm.requestId = clientSocket;
          rm.path = (*sharedSessionVariables->currentDir / std::filesystem::path(rm.path)).lexically_normal();
          packet.payload = rm;
        }
      }

      if (std::holds_alternative<ttp2::Packet::tdfs::CopyToLocal>(packet.payload)) {
        {
          std::lock_guard<std::mutex> lock(sharedSessionVariables->currentDirMutex);
          ttp2::Packet::tdfs::CopyToLocal copyToLocal = std::get<ttp2::Packet::tdfs::CopyToLocal>(packet.payload);
          copyToLocal.requestId = clientSocket;
          copyToLocal.fromFilePath = (*sharedSessionVariables->currentDir / std::filesystem::path(copyToLocal.fromFilePath)).lexically_normal();
          packet.payload = copyToLocal;
        }
      }

      this->computeCore->pushApiRequest(packet);
    }
  }

  void ApiServer::returnSolutionSession(std::shared_ptr<SharedSessionVariables> sharedSessionVariables) {
    std::shared_ptr<ttp2::ServerSessionController> serverSessionController = sharedSessionVariables->serverSessionController;
    int clientSocket = sharedSessionVariables->clientSocket;

    while (serverSessionController->isConnected()) {
      if (!serverSessionController->isConnected()) {
        return;
      }

      if (this->computeCore->hasApiSocketSolution(clientSocket)) {
        if (!serverSessionController->isConnected()) {
          return;
        }
        ttp2::Packet::Packet packet = this->computeCore->getSolutionFromApiSocket(clientSocket);
        
        if (std::holds_alternative<ttp2::Packet::tdfs::Cd>(packet.payload)) {
          {
            std::lock_guard<std::mutex> lock(sharedSessionVariables->currentDirMutex);
            ttp2::Packet::tdfs::Cd cd = std::get<ttp2::Packet::tdfs::Cd>(packet.payload);
            if (cd.status) {
              sharedSessionVariables->currentDir = std::make_shared<std::filesystem::path>(cd.currentDirPath);
            }
          }
        }
        serverSessionController->pushResponse(packet);
      }
    }
  }
}
