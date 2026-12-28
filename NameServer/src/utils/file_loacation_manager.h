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

    struct Meta {
      unsigned int mode;
      long long mtime;
      // FIXME: for FUSE we need a source of truth for the byte count of a file.
      unsigned long long size; // 0 for dirs; row count (Snippet::size), not bytes
    };

      static constexpr unsigned int DEFAULT_FILE_MODE = 0100644;
      static constexpr unsigned int DEFAULT_DIR_MODE = 040755;

      FileLocationManager();

      bool createFile(const std::string &fileName);
      bool createSnippet(const Snippet &snippet);
      bool createSnippet(const std::string &fileName, unsigned int size,
                         unsigned int start, unsigned int end);
      [[nodiscard]] std::vector<Snippet> getSnippets(const std::filesystem::path &filePath) const;
      bool removeSnippet(const std::filesystem::path &file, const unsigned int id);
      bool createReplication(const Replication &replication);
      bool createReplication(const std::string &fileName, unsigned int id,
                             const std::filesystem::path &snippetStoragePath,
                             const std::string &storageNodeIpv4);
      [[nodiscard]] std::vector<Replication> getReplications(const std::filesystem::path &filePath, unsigned int snippetId) const;
      bool removeReplication(const std::filesystem::path &filePath, const unsigned int snippetId, const unsigned int replicationId);
      [[nodiscard]] std::vector<std::filesystem::path> getFileNames(const std::filesystem::path &directory) const;
      [[nodiscard]] std::tuple<bool, std::vector<std::string>> ls(const std::filesystem::path& path) const;
      bool mkdir(const std::filesystem::path &dirPath);
      bool addNodeOwnerToDir(const std::filesystem::path &dirPath, const std::string nodeIp);
      bool removeNodeOwnerFromDir(const std::filesystem::path &dirPath, const std::string nodeIp);
      [[nodiscard]] std::vector<std::string> getNodeOwnersFromDir(const std::filesystem::path &dirPath);
      [[nodiscard]] bool isExistingDir(const std::filesystem::path &dirPath) const;

      [[nodiscard]] std::tuple<bool, std::string> rmFile(const std::filesystem::path &filePath);
      bool rmDir(const std::filesystem::path &dirPath);
      [[nodiscard]] std::tuple<bool, std::string, std::string> selectReplication(const std::filesystem::path &filePath, int snippetIndex, int replicationIndex) const;
      bool isMarkedAsDeleted(const std::filesystem::path &path) const;
      bool markAsDeleted(const std::filesystem::path &path);
      [[nodiscard]] Meta getMeta(const std::filesystem::path &path) const;

    private:
      std::shared_ptr<tablog::Tablog> logger;
      std::filesystem::path xmlFilePath;
      pugi::xml_document xmlFile;

      void initXmlFile(const std::filesystem::path& fileInformationDir);
      bool storeXmlFile() const;
      [[nodiscard]] std::tuple<bool, pugi::xml_node> traverseToDir(const std::filesystem::path& dirPath) const;

      bool isMarkedAsDeleted(const pugi::xml_node &node) const;
      bool markAsDeleted(const pugi::xml_node &node);

      static void touchMeta(pugi::xml_node &node);
  };
}

#endif
