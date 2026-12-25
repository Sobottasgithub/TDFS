#ifndef API_SERVER_H
#define API_SERVER_H

#include "compute_core.h"

#include <ttp2/server_session_controller.h>

#include <string>
#include <memory>

#include <tablog.h>

namespace tdfs {
  class ApiServer {
    public:
      ApiServer(std::string interface, int port, std::shared_ptr<tdfs::ComputeCore> computeCore);
      
    private:
      std::shared_ptr<tablog::Tablog> logger;
      std::shared_ptr<tdfs::ComputeCore> computeCore;

      struct SharedSessionVariables {
        std::shared_ptr<ttp2::ServerSessionController> serverSessionController;
        int clientSocket;
        std::shared_ptr<std::filesystem::path> currentDir;
        std::mutex currentDirMutex;
      };

      void clientManager(int serverSocket, int clientSocket);
      void returnSolutionSession(std::shared_ptr<SharedSessionVariables> sharedSessionVariables);
      void sendRequestSession(std::shared_ptr<SharedSessionVariables> sharedSessionVariables);
  };
}

#endif
