#ifndef CLI_ENGINE_H
#define CLI_ENGINE_H

#include "api_client.h"

namespace tdfs {
  namespace cli {
    class CliEngine {
      public:
        CliEngine(bool displayUnicode = true);

      private:
        const std::string basePrompt = "\033[45;97;1m TDFS \033[0m";
        std::string currentPrompt = basePrompt;
        bool displayUnicode = true;
        
        ApiClient apiClient;

        void connect();
        void connectToTdfs();
        void executeCommand(const std::string stringQuery);
        void handleResponse(ttp2::Packet::Packet packet);
        void createCurrentPrompt(const std::string path);

        void displayWelcomeMessage();
    };
  }
}

#endif
