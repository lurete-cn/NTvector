#include "NetherNetConnectInstance.h"

extern unsigned int MinecraftBedrockProtocolVersion;
NetherNetConnectInstance::NetherNetConnectInstance(
    std::string chain, std::string skindata,
    std::string host_nethernet_id, std::string from_nethernet_id,
    std::string md5_token_b64, std::string signaling_ip, int signaling_port,
    uint32_t user_id, EVP_PKEY* ec_key, ClientInstance* instance)
    // 使用空 IP 和端口调用基类构造函数；该连接不使用普通 IP/端口
    : ConnectInstance(std::move(chain), std::move(skindata), "", 0, ec_key, instance),
    m_host_nethernet_id(std::move(host_nethernet_id)),
    m_from_nethernet_id(std::move(from_nethernet_id)),
    m_md5_token_b64(std::move(md5_token_b64)),
    m_signaling_ip(std::move(signaling_ip)),
    m_signaling_port(signaling_port),
    m_user_id(user_id)
{
}

NetherNetConnectInstance::~NetherNetConnectInstance() {
    Disconnect();
    if (m_send_thread_nn.joinable()) m_send_thread_nn.join();
}

void NetherNetConnectInstance::Connect() {
    if (!m_is_disconnect) return;
    m_is_disconnect = false;

    m_nethernet_ctx = TanLobbyGameCtx::create(Params::disout);

    // 注册回调，将 DataChannel 收到的数据交给基类 HandlePakcet
    m_nethernet_ctx->setOnDataChannelMessage([this](const std::vector<uint8_t>& data) {
        this->onDataChannelMessage(data);
        });

    m_nethernet_ctx->setOnDataChannelOpen([this]() {
        LOG(LOG_NETWORK, "[NetherNet] DataChannel opened, ready to send");
        m_dc_opened = true;

        // 执行与 RakNet 的 ID_CONNECTION_REQUEST_ACCEPTED 路径相同的初始化
        RequestNetworkSettings r;
        r.ProtocolVersion = MinecraftBedrockProtocolVersion;
        WritePacket(r);
        });

    m_nethernet_ctx->startUp(
        m_host_nethernet_id, m_from_nethernet_id,
        m_md5_token_b64, m_signaling_ip, m_signaling_port, m_user_id);

    // 启动线程
    m_send_thread_nn = std::thread(&NetherNetConnectInstance::sendThread, this);
    m_send_thread_nn.detach();
}

void NetherNetConnectInstance::Disconnect() {
    m_is_disconnect = true;
    if (m_nethernet_ctx) {
        m_nethernet_ctx->shutdown();   // 通知 TanLobbyGameCtx 关闭连接
        m_nethernet_ctx.reset();
    }
}

int NetherNetConnectInstance::WritePacket(PacketBase& Packet) {
    std::vector<uint8_t> data = Packet.Serializ();
    m_buffer.appendData(data);
    return 0;
}

int NetherNetConnectInstance::WritePacket(std::string Packet) {
    m_buffer.appendData(std::vector<uint8_t>(Packet.data(), Packet.data() + Packet.size()));
    return 0;
}

int NetherNetConnectInstance::WritePacket(std::vector<uint8_t> Packet) {
    m_buffer.appendData(Packet);
    return 0;
}

void NetherNetConnectInstance::sendThread() {
    while (!m_is_disconnect) {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        if (!m_dc_opened) continue;
        if (!m_buffer.hasDataInCurrentBuffer()) continue;
        BufferSlice Buffer = m_buffer.swapAndGetBuffer();
        std::vector<uint8_t> data(Buffer.data, Buffer.data + Buffer.size);

        if (is_networksetting)
            data = m_algorithm->Compress(data);
        else if (is_nocompress)
            data.insert(data.begin(), 0xFF);

        if (is_servertoclient) {
            unsigned char hash[32];
            unsigned char ulong[8];
            memcpy(ulong, &m_sendnum, 8);
            std::vector<uint8_t> buf(ulong, ulong + 8);
            buf.insert(buf.end(), data.begin(), data.end());
            buf.insert(buf.end(), SESSING_KEY.begin(), SESSING_KEY.end());
            calculate_sha256((char*)buf.data(), buf.size(), hash);
            m_sendnum++;
            data.insert(data.end(), hash, hash + 8);
            SendKey->encrypt(data);
        }

        // NetherNet framing - the 1-byte "remaining segments" counter and any
        // segmentation - is owned by the transport layer (TanLobbyGameCtx), so
        // hand it the whole message here.
        m_nethernet_ctx->sendDataChannelMessage(data);

        m_buffer.finishSending();
    }
}

void NetherNetConnectInstance::onDataChannelMessage(const std::vector<uint8_t>& data) {
    if (data.empty()) return;

    // The NetherNet "remaining segments" counter has already been consumed and
    // the message reassembled by the transport layer, so what arrives here is
    // a complete payload.
    HandlePakcet(const_cast<uint8_t*>(data.data()), data.size());
}
