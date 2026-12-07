#pragma once
#include "PacketBase.h"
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

