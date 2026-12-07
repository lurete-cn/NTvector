#include "BinaryReader.h"

namespace {
// 越界读取时返回的全零缓冲区（每线程一份）。调用方即使照常解引用或 memcpy，
// 也只会读到 0，而不会访问数据缓冲区以外的内存。
void* zeroBuffer(size_t size) {
    static thread_local std::vector<uint8_t> zeros;
    if (zeros.size() < size) zeros.resize(size);
    std::fill(zeros.begin(), zeros.begin() + size, 0);
    return zeros.data();
}
}

BinaryReader::BinaryReader(void* data, int length)
    : m_buffer(nullptr), m_size(0), m_pointer(0) {
    if (length <= 0 || data == nullptr)
        return;
    m_size = length;
    m_buffer = new uint8_t[length];
    memset(m_buffer,'\0',length);
    memcpy(m_buffer, data, length);
}

BinaryReader::~BinaryReader() {
    delete[] m_buffer;
}
BinaryReader::BinaryReader(BinaryReader&& other) noexcept
    : m_buffer(other.m_buffer),
    m_size(other.m_size),
    m_pointer(other.m_pointer),
    m_failed(other.m_failed) {
    other.m_buffer = nullptr;
    other.m_size = 0;
    other.m_pointer = 0;
    other.m_failed = false;
}
BinaryReader& BinaryReader::operator=(BinaryReader&& other) noexcept {
    if (this != &other) {
        delete[] m_buffer;

        m_buffer = other.m_buffer;
        m_size = other.m_size;
        m_pointer = other.m_pointer;
        m_failed = other.m_failed;

        other.m_buffer = nullptr;
        other.m_size = 0;
        other.m_pointer = 0;
        other.m_failed = false;
    }
    return *this;
}
void BinaryReader::markFailed() {
    m_failed = true;
    m_pointer = m_size;
}
void* BinaryReader::Read(size_t size) {
    return m_reade(size);
}
void* BinaryReader::m_reade(size_t size) {
    if (size == 0) return 0;

    if (m_buffer == nullptr || size > remaining()) {
        markFailed();
        return zeroBuffer(size);
    }
    void* p = (void*)(m_buffer + m_pointer);
    m_pointer += size;
    return p;
}
size_t BinaryReader::readVarUIntBounded(uint64_t& value) {
    value = 0;
    uint64_t result = 0;
    unsigned shift = 0;
    size_t len = 0;
    const size_t avail = remaining();
    while (true) {
        // 与原实现一致：最多 10 字节；数据不足或超长都视为失败
        if (len >= avail || len >= 10) {
            markFailed();
            return 0;
        }
        uint8_t byte = m_buffer[m_pointer + len];
        ++len;
        result |= (uint64_t)(byte & 0x7F) << shift;
        shift += 7;
        if ((byte & 0x80) == 0) {
            break;
        }
    }
    m_pointer += len;
    value = result;
    return len;
}
// 结构体读取
Vec3 BinaryReader::ReadVec3() {
    Vec3* data = (Vec3*)m_reade(sizeof(Vec3));
    return data ? *data : Vec3{ 0, 0, 0 };
}

Vec2 BinaryReader::ReadVec2() {
    Vec2* data = (Vec2*)m_reade(sizeof(Vec2));
    return data ? *data : Vec2{ 0, 0 };
}

Vec3d BinaryReader::ReadVec3d() {
    Vec3d* data = (Vec3d*)m_reade(sizeof(Vec3d));
    return data ? *data : Vec3d{ 0, 0, 0 };
}
int BinaryReader::ReadInt32() {
    int* data = (int*)m_reade(4);
    return *data;
}
unsigned int BinaryReader::ReadUInt32() {
    unsigned int* data = (unsigned int*)m_reade(4);
    return *data;
}
short BinaryReader::ReadInt16() {
    short* data = (short*)m_reade(2);
    return *data;
}
unsigned short BinaryReader::ReadUInt16() {
    unsigned short* data = (unsigned short*)m_reade(2);
    return *data;
}
char BinaryReader::ReadInt8() {
    char* data = (char*)m_reade(1);
    return *data;
}
unsigned char BinaryReader::ReadUInt8() {
    unsigned char* data = (unsigned char*)m_reade(1);
    return *data;
}



