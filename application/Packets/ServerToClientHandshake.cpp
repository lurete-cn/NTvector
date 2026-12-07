#include "ServerToClientHandshake.h"

uint32_t ServerToClientHandshake::ID()
{
    return IDServerToClientHandshake;
}

void ServerToClientHandshake::Deserializ(std::vector<unsigned char> pack)
{
    BinaryReader br(pack.data(), pack.size());
    JWT = br.ReadString();   // varuint 长度 + 字节，长度超出剩余数据时返回空串
}
