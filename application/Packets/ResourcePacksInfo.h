#pragma once
#include "PacketBase.h"
class ResourcePacksInfo :
    public PacketBase
{
public:
	uint32_t ID() override;
	// 目前不解析包体（CallbackManager 收到后直接回应），Deserializ 沿用基类空实现
	bool TexturePackRequired = false;
	bool HasScripts = false;
	//std::vector<BehaviourPackInfo> BehaviourPacks;
};

