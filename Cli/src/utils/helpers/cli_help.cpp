#include "cli_help.h"

#include <iostream>

namespace tdfs::cli {
    void CliHelp::displayHelp() {
    // INFO: MIN 15
    const int maxLineSize = 24;

    std::cout << generateHeadder("TDFS─Commands", maxLineSize) << std::endl;
    std::cout << "│Quit: q                 │" << std::endl;
    std::cout << "│Connect: c              │" << std::endl;
    std::cout << generateFooter(maxLineSize) << std::endl;
  }

  std::string CliHelp::generateHeadder(const std::string title, int size) {
    const std::string infill = "─";

    int seperatorSize = (size - (title.size()+2));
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

  std::string CliHelp::generateCommandHelp(CommandHelp) {
    std::string helpOutput = "│";
    return helpOutput;
  }

}
