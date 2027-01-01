#include "file_loacation_manager.h"

#include "config/config.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>

#include <string>
#include <tablog.h>
#include <tablog_registry.h>
#include <tuple>
#include <type_traits>

namespace tdfs {
  FileLocationManager::FileLocationManager() {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");

    this->logger->log(tablog::DEBUG, "Init file location manager");

    Config& config = Config::getInstance();
    const std::filesystem::path fileInformationDir = config.getFileInformationDir();
    initXmlFile(fileInformationDir);
  }

  void FileLocationManager::initXmlFile(const std::filesystem::path& fileInformationDir) {
    if (!fileInformationDir.filename().empty() && fileInformationDir.has_extension()) {
      throw std::invalid_argument("FileInformationDir expected path. A File was provided");
    }

    if (!std::filesystem::exists(fileInformationDir)) {
      this->logger->log(tablog::DEBUG, "Create file information parent dirs: " + fileInformationDir.string());
      std::filesystem::create_directories(fileInformationDir);
    }

    this->xmlFilePath = fileInformationDir / "file_information.xml";
    if (!std::filesystem::exists(this->xmlFilePath)) {
      this->logger->log(tablog::DEBUG, "Create information file: " + this->xmlFilePath.filename().string());
      std::ofstream InformationFile(this->xmlFilePath);
      InformationFile.close();
    }

    if (const pugi::xml_parse_result loadResult = this->xmlFile.load_file(this->xmlFilePath.c_str()); loadResult.status == pugi::status_no_document_element) {
      this->xmlFile.append_child("Files");
      if (!this->xmlFile.save_file(this->xmlFilePath.c_str())) {
        throw std::runtime_error("Failed to store Files in information file");
      }
    } else if (!loadResult) {
      throw std::invalid_argument("Error while loading file Information");
    }
  }

  bool FileLocationManager::storeXmlFile() const {
    return this->xmlFile.save_file(this->xmlFilePath.c_str());
  }

  void FileLocationManager::touchMeta(pugi::xml_node &node) {
    const long long now = std::chrono::duration_cast<std::chrono::seconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();

    if (pugi::xml_node meta = node.child("Meta"); !meta) {
      meta = node.append_child("Meta");
      meta.append_attribute("mode") = std::string(node.name()) != "File" ? DEFAULT_DIR_MODE : DEFAULT_FILE_MODE;
      meta.append_attribute("mtime") = now;
    } else meta.attribute("mtime").set_value(now);
  }

