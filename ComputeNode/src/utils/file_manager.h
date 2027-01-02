#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

#include <arrow/table.h>

#include <filesystem>
#include <memory>

#include <ttp2/packet_types.h>
#include <ttp2/tdfs_packet_types.h>

#include <tablog.h>

namespace tdfs {
  class FileManager {
    public:
      FileManager();

      void storeFile(ttp2::Packet::tdfs::CopyFromLocal copyFromLocal);
      bool createDirectory(std::filesystem::path newDirPath);
      bool rmFile(std::filesystem::path filePath);
      bool rmDir(std::filesystem::path dirPath);
      std::shared_ptr<arrow::Table> loadFileSnippet(std::filesystem::path filePath);

    private:
      std::shared_ptr<tablog::Tablog> logger;
      std::filesystem::path rootFilePath;
  };
}

#endif
