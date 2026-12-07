#include "cli_help.h"

#include <iostream>
#include <vector>

namespace tdfs::cli {
    void CliHelp::displayHelp() {
    // INFO: MIN 15
    const int maxLineSize = 24;

    std::vector<CommandHelp> commandHelpCollection = {};
    CommandHelp quitCommandHelp = {"Quit", "q"};
    commandHelpCollection.emplace_back(quitCommandHelp);

    CommandHelp connectCommandHelp = {"Connect", "c"};
    commandHelpCollection.emplace_back(connectCommandHelp);

    std::cout << generateHeadder("TDFS─Commands", maxLineSize) << std::endl;
    for (int index = 0; index < commandHelpCollection.size(); index++) {
      std::cout << generateCommandHelp(commandHelpCollection.at(index), maxLineSize) << std::flush;
    }    
    std::cout << generateFooter(maxLineSize) << std::endl;
  }

  std::string CliHelp::generateHeadder(const std::string title, int size) {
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

    std::string helpOutput = "├";
    if (commandHelp.commandName.size() > 0) {
      if (commandHelp.command.size() > 0) {
        helpOutput += " " + commandHelp.commandName + ": ";
      } else {
        helpOutput += " " + commandHelp.commandName;
        helpOutput += generateEnd(maxSize - helpOutput.size());
        helpOutput += "\n";
      }
    }

    if (commandHelp.command.size() > 0) {
      helpOutput += commandHelp.command;
      helpOutput += generateEnd(maxSize - helpOutput.size());
      helpOutput += "\n";
    }
    
    return helpOutput;
  }

  std::string CliHelp::generateEnd(const int size) {
    std::string output = "";
    for (int index = 0; index < size+1; index++) {
      output += " ";
    }
    output += "│";
    return output;
  }
}
