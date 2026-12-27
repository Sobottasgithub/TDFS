#include "file_distribution_manager.h"
#include "file_loacation_manager.h"

#include <arrow/csv/options.h>
#include <arrow/io/api.h>
#include <arrow/api.h>
#include <arrow/table.h>

#include <chrono>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>

#include <ttp2/packet_types.h>
#include <ttp2/peer_session_controller.h>
#include <ttp2/tdfs_packet_types.h>

#include <tablog.h>
#include <tablog_registry.h>

namespace tdfs {
  FileDistributionManager::FileDistributionManager(std::shared_ptr<ttp2::PeerSessionController> peerSessionController) {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");

    this->peerSessionController = peerSessionController;

    this->logger->log(tablog::DEBUG, "Done!");
  }

  bool FileDistributionManager::addFile(std::shared_ptr<arrow::Table> inputFile, const std::filesystem::path fileName, std::vector<std::string> computeNodeIps) {
    if (computeNodeIps.empty()) {
      this->logger->log(tablog::ERROR, "No compute nodes available to store file");
      return false;
    }

    std::filesystem::path newFileName = getUniqueFileName(fileName);
    bool status = this->fileLocationManager.createFile(newFileName);

    if (!status) {
      return false;
    }

    int currentReplicationCount = config.getReplications();
    if (computeNodeIps.size() < currentReplicationCount) {
      bool displayedWarning = false;
      while (computeNodeIps.size() < currentReplicationCount) {
        if (!displayedWarning) {
          this->logger->log(tablog::WARNING, "Node count was not sufficient to satisfy replication count. Scaling down replication count...");
          displayedWarning = true;
        }
        currentReplicationCount--;
      }
    }

    const int64_t blockSize = config.getBlocksize();
    const int64_t totalRows = inputFile->num_rows();
    const int nodePort = config.getNodePort();
    int64_t offset = 0;
    int snippetIndex = 0;
    int nodeReplicationDistributionIndex = 0;
    while (offset < totalRows) {
        int64_t currentBatchSize = std::min(blockSize, totalRows - offset);
        this->fileLocationManager.createSnippet(newFileName, currentBatchSize, offset, (offset + currentBatchSize - 1));
        std::shared_ptr<arrow::Table> slicedTableBlock = inputFile->Slice(offset, currentBatchSize);

        logger->log(tablog::DEBUG, "Processing rows " + std::to_string(offset) + " to " + std::to_string(offset + currentBatchSize - 1));
        std::filesystem::path snippetFilePath = (newFileName.parent_path().empty()
                                                     ? std::filesystem::path(".")
                                                     : newFileName.parent_path()) /
                                                (newFileName.stem().string() + "-snippet-" +
                                                 std::to_string(snippetIndex) +
                                                 newFileName.extension().string());
      
        logger->log(tablog::DEBUG, "fileName: " + snippetFilePath.string());
        for (int replicationIndex = 0; replicationIndex < currentReplicationCount; replicationIndex++) {
          const std::string nodeIpV4 = computeNodeIps.at(nodeReplicationDistributionIndex);

          // INFO: Create Node Packet
          ttp2::Packet::tdfs::CopyFromLocal copyFromLocal;
          copyFromLocal.fromFilePath = snippetFilePath;
          copyFromLocal.start = offset;
          copyFromLocal.end = (offset + currentBatchSize - 1);
          copyFromLocal.payload = slicedTableBlock;
          ttp2::Packet::Packet packet;
          packet.payload = copyFromLocal;
          ttp2::PeerSessionController::AddressedPacket addressedPacket;
          addressedPacket.ip = nodeIpV4.c_str();
          addressedPacket.port = nodePort;
          addressedPacket.packet = packet;
          this->peerSessionController->sendPacket(addressedPacket);
          
          this->fileLocationManager.createReplication(newFileName, snippetIndex, snippetFilePath, nodeIpV4);

          setNextNodeReplicationIndex(nodeReplicationDistributionIndex, computeNodeIps.size());
        }

        // INFO: Ensure even node distribution
        if (computeNodeIps.size() % 2 == 0) {
          setNextNodeReplicationIndex(nodeReplicationDistributionIndex, computeNodeIps.size());
        }

        snippetIndex++;
        offset += currentBatchSize;
    }
    
    return true;
  }

  std::tuple<bool, std::vector<std::string>> FileDistributionManager::ls(const std::filesystem::path dirPath) {
    return this->fileLocationManager.ls(dirPath);
  }

