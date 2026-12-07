#pragma once
#include "PacketBase.h"

// NetworkSettings.CompressionAlgorithm 中本项目处理的取值（与 CallbackManager::onNetworkSetting 的分支一致）
constexpr uint16_t CompressionAlgorithmZlib = 0;        // zlib (deflate)
constexpr uint16_t CompressionAlgorithmZlibStream = 2;  // zlib 流式压缩（ZlibStreamCompressor）
class NetworkSettings :
    public PacketBase
{
public:
	uint32_t ID() override;
	void Deserializ(std::vector<unsigned char> pack) override;
	uint16_t CompressionThreshold = 0;
	uint16_t CompressionAlgorithm = 0;
	bool ClientThrottleEnabled = false;
	uint8_t ClientThrottleThreshold = 0;
	float ClientThrottleScalar = 0.0f;
};

