#include "cli_engine.h"

#include <ttp2/client_session_controller.h>
#include <ttp2/packet_types.h>
#include <ttp2/tdfs_packet_types.h>
#include <filesystem>
#include <iostream>
#include <readline/readline.h>
#include <readline/history.h>
#include <string>
#include <variant>

#include "tokenizer.h"
#include "interpreter.h"
#include "helpers/cli_help.h"
#include "helpers/file_helpers.h"

namespace tdfs::cli {
  CliEngine::CliEngine(bool displayUnicode) {
    this->displayUnicode = displayUnicode;
    
    displayWelcomeMessage();
    createCurrentPrompt("");

    CliHelp cliHelp;

    char* query;
    bool queryCycle = true;
    while(queryCycle) {
      query = ::readline(this->currentPrompt.c_str());
      if (query == nullptr) {
        continue;
      }
      std::string stringQuery = query;
      if (stringQuery.length() == 0) {
        continue;
      }
      
      if (!stringQuery.compare("h")) {
        cliHelp.displayHelp(this->displayUnicode);
      } else if (!stringQuery.compare("q")) {
        this->apiClient.disconnect();
        queryCycle = false;
        std::cout << "terminated" << std::endl;
      } else if (!stringQuery.compare("c")) {
        connect();
      } else {
        if (this->apiClient.isConnected()) {
          executeCommand(stringQuery);

          if (!stringQuery.empty()) {
            ::add_history(stringQuery.c_str());
          }
        } else {
          std::cout << "\033[91m Failed:\033[0m Connect to TDFS node first!" << std::endl;
          createCurrentPrompt("");
        }
      }
    }
  }

  void CliEngine::executeCommand(const std::string stringQuery) {
    try {
      tokenizer::GenericCommand genericCommand = tokenizer::tokenize(stringQuery);
      ttp2::Packet::Packet packet = interpreter::interpret(genericCommand);
      this->apiClient.sendPacket(packet);

      if (std::holds_alternative<ttp2::Packet::tdfs::Ls>(packet.payload)
          || std::holds_alternative<ttp2::Packet::tdfs::Mkdir>(packet.payload)
          || std::holds_alternative<ttp2::Packet::tdfs::Cd>(packet.payload)
          || std::holds_alternative<ttp2::Packet::tdfs::Rm>(packet.payload)
          || std::holds_alternative<ttp2::Packet::tdfs::CopyToLocal>(packet.payload)
          || std::holds_alternative<ttp2::Packet::tdfs::CopyFromLocal>(packet.payload)) {
        while (!this->apiClient.hasResponse()) {}
        handleResponse(this->apiClient.popResonse());
      }
      
    } catch (const std::invalid_argument& invalidArgument) {
      std::cout << "\033[91m Failed:\033[0m invalid argument " << invalidArgument.what() << std::endl;
    } catch (const std::runtime_error& runtimeError) {
      std::cout << "\033[91m Failed:\033[0m runtime error " << runtimeError.what() << std::endl;
    }
  }

  void CliEngine::handleResponse(ttp2::Packet::Packet packet) {
    if (std::holds_alternative<ttp2::Packet::tdfs::LsSolution>(packet.payload)) {
      ttp2::Packet::tdfs::LsSolution lsSolution = std::get<ttp2::Packet::tdfs::LsSolution>(packet.payload);
      if (lsSolution.status) {
        for (int index = 0; index < lsSolution.content.size(); index++) {
          std::cout << lsSolution.content.at(index);

          if (index+1 < lsSolution.content.size()) {
            std::cout << " ";
          }
        }
        std::cout << std::endl;
      } else {
        std::cout << "\033[91m Failed:\033[0m no such file or directory" << std::endl;
      }
    } else if (std::holds_alternative<ttp2::Packet::tdfs::Mkdir>(packet.payload)) {
      ttp2::Packet::tdfs::Mkdir mkdir = std::get<ttp2::Packet::tdfs::Mkdir>(packet.payload);
      if (mkdir.status) {
        std::cout << "\033[92m Success \033[0m" << std::endl;
      } else {
        std::cout << "\033[91m Failed \033[0m" << std::endl;
      }
    } else if (std::holds_alternative<ttp2::Packet::tdfs::Cd>(packet.payload)) {
      ttp2::Packet::tdfs::Cd cd = std::get<ttp2::Packet::tdfs::Cd>(packet.payload);
      if (cd.status) {
        createCurrentPrompt(cd.currentDirPath);
      } else {
        std::cout << "\033[91m Failed:\033[0m directory not found" << std::endl;
      }
    } else if (std::holds_alternative<ttp2::Packet::tdfs::Error>(packet.payload)) {
      ttp2::Packet::tdfs::Error error = std::get<ttp2::Packet::tdfs::Error>(packet.payload);
      if (!error.status) {
        std::cout << "\033[91m Failed \033[0m" << error.message << std::endl;
      } else {
        std::cout << "\033[92m Success \033[0m" << std::endl;
      }
    } else if (std::holds_alternative<ttp2::Packet::tdfs::CopyToLocal>(packet.payload)) {
      ttp2::Packet::tdfs::CopyToLocal copyToLocal = std::get<ttp2::Packet::tdfs::CopyToLocal>(packet.payload);
      std::filesystem::path fallBackFileName = std::filesystem::path(copyToLocal.fromFilePath).filename();

      try {
        helpers::storeFile(copyToLocal.toFilePath, fallBackFileName, copyToLocal.payload);
      } catch (const std::runtime_error& error) {
        std::cout << "\033[91m Failed:\033[0m " << error.what() << std::endl;
      }
    }
  }