  // ReSharper disable once CppMemberFunctionMayBeConst
  bool FileLocationManager::createFile(const std::string &fileName) {
    if (!this->xmlFile.empty()) {
      const std::filesystem::path filePath(fileName);

      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return status;
      }

      const std::string realFileName = filePath.filename().string();

      pugi::xpath_variable_set fileNameVariableSet;
      fileNameVariableSet.set("name", realFileName.c_str());
      const pugi::xpath_node match = currentNode.select_node("File[@name=$name]", &fileNameVariableSet);

      // INFO: Only create File if it does not exist already
      if (!match) {
        pugi::xml_node newFile = currentNode.append_child("File");
        newFile.append_attribute("name") = realFileName;
        newFile.append_attribute("markedAsDeleted") = false;
        touchMeta(newFile);

        if (storeXmlFile()) {
          return true;
        }
      }
    }
    return false;
  }

  bool FileLocationManager::createSnippet(const Snippet &snippet) {
    return createSnippet(snippet.fileName, snippet.size, snippet.start, snippet.end);
  }

  // ReSharper disable once CppMemberFunctionMayBeConst
  bool FileLocationManager::createSnippet(const std::string &fileName, const unsigned int size,
                                          const unsigned int start, const unsigned int end) {
    if (!this->xmlFile.empty()) {
      const std::filesystem::path filePath(fileName);
      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return status;
      }

      pugi::xpath_variable_set fileNameVariableSet;
      fileNameVariableSet.set("name", filePath.filename().string().c_str());
      if (pugi::xpath_node fileNode = currentNode.select_node("File[@name=$name]", &fileNameVariableSet)) {
        pugi::xml_node file = fileNode.node();
        const pugi::xpath_node_set snippets = file.select_nodes("Snippet");
        int lastSnippetId = -1; // -1 to determin if snippet 0 already exists or not
        // INFO: Check if snippet with xStart and xEnd already exists
        for (pugi::xpath_node snippetPath : snippets) {
          pugi::xml_node snippet = snippetPath.node();

          if (pugi::xpath_node xStart = snippet.select_node("XStart")) {
            if (const unsigned int snippetXStart = xStart.node().text().as_int(); snippetXStart == start) {
              return false;
            } 
          }
          if (pugi::xpath_node xEnd = snippet.select_node("XEnd")) {
            if (const unsigned int snippetXEnd = xEnd.node().text().as_int(); snippetXEnd == end) {
              return false;
            } 
          }
          // INFO: Get id
          if (pugi::xml_attribute idAttribute = snippet.attribute("id")) {
            if (const int currentId = idAttribute.as_int(); currentId > lastSnippetId) {
              lastSnippetId = currentId;
            } 
          }
        }
        // INFO: Create snippet
        pugi::xml_node newSnippet = file.append_child("Snippet");
        newSnippet.append_attribute("id") = lastSnippetId+1;

        const pugi::xml_node xStartNode = newSnippet.append_child("XStart");
        xStartNode.text().set(start);
        const pugi::xml_node xEndNode = newSnippet.append_child("XEnd");
        xEndNode.text().set(end);
        const pugi::xml_node sizeNode = newSnippet.append_child("Size");
        sizeNode.text().set(size);

        touchMeta(file);

        if (storeXmlFile()) {
          return true;
        }
      }
    }
    return false;
  }

  bool FileLocationManager::removeSnippet(const std::filesystem::path &file, const unsigned int id) {
    if (!this->xmlFile.empty()) {
      // INFO: Traverse to file dir
      auto [status, currentNode] = traverseToDir(file.parent_path());
      if (!status) {
        return false;
      }

      // INFO: Extract snippet data from each snippet of file
      pugi::xpath_variable_set fileNameVariableSet;
      fileNameVariableSet.set("name", file.filename().string().c_str());
      const pugi::xpath_node selectedFilePath = currentNode.select_node("File[@name=$name]", &fileNameVariableSet);
      if (selectedFilePath) {
        pugi::xml_node file = selectedFilePath.node();

        pugi::xpath_variable_set SnippetVariableSet;
        SnippetVariableSet.set("id", std::to_string(id).c_str());
        const pugi::xpath_node selectedSnippetPath = file.select_node("Snippet[@id=$id]", &SnippetVariableSet);
        if (selectedSnippetPath) {
          const pugi::xml_node snippet = selectedSnippetPath.node();
          bool status = file.remove_child(snippet);
          storeXmlFile();
          return status;
        }
      }
    }
    return false;
  }

  std::vector<FileLocationManager::Snippet> FileLocationManager::getSnippets(const std::filesystem::path &filePath) const {
    std::vector<Snippet> snippetCollection;

    if (!this->xmlFile.empty()) {
      // INFO: Traverse to file dir
      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return snippetCollection;
      }

      // INFO: Extract snippet data from each snippet of file
      pugi::xpath_variable_set fileNameVariableSet;
      fileNameVariableSet.set("name", filePath.filename().string().c_str());
      const pugi::xpath_node selectedFilePath = currentNode.select_node("File[@name=$name]", &fileNameVariableSet);
      if (selectedFilePath) {
        const pugi::xml_node file = selectedFilePath.node();
        const pugi::xpath_node_set snippets = file.select_nodes("Snippet");
        for (pugi::xpath_node snippetPath : snippets) {
          pugi::xml_node snippetNode = snippetPath.node();
          Snippet snippet;
          if (pugi::xpath_node xSize = snippetNode.select_node("Size")) {
            snippet.size = xSize.node().text().as_int();
          }
          if (pugi::xpath_node xStart = snippetNode.select_node("XStart")) {
            snippet.start = xStart.node().text().as_int();
          }
          if (pugi::xpath_node xEnd = snippetNode.select_node("XEnd")) {
            snippet.end = xEnd.node().text().as_int();
          }
          if (pugi::xml_attribute idAttribute = snippetNode.attribute("id")) {
            snippet.id = idAttribute.as_int();
          }
          snippetCollection.emplace_back(snippet);
        }
      }
    }
    return snippetCollection;
  }

  // ReSharper disable once CppMemberFunctionMayBeConst
  bool FileLocationManager::createReplication(const Replication &replication) {
    return createReplication(replication.filePath, replication.snippetId,
                             replication.snippetStoragePath, replication.storageNodeIpv4);
  }

  // ReSharper disable once CppMemberFunctionMayBeConst
  bool FileLocationManager::createReplication(const std::string &fileName,
                                              const unsigned int id,
                                              const std::filesystem::path &snippetStoragePath,
                                              const std::string &storageNodeIpv4) {
    if (!this->xmlFile.empty()) {
      const std::filesystem::path filePath(fileName);
      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return status;
      }

      pugi::xpath_variable_set fileNameVariableSet;
      fileNameVariableSet.set("name", filePath.filename().string().c_str());
      if (pugi::xpath_node fileNode = currentNode.select_node("File[@name=$name]", &fileNameVariableSet)) {
        const pugi::xml_node file = fileNode.node();

        pugi::xpath_variable_set SnippetVariableSet;
        SnippetVariableSet.set("id", std::to_string(id).c_str());
        if (file.select_node("Snippet[@id=$id]", &SnippetVariableSet)) {
          pugi::xml_node snippet = file.select_node("Snippet[@id=$id]", &SnippetVariableSet).node();

          // INFO: Get last replication id
          int lastReplicationId = -1;
          for (pugi::xpath_node replicationPath : snippet) {
            pugi::xml_node replication = replicationPath.node();
            if (std::string nodeName = replication.name(); nodeName == "Replication") {
              if (pugi::xml_attribute idAttribute = replication.attribute("id")) {
                if (const int currentId = idAttribute.as_int(); currentId > lastReplicationId) {
                  lastReplicationId = currentId;
                } 
              }
            }
          }

          pugi::xml_node newReplication = snippet.append_child("Replication");
          newReplication.append_attribute("id") = lastReplicationId+1;

          pugi::xml_node newStorageNode = newReplication.append_child("StorageNode");
          const pugi::xml_node storageNodeIp = newStorageNode.append_child("Ip");
          storageNodeIp.text().set(storageNodeIpv4);

          const pugi::xml_node pathNode = newReplication.append_child("StoragePath");
          pathNode.text().set(snippetStoragePath.string());

          if (storeXmlFile()) {
            return true;
          }
        }
      }
    }
    return false;
  }

  std::vector<FileLocationManager::Replication> FileLocationManager::getReplications(const std::filesystem::path &filePath, const unsigned int snippetId) const {
    std::vector<Replication> replicationCollection;
    if (!this->xmlFile.empty()) {
      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return replicationCollection;
      }

      pugi::xpath_variable_set fileNameVariableSet;
      fileNameVariableSet.set("name", filePath.filename().string().c_str());
      if (pugi::xpath_node fileNode = currentNode.select_node("File[@name=$name]", &fileNameVariableSet)) {
        pugi::xml_node file = fileNode.node();

        pugi::xpath_variable_set SnippetVariableSet;
        SnippetVariableSet.set("id", std::to_string(snippetId).c_str());
        if (pugi::xpath_node selectedSnippetPath = file.select_node("Snippet[@id=$id]", &SnippetVariableSet)) {
          pugi::xml_node snippet = selectedSnippetPath.node();

          for (pugi::xpath_node_set replications = snippet.select_nodes("Replication"); pugi::xpath_node replicationPath : replications) {
            pugi::xml_node replicationNode = replicationPath.node();
            if (std::string nodeName = replicationNode.name(); nodeName == "Replication") {
              Replication replication;

              if (pugi::xpath_node storagePathNode = replicationNode.select_node("StoragePath")) {
                replication.filePath = storagePathNode.node().text().as_string();
                replication.snippetStoragePath = storagePathNode.node().text().as_string();
              }

              if (pugi::xpath_node storageNodeXmlNode = replicationNode.select_node("StorageNode")) {
                pugi::xpath_node nodeIpXmlNode = storageNodeXmlNode.node().select_node("Ip");
                replication.storageNodeIpv4 = nodeIpXmlNode.node().text().as_string();
              }

              if (pugi::xml_attribute idAttribute = replicationNode.attribute("id")) {
                replication.replicationId = idAttribute.as_int();
              }
          
              replicationCollection.emplace_back(replication);
            }
          }
        }
      }
    }
    return replicationCollection;
  }

  bool FileLocationManager::removeReplication(const std::filesystem::path &filePath, const unsigned int snippetId, const unsigned int replicationId) {
    std::vector<Replication> replicationCollection;
    if (!this->xmlFile.empty()) {
      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return false;
      }

      pugi::xpath_variable_set fileNameVariableSet;
      fileNameVariableSet.set("name", filePath.filename().string().c_str());
      if (pugi::xpath_node fileNode = currentNode.select_node("File[@name=$name]", &fileNameVariableSet)) {
        pugi::xml_node file = fileNode.node();

        pugi::xpath_variable_set SnippetVariableSet;
        SnippetVariableSet.set("id", std::to_string(snippetId).c_str());
        if (pugi::xpath_node selectedSnippetPath = file.select_node("Snippet[@id=$id]", &SnippetVariableSet)) {
          pugi::xml_node snippet = selectedSnippetPath.node();

          pugi::xpath_variable_set ReplicationVariableSet;
          ReplicationVariableSet.set("id", std::to_string(replicationId).c_str());
          if (pugi::xpath_node selectedReplicationPath = snippet.select_node("Replication[@id=$id]", &ReplicationVariableSet)) {
            bool status = snippet.remove_child(selectedReplicationPath.node());
            storeXmlFile();
            return status;
          }
        }
      }
    }
    return false;
  }

  std::vector<std::filesystem::path> FileLocationManager::getFileNames(const std::filesystem::path &directory) const {
    std::vector<std::filesystem::path> fileNames;

    if (!this->xmlFile.empty()) {
      auto [status, currentNode] = traverseToDir(directory);
      if (!status) {
        return {};
      }
      for (pugi::xpath_node filePath : currentNode) {
        pugi::xml_node file = filePath.node();
        if (std::string fileXmlName = file.name(); fileXmlName == "File") {
          if (pugi::xml_attribute nameAttribute = file.attribute("name")) {
            fileNames.emplace_back(nameAttribute.as_string());
          }
        }
      }
    }
    return fileNames;
  }

  std::tuple<bool, std::vector<std::string>> FileLocationManager::ls(const std::filesystem::path& path) const {
    std::vector<std::string> fileNames;

    if (!this->xmlFile.empty()) {
      // INFO: cd to directory
      auto [status, currentNode] = traverseToDir(path);
      if (!status) {
        return {false, {}};
      }
      
      // INFO: Get contents
      for (pugi::xpath_node filePath : currentNode) {
        pugi::xml_node file = filePath.node();
        if (isMarkedAsDeleted(file)) {
          continue;
        }

        if (std::string fileXmlName = file.name(); fileXmlName == "File") {
          if (pugi::xml_attribute nameAttribute = file.attribute("name")) {
            if (std::filesystem::path fileName(nameAttribute.as_string()); fileName.parent_path().empty() || fileName.parent_path() == "/") {
              fileNames.emplace_back(fileName.filename());
            } 
            else {
              fileNames.emplace_back(fileName.parent_path());
            }
          }
        } else if (fileXmlName == "Dir") {
          if (pugi::xml_attribute nameAttribute = file.attribute("name")) {
            std::string dirName = nameAttribute.as_string();
            std::string realDirName = dirName + "/";
            fileNames.emplace_back(std::filesystem::path(realDirName));
          }
        }
      }
    }
    return {true, fileNames};
  }

  // ReSharper disable once CppMemberFunctionMayBeConst
  bool FileLocationManager::mkdir(const std::filesystem::path &dirPath) {
    if (!this->xmlFile.empty()) {
      pugi::xml_node currentNode = this->xmlFile.child("Files");

      auto dirIterator = dirPath.begin();
      for (++dirIterator; dirIterator != dirPath.end(); ++dirIterator) {
        bool found = false;
        for (pugi::xpath_node xmlDirPath : currentNode) {
          pugi::xml_node xmlDirNode = xmlDirPath.node();
          if (std::string xmlDirName = xmlDirNode.name(); xmlDirName == "Dir") {
            if (pugi::xml_attribute nameAttribute = xmlDirNode.attribute("name")) {
              if (const std::string currentName = nameAttribute.as_string(); currentName == dirIterator->string()) {
                currentNode = xmlDirNode;
                found = true;

                // INFO: Check if end is reached
                if (std::next(dirIterator) == dirPath.end()) {
                  return false; 
                }
              }  
            }
          }
        }

        if (!found) {
          pugi::xml_node newDir = currentNode.append_child("Dir");
          newDir.append_attribute("name") = dirIterator->string();
          newDir.append_attribute("markedAsDeleted") = false;
          touchMeta(newDir);
          newDir.append_child("Owners");
          currentNode = newDir;
        }
      }

      if (storeXmlFile()) {
        return true;
      }
    }
    return false;
  }

  bool FileLocationManager::addNodeOwnerToDir(const std::filesystem::path &dirPath, const std::string nodeIp) {
    if (!this->xmlFile.empty()) {
      auto [status, currentNode] = traverseToDir(dirPath);
      if (!status) {
        return false;
      }
      pugi::xml_node ownerNode = currentNode.child("Owners");
      pugi::xml_node newOwnerNode = ownerNode.append_child("Node");
      newOwnerNode.append_attribute("ip") = nodeIp;
      if (storeXmlFile()) {
        return true;
      }
    }
    return false;
  }

  bool FileLocationManager::removeNodeOwnerFromDir(const std::filesystem::path &dirPath, const std::string nodeIp) {
    if (!this->xmlFile.empty()) {
      auto [status, currentNode] = traverseToDir(dirPath);
      if (!status) {
        return false;
      }
      pugi::xml_node owners = currentNode.child("Owners");
      const pugi::xpath_node_set nodes = owners.select_nodes("Node");
      for (pugi::xpath_node nodePath : nodes) {
        pugi::xml_node node = nodePath.node();
        if (pugi::xml_attribute ipAttribute = node.attribute("ip")) {
          if (const std::string currentIp = ipAttribute.as_string(); !currentIp.compare(nodeIp)) {
            owners.remove_child(node);
            return storeXmlFile();
          }
        }
      }
    }
    return false;
  }

  std::vector<std::string> FileLocationManager::getNodeOwnersFromDir(const std::filesystem::path &dirPath) {
    if (!this->xmlFile.empty()) {
      auto [status, currentNode] = traverseToDir(dirPath);
      if (!status) {
        return {};
      }
      std::vector<std::string> resultNodeIps = {};
      pugi::xml_node owners = currentNode.child("Owners");
      const pugi::xpath_node_set nodes = owners.select_nodes("Node");
      for (pugi::xpath_node nodePath : nodes) {
        pugi::xml_node node = nodePath.node();
        if (pugi::xml_attribute ipAttribute = node.attribute("ip")) {
          resultNodeIps.emplace_back(ipAttribute.as_string());
        }
      }
      return resultNodeIps;
    }
    return {};
  }

  bool FileLocationManager::isExistingDir(const std::filesystem::path &dirPath) const {
    const auto [status, node] = traverseToDir(dirPath);
    if (isMarkedAsDeleted(dirPath)) {
      return false;
    }
    return status;
  }

  std::tuple<bool, pugi::xml_node> FileLocationManager::traverseToDir(const std::filesystem::path& dirPath) const {
    pugi::xml_node currentNode = this->xmlFile.child("Files");
    auto dirIterator = dirPath.begin();
    for (++dirIterator; dirIterator != dirPath.end(); ++dirIterator) {
      bool found = false;
      for (pugi::xpath_node xmlDirPath : currentNode) {
        pugi::xml_node xmlDirNode = xmlDirPath.node();
        if (std::string xmlDirName = xmlDirNode.name(); xmlDirName == "Dir") {
          if (pugi::xml_attribute nameAttribute = xmlDirNode.attribute("name")) {
            if (const std::string currentName = nameAttribute.as_string(); currentName == dirIterator->string()) {
              currentNode = xmlDirNode;
              found = true;
            }
          }
        }
      }
      if (!found) {
        return {false, currentNode};
      }
    }
    return {true, currentNode};
  }

  // ReSharper disable once CppMemberFunctionMayBeConst
  std::tuple<bool, std::string> FileLocationManager::rmFile(const std::filesystem::path &filePath) {
    auto [status, parentDirNode] = traverseToDir(filePath.parent_path());

    if (!status) {
      return {false, "Dir does not exist"};
    }

    pugi::xpath_variable_set fileNameVariableSet;
    fileNameVariableSet.set("name", filePath.filename().string().c_str());
    pugi::xpath_node selectedFileNode = parentDirNode.select_node("File[@name=$name]", &fileNameVariableSet);

    if (!selectedFileNode) {
      return {false, "File does not exist"};
    }
    parentDirNode.remove_child(selectedFileNode.node());
    return {storeXmlFile(), ""};
  }

  // ReSharper disable once CppMemberFunctionMayBeConst
  bool FileLocationManager::rmDir(const std::filesystem::path &dirPath) {
    auto [status, dirNode] = traverseToDir(dirPath);

    if (!status) {
      return false;
    }

    dirNode.parent().remove_child(dirNode);
    return storeXmlFile();
  }

  std::tuple<bool, std::string, std::string> FileLocationManager::selectReplication(const std::filesystem::path &filePath, int snippetIndex, int replicationIndex) const {
    if (auto [status, dirNode] = traverseToDir(filePath.parent_path()); !status) {
      return {false, "", ""};
    }

    const std::vector<Snippet> snippets = getSnippets(filePath);
    std::string ip, path;
    for (const auto &snippet : snippets) {
      if (snippet.id == snippetIndex) {
        for (std::vector<Replication> replications = getReplications(filePath, snippetIndex); const auto &replication : replications) {
          if (replication.replicationId == replicationIndex) {
            ip = replication.storageNodeIpv4;
            path = replication.snippetStoragePath;
            break;
          }
        }
      }
    }

    if (ip.empty() && path.empty()) {
      return {false, "", ""};
    }
    return {true, ip, path};
  }

  bool FileLocationManager::isMarkedAsDeleted(const std::filesystem::path &path) const {
    pugi::xml_node currentNode;
    bool status;
    if (path.has_extension()) {
      std::tie(status, currentNode) = traverseToDir(path.parent_path());
    } else {
      std::tie(status, currentNode) = traverseToDir(path);

      pugi::xpath_variable_set fileNameVariableSet;
      fileNameVariableSet.set("name", path.filename().string().c_str());
      currentNode = currentNode.select_node("File[@name=$name]", &fileNameVariableSet).node();

      bool fileExists = currentNode;
      if (!fileExists) {
        return false;
      }
    }

    if (!status) {
      return false;
    }
    return isMarkedAsDeleted(currentNode);
  }

  bool FileLocationManager::isMarkedAsDeleted(const pugi::xml_node &node) const {
    if (pugi::xml_attribute markedAsDeletedAttribute = node.attribute("markedAsDeleted")) {
      return markedAsDeletedAttribute.as_bool();
    } else {
      return false;
    }
    return false;
  }

  bool FileLocationManager::markAsDeleted(const std::filesystem::path &path) {
    pugi::xml_node currentNode;
    bool status;
    if (path.has_extension()) {
      std::tie(status, currentNode) = traverseToDir(path.parent_path());
    } else {
      std::tie(status, currentNode) = traverseToDir(path);
    }

    if (!status || !currentNode) {
      return false;
    }

    if (path.has_extension()) {
      pugi::xpath_variable_set fileNameVariableSet;
      fileNameVariableSet.set("name", path.filename().string().c_str());
      currentNode = currentNode.select_node("File[@name=$name]", &fileNameVariableSet).node();
      if (!currentNode) {
        return false;
      }
    }
    return markAsDeleted(currentNode);
  }

  bool FileLocationManager::markAsDeleted(const pugi::xml_node &node) {
    node.attribute("markedAsDeleted").set_value(true);
    return storeXmlFile();
  }

  FileLocationManager::Meta FileLocationManager::getMeta(const std::filesystem::path &path) const {
    Meta meta{};
    if (this->xmlFile.empty()) return meta;

    pugi::xml_node node;
    bool isFile = false;

    // see special logic for root https://en.cppreference.com/cpp/filesystem/path/parent_path
    if (path.parent_path() == path) {
      node = this->xmlFile.child("Files");
    } else {
      auto [status, currentNode] = traverseToDir(path.parent_path());
      if (!status) return meta;

      pugi::xpath_variable_set nameVariableSet;
      nameVariableSet.set("name", path.filename().string().c_str());
      node = currentNode.select_node("File[@name=$name]", &nameVariableSet).node();
      isFile = node;
      if (!isFile) node = currentNode.select_node("Dir[@name=$name]", &nameVariableSet).node();
    }

    if (!node) return meta;

    pugi::xml_node metaNode = node.child("Meta");
    if (!metaNode) {
      touchMeta(node);
      if (!storeXmlFile()) this->logger->log(tablog::ERROR, "Failed to persist backfilled Meta for: " + path.string());
      metaNode = node.child("Meta");
    }

    meta.mode = metaNode.attribute("mode").as_uint();
    meta.mtime = metaNode.attribute("mtime").as_llong();

    if (isFile) for (const Snippet &snippet : getSnippets(path)) {
        meta.size += snippet.size;
    }

    return meta;
  }
}
