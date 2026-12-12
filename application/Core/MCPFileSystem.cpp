#include "MCPFileSystem.h"
#include <algorithm>

MCPFileSystem::MCPFileSystem()
    : m_fp(nullptr)
    , m_timestamp(0.0)
    , m_dir_table_offset(0)
    , m_file_table_offset(0)
    , m_stream_offset(0)
    , m_dir_table()
    , m_file_table()
{
}

MCPFileSystem::MCPFileSystem(const char* filename)
    : m_fp(nullptr)
    , m_timestamp(0.0)
    , m_dir_table_offset(0)
    , m_file_table_offset(0)
    , m_stream_offset(0)
    , m_dir_table()
    , m_file_table()
{
    _Init(filename);
}

void MCPFileSystem::_Init(const char* filename) {
    // 打开 MCP 文件
    this->m_fp = fopen(filename, "rb");
    if (!this->m_fp) {
        printf("Failed to open file: %s\n", filename);
        if (this->m_fp) {
            fclose(this->m_fp);
            this->m_fp = nullptr;
        }
        return;
    }
    // 读取文件头
    MCPHeader header;
    if (fread(&header, 0x18, 1, this->m_fp) != 1 || header.signature != 0x4B50434D) { // "MCPK"
        puts("Invalid file format!");
        if (this->m_fp) {
            fclose(this->m_fp);
            this->m_fp = nullptr;
        }
    }

    // 保存文件头信息
    this->m_timestamp = header.timestamp;
    this->m_dir_table_offset = header.dir_table_offset;
    this->m_file_table_offset = header.file_table_offset;
    this->m_stream_offset = header.stream_offset;

    // 定位并读取目录表
    fseek(this->m_fp, this->m_dir_table_offset, SEEK_SET);

    // 目录项数量 = (文件表偏移 - 目录表偏移) / 12，每项占 12 字节
    size_t dir_entry_count = (this->m_file_table_offset - this->m_dir_table_offset) / sizeof(DirectoryEntry);

    // 调整目录表 vector 大小
    this->m_dir_table.resize(dir_entry_count);

    // 将整个目录表读入内存
    fread(this->m_dir_table.data(),
        sizeof(DirectoryEntry),
        this->m_dir_table.size(),
        this->m_fp);

    if (this->m_dir_table.empty()) {
        puts("Invalid directory table!");
        if (this->m_fp) {
            fclose(this->m_fp);
            this->m_fp = nullptr;
        }
        return;
    }

    std::sort(this->m_dir_table.begin(), this->m_dir_table.end(),
        [](const DirectoryEntry& a, const DirectoryEntry& b) {
            return a.dir_id < b.dir_id;
        });

    return;
}
void MCPFileSystem::CloseFile(const MCPFile* file) {
    if (file) {
        // 模拟 scalar deleting destructor
        // 手动执行析构逻辑
        char* m_buf = file->m_buf;
        if (m_buf) {
            operator delete(m_buf);
        }
        operator delete((void*)file, sizeof(MCPFile));
    }
}
bool MCPFileSystem::_PrepareFileEntries(int dir_id) {
    // 在 m_file_table 中创建目录项（如果尚不存在）
    std::pair<std::map<int, std::vector<FileEntry>>::iterator, bool> result;
    result = m_file_table.insert(std::make_pair(dir_id, std::vector<FileEntry>()));

    if (!result.second) {
        // 目录已经存在，直接返回成功
        return true;
    }

    auto iter = result.first;

    // 二分查找目录
    auto dir_it = std::lower_bound(m_dir_table.begin(), m_dir_table.end(), dir_id,
        [](const DirectoryEntry& entry, int id) {
            return entry.dir_id < id;
        });

    if (dir_it == m_dir_table.end() || dir_it->dir_id != dir_id) {
        m_file_table.erase(iter);
        return false;
    }

    DirectoryEntry dir_iter = *dir_it;



    // 定位到文件表并读取文件条目
    uint32_t file_table_pos = m_file_table_offset + dir_iter.offset;
    fseek(m_fp, file_table_pos, SEEK_SET);

    // 调整 vector 大小以容纳所有文件条目
    std::vector<FileEntry>& file_entries = iter->second;
    file_entries.resize(dir_iter.count);

    // 读取文件条目数据
    fread(file_entries.data(), sizeof(FileEntry), dir_iter.count, m_fp);

    std::sort(file_entries.begin(), file_entries.end(),
        [](const FileEntry& a, const FileEntry& b) {
            return a.file_id < b.file_id;
        });

    return true;
}

const std::vector<uint8_t> MCPFileSystem::Open(const char* filename) {
    // 分离路径和文件名
    const char* slash_pos = strrchr(filename, '/');
    const char* pure_filename = filename;
    int dir_hash = 0;  // 0 表示根目录

    if (slash_pos) {
        // 计算目录部分的哈希
        dir_hash = NeoXHash::StringIDLegacy(filename, slash_pos - filename);
        pure_filename = slash_pos + 1;
    }

    // 在哈希表中查找目录节点
    auto dir_iter = m_file_table.find(dir_hash);
    if (dir_iter == m_file_table.end()) {
        // 目录尚未加载，动态加载
        if (!_PrepareFileEntries(dir_hash)) {
            return std::vector<uint8_t>();
        }
        dir_iter = m_file_table.find(dir_hash);
        if (dir_iter == m_file_table.end()) {
            return std::vector<uint8_t>();
        }
    }

    // 计算文件名的哈希
    int file_hash = NeoXHash::StringIDLegacy(pure_filename, strlen(pure_filename));
    // 二分查找文件
    std::vector<FileEntry>& file_list = dir_iter->second;

    auto file_it = std::lower_bound(file_list.begin(), file_list.end(), file_hash,
        [](const FileEntry& entry, int id) {
            return entry.file_id < id;
        });

    if (file_it == file_list.end() || file_it->file_id != file_hash) {
        return std::vector<uint8_t>();
    }

    const FileEntry& first = *file_it;
    

    // 创建 MCPFile 对象
    std::vector<uint8_t> file;

    // 分配缓冲区并读取文件内容
    file.resize(first.length);

    // 从 NPK 中提取数据
    fseek(m_fp, first.offset + m_stream_offset, SEEK_SET);
    fread(file.data(), 1, first.length, m_fp);

    return file;
}
