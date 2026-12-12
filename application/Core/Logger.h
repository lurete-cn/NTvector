#pragma once
#include <string>
#include <iostream>
#include <mutex>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <vector>
#include <map>
#include <ctime>
#include <cstdarg>
#include <thread>

#include "StartupParams.h"
#include "platform/PlatformCompat.h"
// 日志级别宏定义
#define LOG_INFO       (1 << 0)
#define LOG_WARN       (1 << 1)
#define LOG_ERROR      (1 << 2)
#define LOG_PLATFORM   (1 << 3)
#define LOG_ENTITY     (1 << 4)
#define LOG_DATABASE   (1 << 5)
#define LOG_GUI        (1 << 6)
#define LOG_SYSTEM     (1 << 7)
#define LOG_NETWORK    (1 << 8)
#define LOG_RENDER     (1 << 9)
#define LOG_MEMORY     (1 << 10)
#define LOG_ANIMATION  (1 << 11)
#define LOG_INPUT      (1 << 12)
#define LOG_LEVEL      (1 << 13)
#define LOG_SERVER     (1 << 14)
#define LOG_DLC        (1 << 15)
#define LOG_PHYSICS    (1 << 16)
#define LOG_FILE       (1 << 17)
#define LOG_STORAGE    (1 << 18)
#define LOG_REALMS     (1 << 19)
#define LOG_REALMSAPI  (1 << 20)
#define LOG_XBOXLIVE   (1 << 21)
#define LOG_USERMANAGER (1 << 22)
#define LOG_XSAPI      (1 << 23)
#define LOG_PERF       (1 << 24)
#define LOG_BLOCKS     (1 << 25)
#define LOG_TELEMETRY  (1 << 26)
#define LOG_RAKNET     (1 << 27)
#define LOG_SOUND      (1 << 28)
#define LOG_SCRIPTING  (1 << 29)
#define LOG_ITEMS      (1 << 30)
#define LOG_EDITOR     (1 << 31)

// ANSI 颜色控制码
/*
namespace ConsoleColor {
    const std::string RESET = "\033[0m";
    const std::string BLACK = "\033[0m";
    const std::string RED = "\033[0m";
    const std::string GREEN = "\033[0m";
    const std::string YELLOW = "\033[0m";
    const std::string BLUE = "\033[0m";
    const std::string MAGENTA = "\033[0m";
    const std::string CYAN = "\033[0m";
    const std::string WHITE = "\033[0m";
    const std::string GRAY = "\033[0m";
    const std::string BRIGHT_RED = "\033[0m";
    const std::string BRIGHT_GREEN = "\033[0m";
    const std::string BRIGHT_YELLOW = "\033[0m";
    const std::string BRIGHT_BLUE = "\033[0m";
    const std::string BRIGHT_MAGENTA = "\033[0m";
    const std::string BRIGHT_CYAN = "\033[0m";
    const std::string BRIGHT_WHITE = "\033[0m";
}*/
namespace ConsoleColor {
    // 终端控制序列
    const std::string RESET = "\033[0m";

    // 前景色（文字颜色）
    const std::string BLACK = "\033[30m";
    const std::string RED = "\033[31m";
    const std::string GREEN = "\033[32m";
    const std::string YELLOW = "\033[33m";
    const std::string BLUE = "\033[34m";
    const std::string MAGENTA = "\033[35m";
    const std::string CYAN = "\033[36m";
    const std::string WHITE = "\033[37m";

    // 亮色
    const std::string BRIGHT_BLACK = "\033[90m";
    const std::string BRIGHT_RED = "\033[91m";
    const std::string BRIGHT_GREEN = "\033[92m";
    const std::string BRIGHT_YELLOW = "\033[93m";
    const std::string BRIGHT_BLUE = "\033[94m";
    const std::string BRIGHT_MAGENTA = "\033[95m";
    const std::string BRIGHT_CYAN = "\033[96m";
    const std::string BRIGHT_WHITE = "\033[97m";

