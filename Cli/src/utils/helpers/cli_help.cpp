#include "cli_help.h"

#include <iostream>
#include <vector>

namespace tdfs::cli {
  void CliHelp::displayHelp(bool displayUnicode) {
    this->displayUnicode = displayUnicode;
    const int maxLineSize = 50;

    std::vector<CommandHelp> commandHelpCollection = {};
    CommandHelp quitCommandHelp = {"Quit", "q"};
    commandHelpCollection.emplace_back(quitCommandHelp);

    CommandHelp connectCommandHelp = {"Connect", "c"};
    commandHelpCollection.emplace_back(connectCommandHelp);

    CommandHelp lsCommandHelp = {"List contents", "ls", "[DIRECTORY] [FLAGS]"};
    lsCommandHelp.flags.emplace("-d", "list dirs only");
    commandHelpCollection.emplace_back(lsCommandHelp);

    CommandHelp cdCommandHelp = {"Change directory", "cd", "[DIRECTORY]"};
    commandHelpCollection.emplace_back(cdCommandHelp);

    CommandHelp copyFromLocalCommandHelp = {"Copy from local", "copyFromLocal", "[FROM FILE PATH] [TARGET FILE PATH]"};
    commandHelpCollection.emplace_back(copyFromLocalCommandHelp);

    CommandHelp mkdirCommandHelp = {"Make directory", "mkdir", "[DIRECTORY]"};
    commandHelpCollection.emplace_back(mkdirCommandHelp);

    CommandHelp rmCommandHelp = {"Remove", "rm", "[FLAGS] [DIRECTORY]"};
    rmCommandHelp.flags.emplace("-r", "recursive");
    commandHelpCollection.emplace_back(rmCommandHelp);

    CommandHelp copyToLocalCommandHelp = {"Copy to local", "copyToLocal", "[FROM FILE PATH] [TO FILE PATH]"};
    commandHelpCollection.emplace_back(copyToLocalCommandHelp);

    std::cout << generateHeadder("TDFS─Commands", maxLineSize) << std::endl;
    for (int index = 0; index < commandHelpCollection.size(); index++) {
      std::cout << generateCommandHelp(commandHelpCollection.at(index), maxLineSize) << std::flush;
    }    
    std::cout << generateFooter(maxLineSize) << std::endl;
  }

  std::string CliHelp::generateHeadder(const std::string title, int size) {
    if (!this->displayUnicode) {
      return title;
    }

    const std::string infill = "─";

    int seperatorSize = size - (title.size());
    int leftSeperator = seperatorSize / 2;
    int rightSeperator = seperatorSize - leftSeperator;

    std::string output = "";
    output += "╭";

    for (int index = 0; index < leftSeperator; index++) {
      output += infill;
    }

    output += title;

    for (int index = 0; index < rightSeperator; index++) {
      output += infill;
    }

    output += "╮";

    return output;
  }

  std::string CliHelp::generateFooter(int size) {
    if (!this->displayUnicode) {
      return "";
    }

    int seperatorSize = size - 2;
    std::string output = "╰";

    for (int index = 0; index < seperatorSize; index++) {
      output += "─";
    }

    output += "╯";

    return output;
  }

  std::string CliHelp::generateCommandHelp(CommandHelp commandHelp, const int maxSize) {
    if (commandHelp.command.size() == 0 && commandHelp.commandName.size() == 0) {
      return "";
    }

    std::string helpOutput = "";
    if (!this->displayUnicode) {
      helpOutput += "-";
    } else {
      helpOutput += "├";
    }

    {
      // INFO: Store size as a variable because of ansi escape code taking size too
      int commandNameSize = helpOutput.size();
      if (commandHelp.commandName.size() > 0) {
        if (commandHelp.command.size() > 0) {
          helpOutput += " \33[94;1m" + commandHelp.commandName + "\033[0m: ";
          commandNameSize += 3 + commandHelp.commandName.size();
        } else {
          helpOutput += " \33[94;1m"+ commandHelp.commandName + "\033[0m";
          commandNameSize += 1 + commandHelp.commandName.size();
          helpOutput += generateEnd(maxSize - commandNameSize);
          helpOutput += "\n";
        }
      }

      if (commandHelp.command.size() > 0) {
        helpOutput += commandHelp.command;
        commandNameSize += commandHelp.command.size();
        helpOutput += generateEnd(maxSize - commandNameSize);
        helpOutput += "\n";
      }
    }

    if (commandHelp.synopsis.size() > 0) {
      std::string synopsis = "";
      if (!this->displayUnicode) {
        synopsis = "  - SYNOPSIS ";
      } else {
        synopsis = "│ ├ SYNOPSIS ";
      }

      synopsis += commandHelp.synopsis;
      synopsis += generateEnd((maxSize - synopsis.size())+2);
      helpOutput += synopsis + "\n";
    }

    if (commandHelp.flags.size() > 0) {
      helpOutput += generateFlags(commandHelp.flags, maxSize);
    }
    
    return helpOutput;
  }

  std::string CliHelp::generateEnd(const int size) {
    if (!this->displayUnicode) {
      return "";
    }

    std::string output = "";
    for (int index = 0; index < size+1; index++) {
      output += " ";
    }
    output += "│";
    return output;
  }

  std::string CliHelp::generateFlags(std::map<std::string, std::string> flags, const int size) {
    if (flags.size() <= 0) {
      return "";
    }
    std::string output = "";

    {
      std::string flagOutput = "";
      if (!this->displayUnicode) {
        flagOutput += "  - FLAGS ";
      } else {
        flagOutput += "│ ├ FLAGS ";
      }
      flagOutput += generateEnd((size - flagOutput.size())+2);
      flagOutput += "\n";
      output += flagOutput;
    }

    for (const auto& [flag, description] : flags) {
      std::string flagOutput = "";
      if (!this->displayUnicode) {
        flagOutput = "  -- " + flag + " " + description;
      } else {
        flagOutput = "│ ├─ " + flag + " " + description;
      }
      flagOutput += generateEnd((size - flagOutput.size())+4);
      flagOutput += "\n";
      output += flagOutput;
    }

    return output;
  }
}
