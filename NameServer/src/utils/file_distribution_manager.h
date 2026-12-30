#ifndef FILE_DISTRIBUTION_MANAGER
#define FILE_DISTRIBUTION_MANAGER

#include "file_loacation_manager.h"
#include "config/config.h"

#include <tuple>
#include <memory>
#include <arrow/csv/api.h>
#include <filesystem>

#include <ttp2/peer_session_controller.h>
#include <server_discovery.h>
#include <tablog.h>

namespace tdfs {
  class FileDistributionManager {
    public:
      FileDistributionManager(std::shared_ptr<ttp2::PeerSessionController> peerSessionController);

      bool addFile(std::shared_ptr<arrow::Table> inputFile, const std::filesystem::path fileName, std::vector<std::string> computeNodeIps);
      std::tuple<bool, std::vector<std::string>> ls(const std::filesystem::path dirPath);

      std::tuple<bool, const std::filesystem::path> mkdir(const std::filesystem::path& currentPath,
                                                          const std::filesystem::path& createDirPath,
                                                          const std::vector<std::string>& nodeIps);
      std::tuple<bool, std::string> cd(const std::filesystem::path currentPath, const std::filesystem::path cdDirPath);
      std::tuple<bool, std::string> rm(const std::filesystem::path path, bool recursive, std::vector<std::string> computeNodeIps);
      std::tuple<bool, ttp2::Packet::tdfs::Snippet> copyToLocal(const std::filesystem::path fromFilePath, std::vector<std::string> computeNodeIps);
      bool getReplicationByIndex(ttp2::Packet::tdfs::Replication &replicationPacket);


    private:
      std::shared_ptr<tablog::Tablog> logger;
      FileLocationManager fileLocationManager;
      std::shared_ptr<ttp2::PeerSessionController> peerSessionController;
      tdfs::Config& config = tdfs::Config::getInstance();

      std::filesystem::path getUniqueFileName(std::filesystem::path fileName);
      std::tuple<bool, std::string> rmFile(const std::filesystem::path path);
      std::tuple<bool, std::string> rmDir(const std::filesystem::path path, std::vector<std::string> computeNodeIps);

      void setNextNodeReplicationIndex(int &nodeReplicationDistributionIndex, const int computeNodeIpCount);
      std::tuple<bool, int> waitForResponse(const std::string& ip, const int& port, const int& processId);
  };
}

#endif
