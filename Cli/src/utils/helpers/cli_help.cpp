#include "cli_help.h"

#include <iostream>

namespace tdfs::cli {
    void CliHelp::displayHelp() {
    // INFO: MIN 15
    const int maxLineSize = 24;

    std::string startOutput = "╭";
    
    std::cout << "╭──────TDFS commands─────╮" << std::endl;
    std::cout << "│Quit: q                 │" << std::endl;
    std::cout << "│Connect: c              │" << std::endl;
    std::cout << "╰────────────────────────╯" << std::endl;
  }

  std::string CliHelp::generateHelp(CommandHelp) {
    std::string helpOutput = "│";
    return helpOutput;
  }

}
