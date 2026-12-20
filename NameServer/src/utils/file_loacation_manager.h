#ifndef FILE_LOCATION_MANAGER
#define FILE_LOCATION_MANAGER

#include <memory>
#include <filesystem>
#include <pugixml.hpp>
#include <tuple>
#include <vector>
#include <map>

#include <tablog.h>

namespace tdfs {
  class FileLocationManager {
    public:
      struct Snippet {
        std::string fileName = "";
        unsigned int id = 0;
        unsigned int size;
        unsigned int start;
        unsigned int end;
      };

      struct Replication {
        std::string filePath;
        unsigned int snippetId;
        unsigned int replicationId;
        std::filesystem::path snippetStoragePath;
        std::string storageNodeIpv4;
      };

      FileLocationManager();

      bool createFile(const std::string fileName);
      bool createSnippet(Snippet snippet);
      bool createSnippet(const std::string fileName, const unsigned int size,
                         const unsigned int start, const unsigned int end);
      std::vector<Snippet> getSnippets(const std::filesystem::path filePath);
      bool createReplication(Replication replication);
      bool createReplication(const std::string fileName, const unsigned int id,
                             const std::filesystem::path snippetStoragePath,
                             const std::string storageNodeIpv4);
      std::vector<Replication> getReplications(const std::filesystem::path filePath, const unsigned int snippetId);
      std::vector<std::filesystem::path> getFileNames(const std::filesystem::path directory);
      std::tuple<bool, std::vector<std::string>> ls(std::filesystem::path path);
      bool mkdir(const std::filesystem::path dirPath);
      bool isExistingDir(const std::filesystem::path dirPath);

      std::tuple<bool, std::string> rmFile(const std::filesystem::path filePath);
      bool rmDir(const std::filesystem::path dirPath);
      std::tuple<bool, std::string, std::string> selectReplication(const std::filesystem::path filePath, int snippetIndex, int replicationIndex);

    private:
      std::shared_ptr<tablog::Tablog> logger;
      std::filesystem::path xmlFilePath;
      pugi::xml_document xmlFile;

      void initXmlFile(const std::filesystem::path fileInformationDir);
      bool storeXmlFile();
      std::tuple<bool, pugi::xml_node> traverseToDir(std::filesystem::path dirPath);
  };
}

#endif
