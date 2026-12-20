#include "file_loacation_manager.h"

#include "config/config.h"

#include <filesystem>
#include <fstream>
#include <ostream>
#include <stdexcept>

#include <string>
#include <tablog.h>
#include <tablog_registry.h>
#include <tuple>

namespace tdfs {
  FileLocationManager::FileLocationManager() {
    tablog::TablogRegistry* registry = &tablog::TablogRegistry::getInstance();
    this->logger = registry->get("TDFS");

    this->logger->log(tablog::DEBUG, "Init file location manager");

    tdfs::Config& config = tdfs::Config::getInstance();
    const std::filesystem::path fileInformationDir = config.getFileInformationDir();
    initXmlFile(fileInformationDir);
  }

  void FileLocationManager::initXmlFile(const std::filesystem::path fileInformationDir) {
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

    pugi::xml_parse_result loadResult = this->xmlFile.load_file(this->xmlFilePath.c_str());
    if (loadResult.status == pugi::status_no_document_element) {
      pugi::xml_node filesRoot = this->xmlFile.append_child("Files");
      if (!this->xmlFile.save_file(this->xmlFilePath.c_str())) {
        throw std::runtime_error("Failed to store Files in information file");
      }
    } else if (!loadResult) {
      throw std::invalid_argument("Error while loading file Information");
    }
  }

  bool FileLocationManager::storeXmlFile() {
    return this->xmlFile.save_file(this->xmlFilePath.c_str());
  }

