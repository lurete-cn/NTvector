// MPayDelegate.h
#pragma once
#include <string>
#include <iostream>
#include <cstdint>

#ifdef _WIN32
  #ifdef MPayDelegate_EXPORTS
    #define MPayDelegate_API __declspec(dllexport)
  #else
    #define MPayDelegate_API __declspec(dllimport)
  #endif
#else
  #define MPayDelegate_API
#endif

// 声明 SDK 回调接口
class INtUniSdkDelgate {
public:
    //virtual ~INtUniSdkDelgate() = default;

    // 虚函数顺序对应 UniSDK 的虚函数表
    // 注意：顺序根据常见 SDK 推断，可能需要调整

    // [0] 初始化完成
    virtual void __cdecl onInitFinish(int code) = 0;

    // [1] 登录完成
    virtual void __cdecl onLoginFinish(int code) = 0;

    // [2] 退出登录完成
    virtual void __cdecl onLogoutFinish(int code) = 0;

    // [3] 用户登录成功的详细信息
    virtual void __cdecl onUserLogin(const char* userId, const char* session) = 0;

    // [4] 登录失败
    virtual void __cdecl onLoginFailed(int errorCode, const char* errorMsg) = 0;

    // [5] 支付完成
    virtual void __cdecl onPayFinish(int code, const char* orderId) = 0;

    // [6] 支付成功
    virtual void __cdecl onPaySuccess(const char* orderId, const char* productId, int amount) = 0;

    // [7] 支付失败
    virtual void __cdecl onPayFailed(int errorCode, const char* errorMsg) = 0;

    // [8] 支付取消
    virtual void __cdecl onPayCanceled() = 0;

    // [9] 检查订单完成
    virtual void __cdecl onCheckOrderFinish(int errorCode, int orderStatus,
        const char* productId, uint32_t productCount,
        const char* orderId, const char* errReason) = 0;

    // [10] 扩展功能结果
    virtual void __cdecl onExtendFuncFinish(const char* json) = 0;

    // [11] 登录视图关闭
    virtual void __cdecl onCompactViewClosed(int code) = 0;

    // [12] 日志回调
    virtual void __cdecl onLog(const char* log) = 0;

    // [13] 用户切换
    virtual void __cdecl onUserSwitch(const char* newUserId) = 0;

    // [14] 实名认证回调
    virtual void __cdecl onRealNameAuth(int status) = 0;

    // [15] 用户中心关闭
    virtual void __cdecl onUserCenterClosed() = 0;

    // [16] 退出 SDK
    virtual void __cdecl onSDKExit() = 0;

    // [17] 网络状态变化
    virtual void __cdecl onNetworkStatusChanged(int status) = 0;

    // [18] 用户信息更新
    virtual void __cdecl onUserInfoUpdated(const char* json) = 0;

    // [19] 支付视图显示或隐藏
    virtual void __cdecl onPayViewVisible(bool visible) = 0;

    // [20] 商品信息返回
    virtual void __cdecl onProductInfoUpdated(const char* json) = 0;
};

// 回调实现类
class MPayDelegate : public INtUniSdkDelgate {
private:
    // 保存用户数据指针
    void* m_userData;

public:
    MPayDelegate(void* userData = nullptr);
    //virtual ~MPayDelegate();

    // 实现所有虚函数
    virtual void __cdecl onInitFinish(int code) override;
    virtual void __cdecl onLoginFinish(int code) override;
    virtual void __cdecl onLogoutFinish(int code) override;
    virtual void __cdecl onUserLogin(const char* userId, const char* session) override;
    virtual void __cdecl onLoginFailed(int errorCode, const char* errorMsg) override;
    virtual void __cdecl onPayFinish(int code, const char* orderId) override;
    virtual void __cdecl onPaySuccess(const char* orderId, const char* productId, int amount) override;
    virtual void __cdecl onPayFailed(int errorCode, const char* errorMsg) override;
    virtual void __cdecl onPayCanceled() override;
    virtual void __cdecl onCheckOrderFinish(int errorCode, int orderStatus,
        const char* productId, uint32_t productCount,
        const char* orderId, const char* errReason) override;
    virtual void __cdecl onExtendFuncFinish(const char* json) override;
    virtual void __cdecl onCompactViewClosed(int code) override;
    virtual void __cdecl onLog(const char* log) override;
    virtual void __cdecl onUserSwitch(const char* newUserId) override;
    virtual void __cdecl onRealNameAuth(int status) override;
    virtual void __cdecl onUserCenterClosed() override;
    virtual void __cdecl onSDKExit() override;
    virtual void __cdecl onNetworkStatusChanged(int status) override;
    virtual void __cdecl onUserInfoUpdated(const char* json) override;
    virtual void __cdecl onPayViewVisible(bool visible) override;
    virtual void __cdecl onProductInfoUpdated(const char* json) override;

    // 辅助函数
    void SetUserData(void* userData);
    void* GetUserData() const;

    // 创建实例的工厂函数
    static MPayDelegate* Create(void* userData = nullptr);
    static void Destroy(MPayDelegate* delegate);
};