#pragma once
#include "PacketBase.h"
class AddPlayer :
    public PacketBase
{
public:
    uint32_t ID() override;
    void Deserializ(std::vector<unsigned char> pack) override;
    std::vector<unsigned char> Serializ() override;
    std::string uuid;
    std::string userName;
    uint64_t EntityRuntimeID = 0;
    std::string PlatformChatID;
    Vec3 Position{};
    Vec3 Velocity{};
    float Pitch = 0.0f;
    float Yaw = 0.0f;
    float HeadYaw = 0.0f;
    ItemInstance HeldItem;
    int GameType = 0;
};

