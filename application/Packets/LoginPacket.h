#pragma once
#include "PacketBase.h"
class LoginPacket :
    public PacketBase
{
public:
	uint32_t ID() override;
	std::vector<unsigned char> Serializ() override;
	uint32_t ProtocolVersion = 0;
	std::string chain;
	std::string skindata;
};

