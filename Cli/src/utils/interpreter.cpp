#include "interpreter.h"

#include "tokenizer.h"
#include "helpers/file_helpers.h"

#include <filesystem>
#include <stdexcept>

#include <ttp2/packet_types.h>
#include <ttp2/tdfs_packet_types.h>

namespace {
  ttp2::Packet::tdfs::Ls interpretLs(tdfs::cli::tokenizer::GenericCommand genericCommand) {
    ttp2::Packet::tdfs::Ls ls;

    // TODO: Ls will support -C, -d, -h, -q, -R, -t, -S, -r, -u, -e someday
    if (genericCommand.flags.size() > 0)
      throw std::invalid_argument("Ls unsupported flag(s)");

    if (genericCommand.values.size() > 1)
      throw std::invalid_argument("Ls supports only one value: path");

    if (genericCommand.values.size() == 1) {
      ls.directory = genericCommand.values.at(0);
    } else {
      ls.directory = {};  
    }
    
    return ls;
  }

  ttp2::Packet::tdfs::CopyFromLocal interpretCopyFromLocal(tdfs::cli::tokenizer::GenericCommand genericCommand) {
    ttp2::Packet::tdfs::CopyFromLocal copyFromLocal;

    if (genericCommand.flags.size() > 0)
      throw std::invalid_argument("CopyFromLocal unsupported flag(s)");

    if (genericCommand.values.size() > 2 || genericCommand.values.size() < 1)
      throw std::invalid_argument("CopyFromLocal supports only one value: path");

    std::filesystem::path filePath = std::filesystem::path(genericCommand.values.at(0));
    copyFromLocal.fromFilePath = filePath.filename();

    if (genericCommand.values.size() >= 2) {
      copyFromLocal.toFilePath = genericCommand.values.at(1);
    }

    std::shared_ptr<arrow::Table> file = tdfs::cli::helpers::openFile(filePath);
    copyFromLocal.start = 0;
    copyFromLocal.end = file->num_rows();
    copyFromLocal.payload = file;

    return copyFromLocal;
  }

  ttp2::Packet::tdfs::Mkdir interpretMkdir(tdfs::cli::tokenizer::GenericCommand genericCommand) {
    ttp2::Packet::tdfs::Mkdir mkdir;

    if (genericCommand.flags.size() > 0)
      throw std::invalid_argument("Mkdir unsupported flag(s)");

    if (genericCommand.values.size() > 1)
      throw std::invalid_argument("Mkdir supports maximum one value: dir");

    if (genericCommand.values.size() < 1) {
      mkdir.dirPath = "";
    } else {
      mkdir.dirPath = genericCommand.values.at(0);
    }

    return mkdir;
  }

  ttp2::Packet::tdfs::Cd interpretCd(tdfs::cli::tokenizer::GenericCommand genericCommand) {
    ttp2::Packet::tdfs::Cd cd;

    if (genericCommand.flags.size() > 0)
      throw std::invalid_argument("Cd unsupported flag(s)");

    if (genericCommand.values.size() > 1 || genericCommand.values.size() < 1)
      throw std::invalid_argument("Cd supports only one value: dir");

    cd.dirPath = genericCommand.values.at(0);
    return cd;
  }

  ttp2::Packet::tdfs::Rm interpretRm(tdfs::cli::tokenizer::GenericCommand genericCommand) {
    ttp2::Packet::tdfs::Rm rm;

    for (int index = 0; index < genericCommand.flags.size(); index++) {
      if (!genericCommand.flags.at(index).compare("-r")) {
        rm.recursive = true;
      } else {
        throw std::invalid_argument("Rm does not support flag: " + genericCommand.flags.at(index));
      }
    }

    if (genericCommand.values.size() > 1 || genericCommand.values.size() < 1)
      throw std::invalid_argument("Rm requires only one value: path");
    rm.path = genericCommand.values.at(0);

    return rm;
  }

  ttp2::Packet::tdfs::CopyToLocal interpretCopyToLocal(tdfs::cli::tokenizer::GenericCommand genericCommand) {
    ttp2::Packet::tdfs::CopyToLocal copyToLocal;

    if (genericCommand.flags.size() > 0)
      throw std::invalid_argument("CopyToLocal unsupported flag(s)");

    if (genericCommand.values.size() > 2 || genericCommand.values.size() < 2)
      throw std::invalid_argument("CopyToLocal supports only two values: fromFilePath, toFilePath");

    copyToLocal.fromFilePath = genericCommand.values.at(0);
    copyToLocal.toFilePath = genericCommand.values.at(1);
    return copyToLocal;
  }
}

namespace tdfs::cli::interpreter {
  ttp2::Packet::Packet interpret(tokenizer::GenericCommand genericCommand) {
    ttp2::Packet::Packet packet;
    if (!genericCommand.command.compare("ls")) {
      packet.payload = interpretLs(genericCommand);
    } else if (!genericCommand.command.compare("copyFromLocal")) {
      packet.payload = interpretCopyFromLocal(genericCommand);
    } else if (!genericCommand.command.compare("mkdir")) {
      packet.payload = interpretMkdir(genericCommand);
    } else if (!genericCommand.command.compare("cd")) {
      packet.payload = interpretCd(genericCommand);
    } else if (!genericCommand.command.compare("rm")) {
      packet.payload = interpretRm(genericCommand);
    } else if (!genericCommand.command.compare("copyToLocal")) {
      packet.payload = interpretCopyToLocal(genericCommand);
    } else {
      throw std::invalid_argument("Unknown command. Type 'h' for help.");
    }
    return packet;
  }
}
