#pragma once
#include <string>
#include <sstream>
#include <iomanip>
#include <cstdint>
class StringSplitUtils
{
public:
    static std::string escape_backslashes(const std::string& input) {
        std::string result;

        for (char c : input) {
            if (c == '\\') {
                result += "\\\\";  // 转义反斜杠
            }
            else {
                result += c;       // 其他字符直接追加
            }
        }

        return result;
    }
    template<typename T>
    static std::string pointerToHexString(T* ptr) {
        std::stringstream ss;
        ss << "0x" << std::uppercase << std::setfill('0') << std::setw(16)
            << std::hex << reinterpret_cast<uintptr_t>(ptr);
        return ss.str();
    }

    static std::string ToFileName(std::string path) {
        // 逐行读取
        std::string name = path.substr(path.find_last_of("/\\") + 1);
        name = name.substr(0, name.find_last_of('.'));

        return name;
    }
};