  std::filesystem::path FileDistributionManager::getUniqueFileName(std::filesystem::path fileName) {
    std::vector<std::filesystem::path> existingFileNames = this->fileLocationManager.getFileNames(fileName.parent_path());

    bool uniqueNameNotFound = true;
    int fileNameDuplicateExtention = 0;
    const std::filesystem::path originalFileName = fileName.filename();
    std::filesystem::path newFileName = originalFileName;
    while(uniqueNameNotFound) {
      bool fileNameFound = false;
      for (int index = 0; index < existingFileNames.size(); index++) {
        if (!existingFileNames.at(index).compare(newFileName.string()))  {
          fileNameFound = true;
        }
      }

      if (fileNameFound) {
        fileNameDuplicateExtention++;
        newFileName = originalFileName.stem().string() +
                      "(" + std::to_string(fileNameDuplicateExtention) + ")" +
                      originalFileName.extension().string();
      } else {
        uniqueNameNotFound = false;
      }
    }

    std::filesystem::path finalDirPath = (fileName.parent_path() / newFileName).lexically_normal(); 
    return finalDirPath;
  }

  std::tuple<bool, const std::filesystem::path> FileDistributionManager::mkdir(const std::filesystem::path& currentPath,
                                                                               const std::filesystem::path& createDirPath,
                                                                               const std::vector<std::string>& nodeIps) {
    // INFO: correct Filepath
    std::filesystem::path realMkdirPath;
    if (createDirPath.empty()) {
      return {false, ""};
    } else if (createDirPath == "/") {
      realMkdirPath = createDirPath;
    } else {
      if (createDirPath.lexically_normal() == ".") {
        return {false, ""};
      }

      realMkdirPath = (currentPath / createDirPath).lexically_normal();
    }

    // INFO: Check if file
    if (std::filesystem::path(realMkdirPath).has_extension()) {
      return {false, ""};
    }

    // INFO: Escape last /
    if (realMkdirPath.filename().empty() && realMkdirPath != realMkdirPath.root_path()) {
      realMkdirPath = realMkdirPath.parent_path();
    } else if (realMkdirPath == realMkdirPath.root_path() || realMkdirPath.empty()) {
      return {false, ""};
    }

    ttp2::Packet::tdfs::Mkdir mkdirSolution;
    mkdirSolution.status = true;
    mkdirSolution.currentDirPath = realMkdirPath;
    mkdirSolution.dirPath = realMkdirPath;
    mkdirSolution.createOnNode = true;
    ttp2::Packet::Packet mkdirPacket;
    mkdirPacket.payload = mkdirSolution;
    ttp2::PeerSessionController::AddressedPacket mkdirAddressedPacket;
    mkdirAddressedPacket.packet = mkdirPacket;
    mkdirAddressedPacket.port = this->config.getNodePort();

    for (const std::string& computeNodeIp : nodeIps) {
      mkdirAddressedPacket.ip = computeNodeIp;
      this->peerSessionController->sendPacket(mkdirAddressedPacket);

      const auto& [status, index] = waitForResponse(mkdirAddressedPacket.ip, mkdirAddressedPacket.port, mkdirAddressedPacket.packet.processId);

      this->peerSessionController->popReceivedPacket(index);
      logger->log(tablog::INFO,"Mkdir on " + mkdirAddressedPacket.ip + " successful!");
      // TODO: set node as owning the dir in file_location_manager
    }

    return {this->fileLocationManager.mkdir(realMkdirPath), realMkdirPath};
  }

  std::tuple<bool, std::string> FileDistributionManager::cd(const std::filesystem::path currentPath, const std::filesystem::path cdDirPath) {
    // INFO: correct Filepath
    std::filesystem::path realDirPath;
    realDirPath = (currentPath / cdDirPath).lexically_normal();
    if (realDirPath.empty()) {
      return {false, currentPath};
    }
    
    // INFO: Check if file
    if (std::filesystem::path(realDirPath).has_extension()) {
      return {false, currentPath};
    }

    // INFO: Escape last /
    if (realDirPath.filename().empty() && realDirPath != realDirPath.root_path()) {
      realDirPath = realDirPath.parent_path();
    } else if (realDirPath.empty()) {
      return {false, currentPath};
    }

    if (!this->fileLocationManager.isExistingDir(realDirPath)) {
      return {false, currentPath};
    }

    return {true, realDirPath};
  }