  void CliEngine::connect() {
    if (this->apiClient.isConnected()) {
      std::cout << "You are connected to: " << this->apiClient.getIp() << std::endl;
      std::string option = ::readline("(1) cancel\n(2) connect\n(3) disconnect\n choose: ");

      if (!option.compare("1")) {
        return;
      } else if (!option.compare("2")) {
        this->apiClient.disconnect();
        connectToTdfs();
      } else if (!option.compare("3")) {
        this->apiClient.disconnect();
        createCurrentPrompt("");
      } else {
        std::cout << "Unknown action!" << std::endl;
      }
      return;
    }
    try {
      connectToTdfs();
      createCurrentPrompt("/");
    } catch (const std::runtime_error& runtimeError) {
      std::cout << "\033[45;101m ERROR: \033[0m connection failed" << std::endl;
    }
  }

  void CliEngine::connectToTdfs() {
    char* ipV4 = ::readline(" Ip: ");
    char* charPort = ::readline(" Port: ");
    try {
      int port = std::stoi(charPort);
      this->apiClient.connect(ipV4, port);
    } catch (const std::invalid_argument&) {
      std::cout << "\033[91m Failed:\033[0m Invalid Port" << std::endl;
    } catch (const std::out_of_range&) {
      std::cout << "\033[91m Failed:\033[0m Port does not exist" << std::endl;
    }
  }

  void CliEngine::createCurrentPrompt(const std::string path) {
    if (path.size() == 0) {
      if (this->displayUnicode) {
        this->currentPrompt = basePrompt + " 🔌" + "> ";
      } else {
        this->currentPrompt = basePrompt + " \033[91m!\033[0m" + "> ";
      }
      return;
    }

    this->currentPrompt = basePrompt + " \033[32m" + path + "\033[0m> ";
  }

  void CliEngine::displayWelcomeMessage() {
    if (this->displayUnicode) {
      std::cout << "\33[35m  ╭──────╮╭────╮ ╭──────╮╭───────╮    ╭──────╮╭───╮   ╭──────╮\033[0m"<< std::endl;
      std::cout << "\33[35m  │      ││    ╰╮│      ││    ───┤    │      ││   │   │      │\033[0m"<< std::endl;
      std::cout << "\33[35m  ╰─╮  ╭─╯│  ── ││   ───┤├───    │    │   ───┤│   ╰──╮╰╮    ╭╯\033[0m"<< std::endl;
      std::cout << "\33[35m    │  │  │    ╭╯│   ╭──╯│       │    │      ││      │╭╯    ╰╮\033[0m"<< std::endl;
      std::cout << "\33[35m    ╰──╯  ╰────╯ ╰───╯   ╰───────╯    ╰──────╯╰──────╯╰──────╯\n\033[0m"<< std::endl;
    } else {
      std::cout << "\33[35m   _______ _____  _______ _______      ______ _____   _______ \033[0m"<< std::endl;
      std::cout << "\33[35m  |_     _|     \\|    ___|     __|    |      |     |_|_     _|\033[0m"<< std::endl;
      std::cout << "\33[35m    |   | |  --  |    ___|__     |    |   ---|       |_|   |_ \033[0m"<< std::endl;
      std::cout << "\33[35m    |___| |_____/|___|   |_______|    |______|_______|_______|\n\033[0m"<< std::endl;
    }

    std::cout << "Tablo Distributed File System" << std::endl;
    std::cout << "type 'h' for help" << std::endl;
  }
}
