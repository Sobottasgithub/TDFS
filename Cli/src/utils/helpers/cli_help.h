#ifndef CLI_HELP_H
#define CLI_HELP_H

#include <string>
#include <map>

namespace tdfs::cli {
  class CliHelp {
    public:
      struct CommandHelp {
        std::string commandName = "";
        std::string command = "";
        std::map<std::string, std::string> flags = {};
        std::map<std::string, std::string> values = {};
        int maxLineSize = 1;
      };

      void displayHelp();

    private:
      std::string generateHeadder(const std::string title, int size);
      std::string generateFooter(int size);
      std::string generateCommandHelp(CommandHelp commandHelp, const int maxSize);
      std::string generateEnd(const int size);
  };
}

#endif
