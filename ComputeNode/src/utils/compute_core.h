#ifndef COMPUTE_CORE_H
#define COMPUTE_CORE_H

#include "file_manager.h"

#include <client_discovery.h>
#include <memory>
#include <map>
#include <ttp2/packet_types.h>
#include <ttp2/peer_session_controller.h>
#include <condition_variable>

#include <tablog.h>

namespace tdfs {
  class ComputeCore {
    public:
      ComputeCore();
      void computeCoreCycle();
      void pushApiRequest(ttp2::Packet::Packet packet);

      void registerApiSocket(const int socket);
      void pushSolutionToApiSocket(const int socket, ttp2::Packet::Packet packet);
      ttp2::Packet::Packet getSolutionFromApiSocket(const int socket);
      int getSolutionApiSocketSize(const int socket);
      bool hasApiSocketSolution(const int socket);
      void removeRegisteredApiSocket(const int socket);

      void triggerCliNameServerResponseSession();

      std::string getNameServerIp();

    private:
      std::shared_ptr<tablog::Tablog> logger;
      std::shared_ptr<FileManager> fileManager;
      std::shared_ptr<tud::ClientDiscovery> clientDiscovery;
      std::shared_ptr<ttp2::PeerSessionController> peerSessionController;

      std::condition_variable apiRequestConditionalVariable;
      std::mutex apiRequestMutex;
      std::condition_variable nameResponseConditionalVariable;
      std::vector<ttp2::Packet::Packet> apiRequests = {};

      std::mutex apiSolutionMutex;
      bool isApiSolutionTriggered = false;
      std::map<int, std::vector<ttp2::Packet::Packet>> apiSolutionMap;

      std::mutex nameServerIpMutex;

      void udpDiscoverySession();
      void peerControllerSession();
      void handleApiRequestSession();
      std::tuple<bool, int> waitForUdpResponse(const std::string& ip, const int& port, const int& processId);

      int generateProcessId(int length);
  };
}

#endif
