#include "file_helpers.h"

#include <arrow/csv/options.h>
#include <arrow/io/api.h>
#include <arrow/api.h>
#include <arrow/csv/api.h>
#include <filesystem>
#include <stdexcept>
#include <fstream>

namespace tdfs::cli {
  namespace helpers {
    std::shared_ptr<arrow::Table> openFile(const std::filesystem::path filePath) {    
      arrow::io::IOContext ioContext = arrow::io::default_io_context();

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
      return table;
    }

    bool storeFile(std::filesystem::path filePath, std::filesystem::path fallBackFileName, std::shared_ptr<arrow::Table> table) {
      if (!filePath.has_filename()) {
        filePath = (filePath / fallBackFileName).lexically_normal();
      }

      // INFO: Create file
      if (!std::filesystem::exists(filePath.parent_path())) {
        std::error_code errorCode;
        bool created = std::filesystem::create_directories(filePath.parent_path(), errorCode);

        if (!created) {
          throw std::runtime_error("Parent path could not be created");
        }
      }

      if (!std::filesystem::exists(filePath)) {
        std::ofstream outfile(filePath.c_str());
        if (outfile.is_open()) {
          outfile.close();
        } else {
          throw std::runtime_error("File snippet could not be created!");
        }
      } else {
        throw std::runtime_error("File already exists!?");
      }

      // INFO: Store payload
      auto outfileResult = arrow::io::FileOutputStream::Open(filePath);
      if (!arrow::io::FileOutputStream::Open(filePath).ok()) {
        throw std::runtime_error("Failed to open file!");
      }
      std::shared_ptr<arrow::io::FileOutputStream> outfile = *outfileResult;

      arrow::csv::WriteOptions writeOptions = arrow::csv::WriteOptions::Defaults();
      if (!arrow::csv::WriteCSV(*table, writeOptions, outfile.get()).ok()) {
        throw std::runtime_error("Failed to write Parquet table!");
      }

      if (!outfile->Close().ok()) {
        throw std::runtime_error("Failed to close file!");
      }
      return true;
    }
  }
}
