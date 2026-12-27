#include "file_manager.h"

#include "config/config.h"

#include <filesystem>
#include <fstream>
#include <arrow/table.h>
#include <arrow/csv/writer.h>
#include <arrow/io/file.h>
#include <arrow/csv/options.h>
#include <arrow/io/api.h>
#include <arrow/api.h>
#include <arrow/csv/api.h>
#include <stdexcept>

#include <ttp2/tdfs_packet_types.h>

#include <tablog.h>
#include <tablog_registry.h>

namespace tdfs {
  FileManager::FileManager() {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");
    tdfs::Config& config = tdfs::Config::getInstance();
    
    this->rootFilePath = config.getDataDir();
    if (!std::filesystem::exists(this->rootFilePath)) {
      logger->log(tablog::ERROR, "Data directory does not exist. Please provide a correct path.");
      throw std::runtime_error("Data directory does not exist");
    }
  }

  void FileManager::storeFile(ttp2::Packet::tdfs::CopyFromLocal copyFromLocal) {
    logger->log(tablog::INFO, "File: " + copyFromLocal.fromFilePath +
                              " Start: " + std::to_string(copyFromLocal.start) +
                              " End: " + std::to_string(copyFromLocal.end));

    std::filesystem::path indirectDataDirPath(copyFromLocal.fromFilePath);
    if (indirectDataDirPath.is_absolute()) {
      indirectDataDirPath = indirectDataDirPath.relative_path();
    }
    std::filesystem::path snippetPath = (this->rootFilePath / indirectDataDirPath).lexically_normal();

    // INFO: Create file
    if (std::filesystem::exists(this->rootFilePath)) {
      if (!std::filesystem::exists(snippetPath.parent_path())) {
        std::error_code errorCode;
        bool created = std::filesystem::create_directories(snippetPath.parent_path(), errorCode);

        if (!created) {
          logger->log(tablog::ERROR, "Parent path could not be created");
          return;
        }
      }
      
      if (!std::filesystem::exists(snippetPath)) {
        std::ofstream outfile(snippetPath.c_str());
        if (outfile.is_open()) {
          outfile.close();
        } else {
          logger->log(tablog::ERROR, "File snippet could not be created!");
          return;
        }
      } else {
        logger->log(tablog::ERROR, "File already exists!?");
        return;
      }
    } else {
      logger->log(tablog::ERROR, "Provided Data dir does not exist");
      return;
    }

    // INFO: Store payload
    auto outfileResult = arrow::io::FileOutputStream::Open(snippetPath);
    if (!arrow::io::FileOutputStream::Open(snippetPath).ok()) {
      logger->log(tablog::ERROR, "Failed to open file!");
      return;
    }
    std::shared_ptr<arrow::io::FileOutputStream> outfile = *outfileResult;

    arrow::csv::WriteOptions writeOptions = arrow::csv::WriteOptions::Defaults();
    if (!arrow::csv::WriteCSV(*copyFromLocal.payload, writeOptions, outfile.get()).ok()) {
      logger->log(tablog::ERROR, "Failed to write Parquet table!");
      return;
    }

    if (!outfile->Close().ok()) {
      logger->log(tablog::ERROR, "Failed to close file!");
    }
  }

  bool FileManager::createDirectory(std::filesystem::path newDirPath) {
    if (newDirPath.is_absolute()) {
      newDirPath = newDirPath.relative_path();
    }
    std::filesystem::path dirPath = (this->rootFilePath / newDirPath).lexically_normal();

    if (std::filesystem::exists(this->rootFilePath)) {
      if (!std::filesystem::exists(dirPath)) {
        std::error_code errorCode;
        logger->log(tablog::DEBUG, "Create dir: " + dirPath.string());
        bool created = std::filesystem::create_directories(dirPath, errorCode);

        if (!created) {
          logger->log(tablog::ERROR, "Dir could not be created");
          return false;
        }
      }
    } else {
      logger->log(tablog::ERROR, "Root path does not exist");
      return false;
    }
    return true;
  }

  bool FileManager::rmFile(std::filesystem::path filePath) {
    if (filePath.is_absolute()) {
      filePath = filePath.relative_path();
    }
    filePath = (this->rootFilePath / filePath).lexically_normal();
    return std::filesystem::remove(filePath);
  }

  bool FileManager::rmDir(std::filesystem::path dirPath) {
    if (dirPath.is_absolute()) {
      dirPath = dirPath.relative_path();
    }
    dirPath = (this->rootFilePath / dirPath).lexically_normal();
    if (std::filesystem::remove_all(dirPath) > 0) {
      return true;
    }
    return false;
  }

  void FileManager::loadFile(ttp2::Packet::tdfs::CopyToLocal* copyToLocal) {
    arrow::io::IOContext ioContext = arrow::io::default_io_context();
    std::filesystem::path filePath = copyToLocal->fromFilePath;
    if (filePath.is_absolute()) {
      filePath = filePath.relative_path();
    }

    filePath = (this->rootFilePath / filePath).lexically_normal();
    arrow::Result<std::shared_ptr<arrow::io::ReadableFile>> maybeFile = arrow::io::ReadableFile::Open(filePath);
    if (!maybeFile.ok()) {
      throw std::runtime_error("invalid filepath!");
    }
    
    std::shared_ptr<arrow::io::InputStream> fileInput = *maybeFile;

    arrow::csv::ReadOptions readOptions = arrow::csv::ReadOptions::Defaults();
    arrow::csv::ParseOptions parseOptions = arrow::csv::ParseOptions::Defaults();
    arrow::csv::ConvertOptions convertOptions = arrow::csv::ConvertOptions::Defaults();

    arrow::Result<std::shared_ptr<arrow::csv::TableReader>> maybeReader = arrow::csv::TableReader::Make(ioContext,
                                                    fileInput,
                                                    readOptions,
                                                    parseOptions,
                                                    convertOptions);
    if (!maybeReader.ok()) {
     throw std::runtime_error("Error while instantiating TableReader!");
    }
    std::shared_ptr<arrow::csv::TableReader> reader = *maybeReader;

    arrow::Result<std::shared_ptr<arrow::Table>> maybeTable = reader->Read();
    if (!maybeTable.ok()) {
      throw std::runtime_error("Error while read table from CSV file!");
    }
    std::shared_ptr<arrow::Table> table = *maybeTable;
    copyToLocal->payload = table;
  }
}
