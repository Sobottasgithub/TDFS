#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

#include <filesystem>

#include <ttp2/packet_types.h>
#include <ttp2/tdfs_packet_types.h>

#include <tablog.h>

namespace tdfs {
  class FileManager {
    public:
      FileManager();

      void storeFile(ttp2::Packet::tdfs::CopyFromLocal copyFromLocal);
      void createDirectory(std::filesystem::path newDirPath);
      void rmFile(std::filesystem::path filePath);
      void rmDir(std::filesystem::path dirPath);
      void loadFile(ttp2::Packet::tdfs::CopyToLocal* copyToLocal);

    private:
      std::shared_ptr<tablog::Tablog> logger;
      std::filesystem::path rootFilePath;
  };
}

#endif
