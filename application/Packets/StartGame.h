#pragma once
#include "PacketBase.h"
class StartGame :
    public PacketBase
{
public:
	uint32_t ID() override;
	void Deserializ(std::vector<unsigned char> pack) override;
	__int64 playerEntityID = 0;
	__int64 EntityRuntimeID = 0;
	int gamemode = 0;
	Vec3 PlayerPosition{};
	float Pitch = 0.0f;
	float Yaw = 0.0f;
};