int BinaryReader::ReadInt32_Big() {
    int* data = (int*)m_reade(4);
    int num = *data;
    num = EndianUtils::SwapEndian<int>(num);
    return num;
}
unsigned int BinaryReader::ReadUInt32_Big() {
    unsigned int* data = (unsigned int*)m_reade(4);
    unsigned int num = *data;
    num = EndianUtils::SwapEndian<unsigned int>(num);
    return num;
}
short BinaryReader::ReadInt16_Big() {
    short* data = (short*)m_reade(2);
    short num = *data;
    num = EndianUtils::SwapEndian<short>(num);
    return num;
}
unsigned short BinaryReader::ReadUInt16_Big() {
    unsigned short* data = (unsigned short*)m_reade(2);
    unsigned short num = *data;
    num = EndianUtils::SwapEndian<unsigned short>(num);
    return num;
}

const uint8_t* BinaryReader::data() const {
    return m_buffer;
}

// 注意：以下 ReadVarInt* 都按无符号 LEB128 读取原始值，不做 zigzag 还原（与原实现一致）
int BinaryReader::ReadVarInt() {
    uint64_t value;
    readVarUIntBounded(value);
    return (int)value;
}
int BinaryReader::ReadVarInt_out(uint32_t& readpot) {
    uint64_t value;
    readpot = (uint32_t)readVarUIntBounded(value);
    return (int)value;
}
unsigned int BinaryReader::ReadVarUInt() {
    uint64_t value;
    readVarUIntBounded(value);
    return (unsigned int)value;
}

int64_t BinaryReader::ReadVarInt64()
{
    uint64_t value;
    readVarUIntBounded(value);
    return (int64_t)value;
}

uint64_t BinaryReader::ReadVarUInt64()
{
    uint64_t value;
    readVarUIntBounded(value);
    return value;
}

long long BinaryReader::ReadInt64_Big()
{
    long long* data = (long long*)m_reade(8);
    long long num = *data;
    num = EndianUtils::SwapEndian<long long>(num);
    return num;
}

unsigned long long BinaryReader::ReadUInt64_Big()
{
    unsigned long long* data = (unsigned long long*)m_reade(8);
    unsigned long long num = *data;
    num = EndianUtils::SwapEndian<unsigned long long>(num);
    return num;
}

long long BinaryReader::ReadInt64()
{
    long long* data = (long long*)m_reade(8);
    return *data;
}
unsigned long long BinaryReader::ReadUInt64()
{
    unsigned long long* data = (unsigned long long*)m_reade(8);
    return *data;
}
float BinaryReader::ReadFloat() {
    float* data = (float*)m_reade(sizeof(float));
    return *data;
}

double BinaryReader::ReadDouble() {
    double* data = (double*)m_reade(sizeof(double));
    return *data;
}

// 读取字符串向量
void BinaryReader::ReadStringVector(std::vector<std::string>& strings) {
    int32_t count = 0;
    ReadVarInt32(count);

    strings.clear();
    // 每个字符串至少占 1 字节长度前缀，count 超过剩余字节数必然是畸形数据
    if (count < 0 || (size_t)count > remaining()) {
        if (count != 0) markFailed();
        return;
    }
    strings.reserve(count);

    for (int32_t i = 0; i < count; i++) {
        std::string str;
        ReadStringUTF(str);
        strings.push_back(std::move(str));
    }
}

// 辅助函数实现
uint32_t BinaryReader::ReadVarInt32(int32_t& value) {
    uint32_t temp;
    value = static_cast<int32_t>(ReadVarInt_out(temp));
    return temp;
}

uint32_t BinaryReader::ReadVarUInt32(uint32_t& value) {
    uint32_t temp;
    value = static_cast<uint32_t>(ReadVarInt_out(temp));
    return temp;
}

void BinaryReader::ReadBool(bool& value) {
    value = ReadUInt8() != 0;
}

void BinaryReader::ReadByteSlice(std::vector<uint8_t>& data) {
    int32_t size = 0;
    ReadVarInt32(size);

    // 负长度或超过剩余字节时，resize 会申请巨量内存或之后越界读取
    if (size < 0 || (size_t)size > remaining()) {
        markFailed();
        data.clear();
        return;
    }
    data.resize(size);
    if (size > 0) {
        memcpy(data.data(), Read(size), size);
    }
}

void BinaryReader::ReadStringUTF(std::string& str) {
    int32_t size = 0;
    ReadVarInt32(size);

    if (size < 0 || (size_t)size > remaining()) {
        markFailed();
        str.clear();
        return;
    }
    str.resize(size);
    if (size > 0) {
        memcpy(&str[0], Read(size), size);
    }
}
std::string BinaryReader::ReadString()
{
    size_t length = ReadVarUInt();
    if (length > remaining()) {
        markFailed();
        return std::string();
    }
    if (length == 0) return std::string();
    return std::string((char*)Read(length), length);
}