  bool FileLocationManager::createFile(const std::string fileName) {
    if (!this->xmlFile.empty()) {
      std::filesystem::path filePath(fileName);

      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return status;
      }
      
      std::string realFileName = filePath.filename().string();
      const std::string fileXmlPath = "File[@name='" + realFileName + "']";
      pugi::xpath_node match = currentNode.select_node(fileXmlPath.c_str());

      // INFO: Only create File if it does not exist already
      if (!match) {
        pugi::xml_node newFile = currentNode.append_child("File");
        newFile.append_attribute("name") = realFileName;

        if (storeXmlFile()) {
          return true;
        }
      }
    }
    return false;
  }

  bool FileLocationManager::createSnippet(Snippet snippet) {
    return createSnippet(snippet.fileName, snippet.size, snippet.start, snippet.end);
  }

  bool FileLocationManager::createSnippet(const std::string fileName, const unsigned int size,
                                          const unsigned int start, const unsigned int end) {
    if (!this->xmlFile.empty()) {
      std::filesystem::path filePath(fileName);
      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return status;
      }

      const std::string fileXmlPath = "File[@name='" + filePath.filename().string() + "']";
      pugi::xpath_node selectedFilePath = currentNode.select_node(fileXmlPath.c_str());

      if (selectedFilePath) {
        pugi::xml_node file = currentNode.select_node(fileXmlPath.c_str()).node();
        pugi::xpath_node_set snippets = file.select_nodes("Snippet");
        int lastSnippetId = -1; // -1 to determin if snippet 0 already exists or not
        // INFO: Check if snippet with xStart and xEnd already exists
        for (pugi::xpath_node snippetPath : snippets) {
          pugi::xml_node snippet = snippetPath.node();

          pugi::xpath_node xStart = snippet.select_node("XStart");
          if (xStart) {
            const unsigned int snippetXStart = xStart.node().text().as_int();
            if (snippetXStart == start) {
              return false;
            } 
          }
          pugi::xpath_node xEnd = snippet.select_node("XEnd");
          if (xEnd) {
            const unsigned int snippetXEnd = xEnd.node().text().as_int();
            if (snippetXEnd == end) {
              return false;
            } 
          }
          // INFO: Get id
          pugi::xml_attribute idAttribute = snippet.attribute("id");
          if (idAttribute) {
            const int currentId = idAttribute.as_int();
            if (currentId > lastSnippetId) {
              lastSnippetId = currentId;
            } 
          }
        }
        // INFO: Create snippet
        pugi::xml_node newSnippet = file.append_child("Snippet");
        newSnippet.append_attribute("id") = lastSnippetId+1;

        pugi::xml_node xStartNode = newSnippet.append_child("XStart");
        xStartNode.text().set(start);
        pugi::xml_node xEndNode = newSnippet.append_child("XEnd");
        xEndNode.text().set(end);
        pugi::xml_node sizeNode = newSnippet.append_child("Size");
        sizeNode.text().set(size);

        if (storeXmlFile()) {
          return true;
        }
      }
    }
    return false;
  }

  std::vector<FileLocationManager::Snippet> FileLocationManager::getSnippets(const std::filesystem::path filePath) {
    std::vector<Snippet> snippetCollection;

    if (!this->xmlFile.empty()) {
      // INFO: Traverse to file dir
      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return snippetCollection;
      }

      // INFO: Extract snippet data from each snippet of file
      const std::string fileXmlPath = "File[@name='" + filePath.filename().string() + "']";
      pugi::xpath_node selectedFilePath = currentNode.select_node(fileXmlPath.c_str());

      if (selectedFilePath) {
        pugi::xml_node file = currentNode.select_node(fileXmlPath.c_str()).node();
        pugi::xpath_node_set snippets = file.select_nodes("Snippet");
        for (pugi::xpath_node snippetPath : snippets) {
          pugi::xml_node snippetNode = snippetPath.node();
          Snippet snippet;
          pugi::xpath_node xSize = snippetNode.select_node("Size");
          if (xSize) {
            snippet.size = xSize.node().text().as_int();
          }
          pugi::xpath_node xStart = snippetNode.select_node("XStart");
          if (xStart) {
            snippet.start = xStart.node().text().as_int();
          }
          pugi::xpath_node xEnd = snippetNode.select_node("XEnd");
          if (xEnd) {
            snippet.end = xEnd.node().text().as_int();
          }
          pugi::xml_attribute idAttribute = snippetNode.attribute("id");
          if (idAttribute) {
            snippet.id = idAttribute.as_int();
          }
          snippetCollection.emplace_back(snippet);
        }
      }
    }
    return snippetCollection;
  }

  bool FileLocationManager::createReplication(Replication replication) {
    return createReplication(replication.filePath, replication.snippetId,
                             replication.snippetStoragePath, replication.storageNodeIpv4);
  }

  bool FileLocationManager::createReplication(const std::string fileName,
                                              const unsigned int id,
                                              const std::filesystem::path snippetStoragePath,
                                              const std::string storageNodeIpv4) {
    if (!this->xmlFile.empty()) {
      std::filesystem::path filePath(fileName);
      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return status;
      }

      const std::string fileXmlPath = "File[@name='" + filePath.filename().string() + "']";
      pugi::xpath_node selectedFilePath = currentNode.select_node(fileXmlPath.c_str());

      if (selectedFilePath) {
        pugi::xml_node file = currentNode.select_node(fileXmlPath.c_str()).node();
        const std::string snippetXmlPath = "Snippet[@id='" + std::to_string(id) + "']";
        pugi::xpath_node selectedSnippetPath = file.select_node(snippetXmlPath.c_str());

        if (selectedSnippetPath) {
          pugi::xml_node snippet = file.select_node(snippetXmlPath.c_str()).node();

          // INFO: Get last replication id
          int lastReplicationId = -1;
          for (pugi::xpath_node replicationPath : snippet) {
            pugi::xml_node replication = replicationPath.node();
            std::string nodeName = replication.name();
            if (!nodeName.compare("Replication")) {
              pugi::xml_attribute idAttribute = replication.attribute("id");
              if (idAttribute) {
                const int currentId = idAttribute.as_int();
                if (currentId > lastReplicationId) {
                  lastReplicationId = currentId;
                } 
              }
            }
          }

          pugi::xml_node newReplication = snippet.append_child("Replication");
          newReplication.append_attribute("id") = lastReplicationId+1;

          pugi::xml_node newStorageNode = newReplication.append_child("StorageNode");
          pugi::xml_node storageNodeIp = newStorageNode.append_child("Ip");
          storageNodeIp.text().set(storageNodeIpv4);

          pugi::xml_node pathNode = newReplication.append_child("StoragePath");
          pathNode.text().set(snippetStoragePath.string());

          if (storeXmlFile()) {
            return true;
          }
        }
      }
    }
    return false;
  }

  std::vector<FileLocationManager::Replication> FileLocationManager::getReplications(const std::filesystem::path filePath, const unsigned int snippetId) {
    std::vector<Replication> replicationCollection;
    if (!this->xmlFile.empty()) {
      auto [status, currentNode] = traverseToDir(filePath.parent_path());
      if (!status) {
        return replicationCollection;
      }

      const std::string fileXmlPath = "File[@name='" + filePath.filename().string() + "']";
      pugi::xpath_node selectedFilePath = currentNode.select_node(fileXmlPath.c_str());

      if (selectedFilePath) {
        pugi::xml_node file = currentNode.select_node(fileXmlPath.c_str()).node();
        const std::string snippetXmlPath = "Snippet[@id='" + std::to_string(snippetId) + "']";
        pugi::xpath_node selectedSnippetPath = file.select_node(snippetXmlPath.c_str());

        if (selectedSnippetPath) {
          pugi::xml_node snippet = selectedSnippetPath.node();
          pugi::xpath_node_set replications = snippet.select_nodes("Replication");

          for (pugi::xpath_node replicationPath : replications) {
            pugi::xml_node replicationNode = replicationPath.node();
            std::string nodeName = replicationNode.name();
            if (!nodeName.compare("Replication")) {
              Replication replication;

              pugi::xpath_node storagePathNode = replicationNode.select_node("StoragePath");
              if (storagePathNode) {
                replication.filePath = storagePathNode.node().text().as_string();
                replication.snippetStoragePath = storagePathNode.node().text().as_string();
              }

              pugi::xpath_node storageNodeXmlNode = replicationNode.select_node("StorageNode");
              if (storageNodeXmlNode) {
                pugi::xpath_node nodeIpXmlNode = storageNodeXmlNode.node().select_node("Ip");
                replication.storageNodeIpv4 = nodeIpXmlNode.node().text().as_string();
              }

              pugi::xml_attribute idAttribute = replicationNode.attribute("id");
              if (idAttribute) {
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

  std::vector<std::filesystem::path> FileLocationManager::getFileNames(const std::filesystem::path directory) {
    std::vector<std::filesystem::path> fileNames;

    if (!this->xmlFile.empty()) {
      auto [status, currentNode] = traverseToDir(directory);
      if (!status) {
        return {};
      }
      for (pugi::xpath_node filePath : currentNode) {
        pugi::xml_node file = filePath.node();
        std::string fileXmlName = file.name();
        if (!fileXmlName.compare("File")) {
          pugi::xml_attribute nameAttribute = file.attribute("name");
          if (nameAttribute) {
            fileNames.emplace_back(nameAttribute.as_string());
          }
        }
      }
    }
    return fileNames;
  }

  std::tuple<bool, std::vector<std::string>> FileLocationManager::ls(std::filesystem::path path) {
    std::vector<std::string> fileNames;

    if (!this->xmlFile.empty()) {
      pugi::xml_node currentNode = this->xmlFile.child("Files");
      // INFO: cd directory
      auto dirIterator = path.begin();
      for (++dirIterator; dirIterator != path.end(); ++dirIterator) {
        bool found = false;
        for (pugi::xpath_node xmlDirPath : currentNode) {
          pugi::xml_node xmlDirNode = xmlDirPath.node();
          std::string xmlDirName = xmlDirNode.name();
          if (!xmlDirName.compare("Dir")) {
            pugi::xml_attribute nameAttribute = xmlDirNode.attribute("name");
            if (nameAttribute) {
              const std::string currentName = nameAttribute.as_string();
              if (currentName == dirIterator->string()) {
                currentNode = xmlDirNode;
                found = true;

              }
            }
          }
        }

        if (!found) {
          return {false, {}};
        }
      }
      
      // INFO: Get contents
      for (pugi::xpath_node filePath : currentNode) {
        pugi::xml_node file = filePath.node();
        std::string fileXmlName = file.name();
        if (!fileXmlName.compare("File")) {
          pugi::xml_attribute nameAttribute = file.attribute("name");
          if (nameAttribute) {
            std::filesystem::path fileName(nameAttribute.as_string());

            if (fileName.parent_path().empty() || fileName.parent_path() == "/") {
              fileNames.emplace_back(fileName.filename());
            } 
            else {
              fileNames.emplace_back(fileName.parent_path());
            }
          }
        } else if (!fileXmlName.compare("Dir")) {
          pugi::xml_attribute nameAttribute = file.attribute("name");
          if (nameAttribute) {
            std::string dirName = nameAttribute.as_string();
            std::string realDirName = dirName + "/";
            fileNames.emplace_back(std::filesystem::path(realDirName));
          }
        }
      }
    }
    return {true, fileNames};
  }

  bool FileLocationManager::mkdir(const std::filesystem::path dirPath) {
    if (!this->xmlFile.empty()) {
      pugi::xml_node currentNode = this->xmlFile.child("Files");

      auto dirIterator = dirPath.begin();
      for (++dirIterator; dirIterator != dirPath.end(); ++dirIterator) {
        bool found = false;
        for (pugi::xpath_node xmlDirPath : currentNode) {
          pugi::xml_node xmlDirNode = xmlDirPath.node();
          std::string xmlDirName = xmlDirNode.name();
          if (!xmlDirName.compare("Dir")) {
            pugi::xml_attribute nameAttribute = xmlDirNode.attribute("name");
            if (nameAttribute) {
              const std::string currentName = nameAttribute.as_string();
              if (currentName == dirIterator->string()) {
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
          currentNode = newDir;
        }
      }

      if (storeXmlFile()) {
        return true;
      }
    }
    return false;
  }

  bool FileLocationManager::isExistingDir(const std::filesystem::path dirPath) {
    if (!this->xmlFile.empty()) {
      pugi::xml_node currentNode = this->xmlFile.child("Files");
      
      auto dirIterator = dirPath.begin();
      for (++dirIterator; dirIterator != dirPath.end(); ++dirIterator) {
        bool found = false;
        for (pugi::xpath_node xmlDirPath : currentNode) {
          pugi::xml_node xmlDirNode = xmlDirPath.node();
          std::string xmlDirName = xmlDirNode.name();
          if (!xmlDirName.compare("Dir")) {
            pugi::xml_attribute nameAttribute = xmlDirNode.attribute("name");
            if (nameAttribute) {
              const std::string currentName = nameAttribute.as_string();
              if (currentName == dirIterator->string()) {
                currentNode = xmlDirNode;
                found = true;

              }
            }
          }
        }

        if (!found) {
          return false;
        }
      }
    }
    return true;
  }

  std::tuple<bool, pugi::xml_node> FileLocationManager::traverseToDir(std::filesystem::path dirPath) {
    pugi::xml_node currentNode = this->xmlFile.child("Files");
    auto dirIterator = dirPath.begin();
    for (++dirIterator; dirIterator != dirPath.end(); ++dirIterator) {
      bool found = false;
      for (pugi::xpath_node xmlDirPath : currentNode) {
        pugi::xml_node xmlDirNode = xmlDirPath.node();
        std::string xmlDirName = xmlDirNode.name();
        if (!xmlDirName.compare("Dir")) {
          pugi::xml_attribute nameAttribute = xmlDirNode.attribute("name");
          if (nameAttribute) {
            const std::string currentName = nameAttribute.as_string();
            if (currentName == dirIterator->string()) {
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

  std::tuple<bool, std::string> FileLocationManager::rmFile(const std::filesystem::path filePath) {
    auto [status, parentDirNode] = traverseToDir(filePath.parent_path());

    if (!status) {
      return {false, "Dir does not exist"};
    }

    const std::string fileXmlPath = "File[@name='" + filePath.filename().string() + "']";
    pugi::xpath_node selectedFileNode = parentDirNode.select_node(fileXmlPath.c_str());

    if (!selectedFileNode) {
      return {false, "File does not exist"};
    }
    parentDirNode.remove_child(selectedFileNode.node());
    return {storeXmlFile(), ""};
  }

  bool FileLocationManager::rmDir(const std::filesystem::path dirPath) {
    auto [status, dirNode] = traverseToDir(dirPath);

    if (!status) {
      return false;
    }

    dirNode.parent().remove_child(dirNode);
    return storeXmlFile();
  }

  std::tuple<bool, std::string, std::string> FileLocationManager::selectReplication(const std::filesystem::path filePath, int snippetIndex, int replicationIndex) {
    auto [status, dirNode] = traverseToDir(filePath.parent_path());

    if (!status) {
      return {false, "", ""};
    }

    std::vector<Snippet> snippets = getSnippets(filePath);
    std::string ip = "";
    std::string path = "";
    for (auto &snippet : snippets) {
      if (snippet.id == snippetIndex) {
        std::vector<Replication> replications = getReplications(filePath, snippetIndex);
        for (auto &replication : replications) {
          if (replication.replicationId == replicationIndex) {
            ip = replication.storageNodeIpv4;
            path = replication.snippetStoragePath;
            break;
          }
        }
      }
    }

    if (ip.size() == 0 && path.size() == 0) {
      return {false, "", ""};
    }
    return {true, ip, path};
  }
}
