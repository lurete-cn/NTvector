#pragma once
#ifndef DYNAMIC_BUFFER_H
#define DYNAMIC_BUFFER_H

#include "EndianUtils.h"
#include "platform/PlatformCompat.h"
#include <vector>
#include <cstddef> // for size_t
#include <cstdint> // for uint8_t
#include <algorithm> // for std::reverse
#include <unordered_map>
#include <string>

struct Vec3 {
    float x;
    float y;
    float z;
};
struct Vec2 {
    float x;
    float y;
};
struct Vec3d {
    int x;
    int y;
    int z;
};

// 物品堆栈结构
struct ItemStack {
    int32_t NetworkID = 0;           // 物品网络 ID
    uint16_t Count = 0;              // 数量
    uint32_t MetadataValue = 0;      // 附加值或耐久值
    int32_t BlockRuntimeID = 0;      // 方块运行时 ID

    // NBT 数据：字符串到 Variant 的映射
    std::unordered_map<std::string, std::string> NBTData;

    // 放置和破坏限制
    std::vector<std::string> CanBePlacedOn;  // 可放置于这些方块上
    std::vector<std::string> CanBreak;       // 可破坏的方块

    // 默认构造函数
    ItemStack() = default;

    // 检查是否为空物品
    bool IsAir() const {
        return NetworkID == 0 || NetworkID == -1;
    }
};

// 物品实例结构
struct ItemInstance {
    ItemStack Stack;
    int32_t StackNetworkID = 0;      // 堆栈网络 ID，用于同步
    bool HasNetworkID = false;       // 是否具有网络 ID

    // 默认构造函数
    ItemInstance() = default;

    // 检查是否为空物品
    bool IsAir() const {
        return Stack.IsAir();
    }
};




// 网络数据结构定义
struct EntityMetadataBasic {
    // 键值对条目
    struct Entry {
        uint32_t key;
        uint32_t type;
        std::vector<uint8_t> value;  // 原始字节数据
    };

    // 条目数量
    std::vector<Entry> entries;
};

class BinaryWriter {
public:
    // 构造函数，默认初始容量为 256 字节
    explicit BinaryWriter(size_t initialCapacity = 256);

    // 析构函数
    ~BinaryWriter();

    // 禁止复制构造和复制赋值
    BinaryWriter(const BinaryWriter&) = delete;
    BinaryWriter& operator=(const BinaryWriter&) = delete;

    // 移动构造函数
    BinaryWriter(BinaryWriter&& other) noexcept;

    // 移动赋值运算符
    BinaryWriter& operator=(BinaryWriter&& other) noexcept;

    static void WriteVarint(std::vector<unsigned char> &data);

    // 向缓冲区写入数据
    void Write(const void* data, size_t size);
    void WriteInt32(int data);
    void WriteUInt32(unsigned int data);
    void WriteInt64(long long data);
    void WriteUInt64(unsigned long long data);
    void WriteInt16(short data);
    void WriteUInt16(unsigned short data);
    void WriteInt8(char data);
    void WriteUInt8(unsigned char data);
    void WriteVarInt(int data);
    void WriteVarUInt(unsigned int data);
    void WriteVarInt64(__int64 data);
    void WriteVarUInt64(unsigned __int64 data);

    void WriteInt32_Big(int data);
    void WriteUInt32_Big(unsigned int data);
    void WriteInt64_Big(long long data);
    void WriteUInt64_Big(unsigned long long data);
    void WriteInt16_Big(short data);
    void WriteUInt16_Big(unsigned short data);
    void WriteVec3(const Vec3& data);
    void WriteVec2(const Vec2& data);
    void WriteVec3d(const Vec3d& data);
    static size_t int_to_varint(int64_t value, uint8_t* out);
    static size_t uint_to_varint(uint64_t value, uint8_t* out);
    static size_t varint_to_int(const uint8_t* data, int64_t* value);
    static size_t varint_to_uint(const uint8_t* data, uint64_t* value);
    static size_t calculateVarintSizeFast(int32_t value);

    // 获取缓冲区数据指针
    const uint8_t* data() const;

    std::vector<unsigned char> vect();
    // 获取当前数据大小
    size_t size() const;

    // 获取当前缓冲区容量
    size_t capacity() const;

    // 清空缓冲区，保留内存
    void clear();

    // 预留空间
    void reserve(size_t newCapacity);

    // 调整缓冲区实际大小
    void shrinkToFit();
    void WriteFloat(float data);
    void WriteDouble(double data);
    // 物品数据写入函数
    void WriteStringVector(const std::vector<std::string>& strings);


    // 写入 Varint32（变长整数）
    void WriteVarInt32(int32_t value);
    void WriteVarUInt32(uint32_t value);
    void WriteBool(bool value);
    void WriteByteSlice(const uint8_t* data, size_t size);
    void WriteStringUTF(const std::string& str);
private:
    uint8_t* m_buffer;    // 数据缓冲区
    size_t m_size;        // 当前数据大小
    size_t m_capacity;    // 当前缓冲区容量

    // 内部扩容函数
    void grow(size_t minCapacity);
};

#endif // DYNAMIC_BUFFER_H