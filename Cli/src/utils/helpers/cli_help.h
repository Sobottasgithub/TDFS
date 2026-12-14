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
        std::string synopsis = "";
        std::map<std::string, std::string> flags = {};
        int maxLineSize = 1;
      };

      void displayHelp(bool displayUnicode = true);

    private:
      bool displayUnicode = true;

      std::string generateHeadder(const std::string title, int size);
      std::string generateFooter(int size);
      std::string generateCommandHelp(CommandHelp commandHelp, const int maxSize);
      std::string generateEnd(const int size);
      std::string generateFlags(std::map<std::string, std::string> flags, const int size);
  };
}

#endif
