#include <atomic>
#include <memory>

#include <tablog_registry.h>
#include <tablog.h>

#include "utils/cli_engine.h"
#include "utils/args_interpreter.h"

int main(int argc, char *argv[]) {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    std::shared_ptr<tablog::Tablog> logger = std::make_shared<tablog::Tablog>();
    logger->configure("TDFS-CLI", true);
    registry->registerLogger("TDFS-CLI", logger);

    tdfs::ArgsInterpreter argsInterpreter(argc, argv);

    bool displayUnicode = true;
    std::vector<std::string> useUnicodeResult = argsInterpreter.getArg("-u", 1);
    if (useUnicodeResult.size() == 0) {
        useUnicodeResult = argsInterpreter.getArg("--unicode", 1);
    }
    if (useUnicodeResult.size() > 0) {
        if (useUnicodeResult.at(0) == "1") {
            displayUnicode = true;
        } else if (useUnicodeResult.at(0) == "0") {
            displayUnicode = false;
        } else {
            logger->log(tablog::ERROR, "Invalid argument " + useUnicodeResult.at(0) + " for flag unicode");
            return -1;
        }
    }
    
    tdfs::cli::CliEngine cliEngine(displayUnicode);
    return 0;
}