    // 背景色
    const std::string BG_BLACK = "\033[40m";
    const std::string BG_RED = "\033[41m";
    const std::string BG_GREEN = "\033[42m";
    const std::string BG_YELLOW = "\033[43m";
    const std::string BG_BLUE = "\033[44m";
    const std::string BG_MAGENTA = "\033[45m";
    const std::string BG_CYAN = "\033[46m";
    const std::string BG_WHITE = "\033[47m";

    // 文本样式
    const std::string BOLD = "\033[1m";
    const std::string DIM = "\033[2m";
    const std::string ITALIC = "\033[3m";
    const std::string UNDERLINE = "\033[4m";
    const std::string BLINK = "\033[5m";
    const std::string REVERSE = "\033[7m";
    const std::string HIDDEN = "\033[8m";
}

class Logger {
public:
    static Logger& getInstance();

    void initialize(uint32_t enabledCategories = 0xFFFFFFFF);
    void setCategoryColor(uint32_t category, const std::string& color);
    void enableCategory(uint32_t category);
    void disableCategory(uint32_t category);

    template<typename... Args>
    void log(uint32_t category, Args... args) {
        if (Params::logger) {
            if (!(category & enabledCategories_)) return;

            std::lock_guard<std::mutex> lock(mutex_);

            auto now = std::chrono::system_clock::now();
            auto now_time = std::chrono::system_clock::to_time_t(now);
            auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                now.time_since_epoch()) % 1000;

            std::ostringstream oss;

            // 设置日志级别颜色
            auto it = categoryColors_.find(category);
            if (it != categoryColors_.end()) {
                oss << it->second;
            }

            // 使用线程安全的 localtime_r
            std::tm time_info;
#ifdef _WIN32
            localtime_s(&time_info, &now_time);  // Windows
#else
            localtime_r(&now_time, &time_info);  // Linux/Unix
#endif
            /*
            // 获取当前进程 ID
            DWORD processId = GetCurrentProcessId();
            std::cout << "进程ID (GetCurrentProcessId): " << processId << std::endl;

            // 获取当前线程 ID
            DWORD threadId = GetCurrentThreadId();
            std::cout << "线程ID (GetCurrentThreadId): " << threadId << std::endl;
            */
            /*
            
    // 获取进程 ID：CRT 接口在 Windows 上调用 WinAPI
    int pid = _getpid();  // 在 Windows 上内部调用 GetCurrentProcessId()
    std::cout << "进程ID (_getpid): " << pid << std::endl;
    
    // CRT 没有直接对应的线程 ID 接口
    // C++11 可使用 std::this_thread::get_id() 获取线程标识。
            */

            // 输出日志正文、时间戳和来源信息
            oss << std::put_time(&time_info, "[%Y-%m-%d %H:%M:%S:")
                << std::setfill('0') << std::setw(3) << now_ms.count() << " "
                << getCategoryName(category) << " " << std::this_thread::get_id() << " " << PLATFORM_GETPID() << "]";

            // 记录日志内容
            using expander = int[];
            (void)expander {
                0, (void(oss << args), 0)...
            };

            // 重置终端颜色
            oss << ConsoleColor::RESET;

            std::cout << oss.str() << std::endl;
        }
    }
    void logv(uint32_t category, const char* format, ...);
    void log_(char* logger, uint32_t category = LOG_INFO) {

        // 重置终端颜色
        auto it = categoryColors_.find(category);
        if (it != categoryColors_.end()) {
            std::cout << it->second;
        }
        if (Params::logger)
            std::cout << logger << ConsoleColor::RESET << '\n';
    }
    void log_(std::string logger, uint32_t category = LOG_INFO) {

        // 重置终端颜色
        auto it = categoryColors_.find(category);
        if (it != categoryColors_.end()) {
            std::cout << it->second;
        }
        if (Params::logger)
            std::cout << "NO LOG FILE! - " << logger << ConsoleColor::RESET << '\n';
    }

private:
    Logger();
    ~Logger() = default;

    std::string getCategoryName(uint32_t category) const;

    uint32_t enabledCategories_;
    std::mutex mutex_;
    std::unordered_map<uint32_t, std::string> categoryColors_;
    std::unordered_map<uint32_t, std::string> categoryNames_;
};

// 便捷宏定义
#define LOG(category, ...) Logger::getInstance().log(category, __VA_ARGS__)

