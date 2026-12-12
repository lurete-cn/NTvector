#pragma once
#include <vector>
#include <string>
#include <iostream>
#include <fstream>
#include <cstdio>
#include "Logger.h"
#include <iostream>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define GETCWD _getcwd
#define GETCWD_BUFFER_MAX _MAX_PATH
#else
#include <unistd.h>
#define GETCWD getcwd
#define GETCWD_BUFFER_MAX 1024
#endif


using namespace std;
class FileUtils
{
public:
    static std::vector<char> readFileBinary(const std::string& filePath) {
        std::ifstream file(filePath, std::ios::binary | std::ios::ate); // 以二进制方式打开文件并定位到末尾
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open file: " + filePath);
        }

        // 获取文件大小
        std::streamsize size = file.tellg();
        file.seekg(0, std::ios::beg); // 回到文件开头

        // 将整个文件读入 vector
        std::vector<char> buffer(size);
        if (!file.read(buffer.data(), size)) {
            throw std::runtime_error("Failed to read file: " + filePath);
        }

        return buffer;
    }
    static std::string get_current_directory() {
        char buffer[GETCWD_BUFFER_MAX];

        if (GETCWD(buffer, sizeof(buffer)) != nullptr) {
            return std::string(buffer);
        }
        else {
            return ""; // 返回空字符串表示失败
        }
    }
    static std::string FileConetnt(const std::string& filePath) {
        std::ifstream file(filePath);
        if (!file.is_open()) {
            Logger::getInstance().log(LOG_ERROR,"The file does not: "+filePath);
            return string();
        }

        // 一次性读取整个文件为字符串
        std::string content((std::istreambuf_iterator<char>(file)),
            std::istreambuf_iterator<char>());
        return content;
    }
    static std::vector<uint8_t> readFileToBinary(const std::string& filePath) {
        // 以二进制模式打开文件
        std::ifstream file(filePath, std::ios::binary | std::ios::ate);

        if (!file.is_open()) {
            return std::vector<uint8_t>();
        }

        // 获取文件大小
        std::streamsize size = file.tellg();
        file.seekg(0, std::ios::beg);

        // 分配足够的 vector 空间以存储文件内容
        std::vector<uint8_t> buffer(size);

        // 将整个文件读入 vector
        if (!file.read(reinterpret_cast<char*>(buffer.data()), size)) {
            return std::vector<uint8_t>();
        }

        return buffer;
    }
    static bool fileExists(const std::string& filename) {
        return safeFileCheck(filename);
    }
    static bool safeFileCheck(const std::string& filename) {
        // 检查文件名是否有效
        if (filename.empty()) {
            // std::cerr << "错误：文件名为空" << std::endl;
            return false;
        }

        // 检查文件名长度
        if (filename.length() > 260) { // Windows 路径长度限制
            // std::cerr << "错误：文件名过长" << std::endl;
            return false;
        }

        // 检查非法字符
        if (filename.find("..") != std::string::npos ||
            filename.find("//") != std::string::npos) {
            // std::cerr << "错误：文件名包含非法字符" << std::endl;
            return false;
        }

        try {
            std::ifstream file(filename);
            if (!file.is_open()) {
                // 处理文件访问错误
                if (errno == ENOENT) {
                    // 文件不存在，允许创建
                    return false;
                }
                else if (errno == EACCES) {
                    // std::cerr << "错误：无权访问文件" << std::endl;
                    return true; // 文件存在但无法访问
                }
                else {
                    // std::cerr << "错误：检查文件时发生未知错误" << std::endl;
                    return false;
                }
            }

            file.close();
            return true;

        }
        catch (const std::exception& e) {
            // std::cerr << "异常：" << e.what() << std::endl;
            return false;
        }
        catch (...) {
            // std::cerr << "未知异常" << std::endl;
            return false;
        }
    }
};
class FileStream {
public:
    std::ifstream* file;
    bool OpenFile(const std::string& path) {
        file = new ifstream(path);
        if (!file->is_open()) {
            return false;
        }
    }
    std::string ReadLine() {
        string result;
        std::getline(*file, result);
        return result;
    }
    bool eof() {
        return file->eof();
    }
    ~FileStream() {
        delete file;
    }
};
