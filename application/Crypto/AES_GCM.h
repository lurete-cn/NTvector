#pragma once
#include <openssl/evp.h>
#include <vector>
#include <string>

class AesGcm {
public:
    AesGcm() {}
    // 使用密钥和 IV 初始化加密器
    AesGcm(const std::vector<unsigned char>& key, const std::vector<unsigned char>& iv, bool decrypt = false);

    // 加密函数
    bool encrypt(const std::vector<unsigned char>& plaintext,
        std::vector<unsigned char>& ciphertext);
    bool encrypt(std::vector<unsigned char>& data);

    // 解密函数
    bool decrypt(const std::vector<unsigned char>& ciphertext);

    // 获取 IV 大小（静态函数）
    static size_t getIvSize();

    // 获取认证标签大小（静态函数）
    static size_t getTagSize();

    // 生成随机 IV（静态函数）
    static std::vector<unsigned char> generateRandomIv();

    // 析构函数
    ~AesGcm();

private:
    std::vector<unsigned char> key_;
    std::vector<unsigned char> iv_;
    EVP_CIPHER_CTX* ctx_;
};
