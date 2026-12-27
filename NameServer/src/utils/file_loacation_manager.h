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
        std::string fileName;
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

      bool createFile(const std::string &fileName) const;
      bool createSnippet(const Snippet &snippet) const;
      bool createSnippet(const std::string &fileName, unsigned int size,
                         unsigned int start, unsigned int end) const;
      [[nodiscard]] std::vector<Snippet> getSnippets(const std::filesystem::path &filePath) const;
      bool createReplication(const Replication &replication) const;
      bool createReplication(const std::string &fileName, unsigned int id,
                             const std::filesystem::path &snippetStoragePath,
                             const std::string &storageNodeIpv4) const;
      [[nodiscard]] std::vector<Replication> getReplications(const std::filesystem::path &filePath, unsigned int snippetId) const;
      [[nodiscard]] std::vector<std::filesystem::path> getFileNames(const std::filesystem::path &directory) const;
      [[nodiscard]] std::tuple<bool, std::vector<std::string>> ls(const std::filesystem::path& path) const;
      bool mkdir(const std::filesystem::path &dirPath) const;
      bool isExistingDir(const std::filesystem::path &dirPath) const;

      [[nodiscard]] std::tuple<bool, std::string> rmFile(const std::filesystem::path &filePath) const;
      bool rmDir(const std::filesystem::path &dirPath) const;
      [[nodiscard]] std::tuple<bool, std::string, std::string> selectReplication(const std::filesystem::path &filePath, int snippetIndex, int replicationIndex) const;

    private:
      std::shared_ptr<tablog::Tablog> logger;
      std::filesystem::path xmlFilePath;
      pugi::xml_document xmlFile;

      void initXmlFile(const std::filesystem::path& fileInformationDir);
      bool storeXmlFile() const;
      [[nodiscard]] std::tuple<bool, pugi::xml_node> traverseToDir(const std::filesystem::path& dirPath) const;
  };
}

#endif