  std::tuple<bool, std::string> FileDistributionManager::rm(const std::filesystem::path path, bool recursive, std::vector<std::string> computeNodeIps) {
    // INFO: correct Filepath
    std::filesystem::path realRmPath;
    if (path.empty()) {
      return {false, "File or directory does not exist"};
    } else if (path == "/") {
      realRmPath = path;
    } else {
      if (path.lexically_normal() == ".") {
        return {false, "File or directory is not a valid path"};
      }

      realRmPath = path.lexically_normal();
    }

    // INFO: Check if file
    if (std::filesystem::path(realRmPath).has_extension()) {
      return rmFile(realRmPath);
    } else {
      // INFO: Escape last /
      if (realRmPath.filename().empty() && realRmPath != realRmPath.root_path()) {
        realRmPath = realRmPath.parent_path();
      } else if (realRmPath == realRmPath.root_path() || realRmPath.empty()) {
        return {false, "Empty is not a file or directory"};
      }
      if (recursive) {
        return rmDir(realRmPath, computeNodeIps);
      }
      return {false, "Removing a directory requires '-r' flag"};
    }

    return {true, ""}; 
  }

  std::tuple<bool, std::string> FileDistributionManager::rmFile(const std::filesystem::path path) {
    ttp2::PeerSessionController::AddressedPacket addressedPacket;
    addressedPacket.port = this->config.getNodePort();
    ttp2::Packet::Packet packet;
    ttp2::Packet::tdfs::Rm rm;

    std::vector<FileLocationManager::Snippet> snippets = this->fileLocationManager.getSnippets(path);
    for (int index = 0; index < snippets.size(); index++) {
      logger->log(tablog::DEBUG, "Snippet id " + std::to_string(snippets.at(index).id));
      std::vector<FileLocationManager::Replication> replications = this->fileLocationManager.getReplications(path, snippets.at(index).id);
      for (int replicationIndex = 0; replicationIndex < replications.size(); replicationIndex++) {
        FileLocationManager::Replication replication = replications.at(0);
        rm.path = replication.filePath;
        packet.payload = rm;
        addressedPacket.packet = packet;
        addressedPacket.ip = replication.storageNodeIpv4;
        this->peerSessionController->sendPacket(addressedPacket);
      }
    }
    
    return this->fileLocationManager.rmFile(path);
  }

  std::tuple<bool, std::string> FileDistributionManager::rmDir(const std::filesystem::path path, std::vector<std::string> computeNodeIps) {
    ttp2::PeerSessionController::AddressedPacket addressedPacket;
    addressedPacket.port = this->config.getNodePort();
    ttp2::Packet::Packet packet;
    ttp2::Packet::tdfs::Rm rm;
    rm.path = path;

    for (int index = 0; index < computeNodeIps.size(); index++) {
      addressedPacket.ip = computeNodeIps.at(index);
      packet.payload = rm;
      addressedPacket.packet = packet;
      this->peerSessionController->sendPacket(addressedPacket);
    }

    if(this->fileLocationManager.rmDir(path)) {
      return {true, ""};
    }
    return {false, "Dir does not exist"};
  }

