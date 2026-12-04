#ifndef CLI_ENGINE_H
#define CLI_ENGINE_H

#include "api_client.h"

namespace tdfs {
  namespace cli {
    class CliEngine {
      public:
        CliEngine();

      private:
        const std::string basePrompt = "\033[45;97m TDFS \033[0m";
        std::string currentPrompt = basePrompt;
        
        ApiClient apiClient;

        void connect();
        void connectToTdfs();
        void executeCommand(const std::string stringQuery);
        void handleResponse(ttp2::Packet::Packet packet);
        void createCurrentPrompt(const std::string path);

        void displayWelcomeMessage();
        void displayHelp();
    };
  }
}

#endif