  std::tuple<bool, std::shared_ptr<arrow::Table>> FileDistributionManager::copyToLocal(const std::filesystem::path fromFilePath, std::vector<std::string> computeNodeIps) {
    std::shared_ptr<arrow::Table> resultTable = nullptr;

    ttp2::PeerSessionController::AddressedPacket addressedPacket;
    addressedPacket.port = this->config.getNodePort();
    ttp2::Packet::Packet packet;
    ttp2::Packet::tdfs::CopyToLocal copyToLocal;

    std::vector<FileLocationManager::Snippet> snippets = this->fileLocationManager.getSnippets(fromFilePath);
    int replicationIndex = 0;
    for (int snippetIndex = 0; snippetIndex < snippets.size(); snippetIndex++) {
      if (snippetIndex < this->fileLocationManager.getReplications(fromFilePath, snippetIndex).size()) {
        // TODO: Check that replicationIndex < replications.size
        auto [status, ip, path] = this->fileLocationManager.selectReplication(fromFilePath, snippetIndex, replicationIndex);
        // INFO ERROR: File or Directory does not exist
        if (!status) {
          return {false, nullptr};
        }

        // INFO: check if required node is online
        int discoveredCount = count(computeNodeIps.begin(), computeNodeIps.end(), ip);
        if (discoveredCount > 0) {
          copyToLocal.fromFilePath = path;
          packet.payload = copyToLocal;
          addressedPacket.packet = packet;
          addressedPacket.ip = ip;
          this->peerSessionController->sendPacket(addressedPacket);
          logger->log(tablog::DEBUG, "ip: " + ip + " path: " + path);

          // INFO: Wait for at least one packet
          std::mutex timeOutMutex;
          bool timedOut = false;
          std::thread timeOutThread([&timeOutMutex, &timedOut]() {
            int count = 100;
            while (count >= 0) {
              {
                std::lock_guard<std::mutex> lock(timeOutMutex);
                if (timedOut) {
                  count = 0;
                  break;
                }
              }
              std::this_thread::sleep_for(std::chrono::milliseconds(100));
              count--;
            }
            std::lock_guard<std::mutex> lock(timeOutMutex);
            timedOut = true;
          });

          while (!this->peerSessionController->hasPacket()) {
            std::lock_guard<std::mutex> lock(timeOutMutex);
            if (timedOut) {
              break;
            }
          }

          ttp2::Packet::Packet receivedPacket;
          bool hasFloatingPacketResponse = false;
          int lastPeekedPacketIndex = 0;
          while (!hasFloatingPacketResponse) {
            // INFO: Check if all received Packets have already been checked
            int receivedQueueSize = this->peerSessionController->receiveQueueSize();
            if (receivedQueueSize > lastPeekedPacketIndex) {
              for (int index = lastPeekedPacketIndex; index < receivedQueueSize; index++) {
                ttp2::PeerSessionController::PacketInfo packetInfo = this->peerSessionController->peekReceivedQueue(index);
                // INFO: Check if packet is from correct node
                if (!packetInfo.ip.compare(addressedPacket.ip) && packetInfo.port-1 == addressedPacket.port) {
                  if (std::holds_alternative<ttp2::Packet::tdfs::CopyToLocal>(packetInfo.payloadType)) {
                    receivedPacket = this->peerSessionController->popReceivedPacket(index).packet;
                    hasFloatingPacketResponse = true;
                  }
                }
                lastPeekedPacketIndex++;
              }
            }
            std::lock_guard<std::mutex> lock(timeOutMutex);
            if (timedOut) {
              break;
            }
          }

          if (timedOut) {
            logger->log(tablog::WARNING, "Node " + ip + " timed out");
            replicationIndex++;
            snippetIndex--;
            if (timeOutThread.joinable()) {
              timeOutThread.join();
            }
            continue;
          }
          {
            std::lock_guard<std::mutex> lock(timeOutMutex);
            timedOut = true;
          }
          if (timeOutThread.joinable()) {
            timeOutThread.join();
          }

          // INFO: Concat tables
          std::shared_ptr<arrow::Table> currentTable = std::get<ttp2::Packet::tdfs::CopyToLocal>(receivedPacket.payload).payload;
          if (resultTable != nullptr) {
            std::vector<std::shared_ptr<arrow::Table>> tables = {resultTable, currentTable};
            arrow::ConcatenateTablesOptions options = arrow::ConcatenateTablesOptions::Defaults();
            resultTable = arrow::ConcatenateTables(tables, options).ValueOrDie();
          } else {
            resultTable = currentTable;
          }
          replicationIndex = 0;
        } else {
          // INFO: Try next replication
          logger->log(tablog::WARNING, "Node " + ip + " was not reachable. Trying next replication.");
          replicationIndex++;
          snippetIndex--;
        }
      }
    }
    return {true, resultTable};
  }

  void FileDistributionManager::setNextNodeReplicationIndex(int &nodeReplicationDistributionIndex, const int computeNodeIpCount) {
    if (nodeReplicationDistributionIndex + 1 == computeNodeIpCount) {
      nodeReplicationDistributionIndex = 0;
    } else {
      nodeReplicationDistributionIndex++;
    }
  }

  std::tuple<bool, int> FileDistributionManager::waitForResponse(const std::string& ip, const int& port, const int& processId) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    bool hasFloatingPacketResponse = false;
    int matchingPacketIndex = -1;
    while (std::chrono::steady_clock::now() < deadline) {
      int receivedQueueSize = this->peerSessionController->receiveQueueSize();
      for (int index = 0; index < receivedQueueSize; index++) {
        ttp2::PeerSessionController::PacketInfo packetInfo = this->peerSessionController->peekReceivedQueue(index);
        if (packetInfo.ip == ip &&
            packetInfo.port - 1 == port &&
            packetInfo.processId == processId) {
          matchingPacketIndex = index;
          hasFloatingPacketResponse = true;
          break;
        }
      }

      if (hasFloatingPacketResponse) {
        break;
      }

      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    if (!hasFloatingPacketResponse) {
      logger->log(tablog::WARNING, "Node " + ip + " timed out");
      return {false, 0};
    }

    return {true, matchingPacketIndex};
  }
}
