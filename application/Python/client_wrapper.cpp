#include "client_wrapper.h"
#include "LoginSession.h"
#include "LoginAuth.h"
#include "ConfigLoader.h"
#include "ErrorPython.h"
#include <Python.h>
#include <stdlib.h>
#include <string.h>


// 2. 创建客户端实例
static PyObject*
raknet_get_client(PyObject* self, PyObject* args)
{
    // 分配 C++ 对象
    ClientInstance* inst = new ClientInstance();
    if (!inst) {
        PyErr_SetString(PyExc_MemoryError, "Failed to allocate RakNet instance");
        return NULL;
    }

    // 将 C++ 指针封装为 Python capsule 返回
    return PyCapsule_New(inst, "client", NULL);
}
/*
// 3. 获取属性，以 get_port_ip 为例
static PyObject*
raknet_get_port_ip(PyObject* self, PyObject* args)
{
    // 解析 Python 传入的客户端包装对象
    PyObject* py_inst;
    if (!PyArg_ParseTuple(args, "O", &py_inst)) {
        return NULL;
    }

    // 从 Python capsule 中获取 C++ 指针
    RakNetInstance* inst = (RakNetInstance*)PyCapsule_GetPointer(py_inst, "client");
    if (!inst) {
        PyErr_SetString(PyExc_ValueError, "Invalid RakNet instance");
        return NULL;
    }

    // 返回端口和 IP 组成的元组
    return Py_BuildValue("is", inst->port, inst->server_ip);
}
*/
/*
// 4. 设置属性，以 set_port_ip 为例
static PyObject*
raknet_set_port_ip(PyObject* self, PyObject* args)
{
    PyObject* py_inst;
    int port;
    char* server_ip;

    // 解析实例、端口和 IP 参数
    if (!PyArg_ParseTuple(args, "Ois", &py_inst, &port, &server_ip)) {
        return NULL;
    }

    // 获取 C++ 指针
    RakNetInstance* inst = (RakNetInstance*)PyCapsule_GetPointer(py_inst, "client");
    if (!inst) {
        PyErr_SetString(PyExc_ValueError, "Invalid RakNet instance");
        return NULL;
    }

    // 更新属性，注意字符串内存管理
    inst->port = port;
    free(inst->server_ip);          // 释放旧 IP
    inst->server_ip = strdup(server_ip);  // 复制新 IP

    Py_RETURN_NONE;
}
*/
/*
// 5. 销毁实例
static PyObject*
raknet_delete(PyObject* self, PyObject* args)
{
    PyObject* py_inst;
    if (!PyArg_ParseTuple(args, "O", &py_inst)) {
        return NULL;
    }

    // 获取 C++ 指针
    RakNetInstance* inst = (RakNetInstance*)PyCapsule_GetPointer(py_inst, "client");
    if (!inst) {
        PyErr_SetString(PyExc_ValueError, "Invalid RakNet instance");
        return NULL;
    }

    // 释放 C++ 对象内部资源
    free(inst->server_ip);
    // 释放结构体本身
    free(inst);

    // 清空 capsule 指针，避免重复释放
    PyCapsule_SetPointer(py_inst, NULL);

    Py_RETURN_NONE;
}
*/

static PyObject*
disconnect(PyObject* self, PyObject* args)
{
    PyObject* py_inst;

    // 解析客户端实例
    if (!PyArg_ParseTuple(args, "O", &py_inst)) {
        return NULL;
    }

    // 获取 C++ 指针
    ClientInstance* inst = (ClientInstance*)PyCapsule_GetPointer(py_inst, "client");
    if (!inst) {
        PyErr_SetString(PyExc_ValueError, "Invalid RakNet instance");
        return NULL;
    }
    inst->disconnect();

    Py_RETURN_NONE;
}
static PyObject*
startUp(PyObject* self, PyObject* args)
{
    PyObject* py_inst;
    char* MD5Token;
    Py_ssize_t length;
    char* DisplayName;
    char* UserID;
    char* EngineVersion;
    char* PatchVersion;
    char* AuthServerUrl;
    char* NeteaseServerID;
    char* ServerIP;
    int port;
    if (!PyArg_ParseTuple(args, "Oy#sssssssi", &py_inst, &MD5Token, &length,
        &DisplayName, &UserID, &EngineVersion, &PatchVersion,
        &AuthServerUrl, &ServerIP, &NeteaseServerID, &port)) {
        return NULL;
    }

    ChainPair Pair;
    Pair.AuthServerUrl = AuthServerUrl;
    Pair.DisplayName = DisplayName;
    Pair.EngineVersion = EngineVersion;
    Pair.PatchVersion = PatchVersion;
    Pair.MD5Token = std::string(MD5Token, 16);
    Pair.UserID = UserID;
    Pair.NeteaseServerID = NeteaseServerID;

    ClientInstance* inst = (ClientInstance*)PyCapsule_GetPointer(py_inst, "client");
    if (!inst) {
        PyErr_SetString(PyExc_ValueError, "Invalid Client instance");
        return NULL;
    }

    // 先登录，再使用登录会话启动客户端
    LoginSession session = LoginAuth::Login(Pair, ConfigLoader::SkinData);
    if (!session.valid()) {
        SetApiError(ApiClientError, "Login failed");
        return NULL;
    }
    inst->startUp(std::move(session), ServerIP, port);

    Py_RETURN_NONE;
}
static PyObject*
client_delete(PyObject* self, PyObject* args)
{
    PyObject* py_inst;
    if (!PyArg_ParseTuple(args, "O", &py_inst)) {
        return NULL;
    }

    // 获取 C++ 指针
    ClientInstance* inst = (ClientInstance*)PyCapsule_GetPointer(py_inst, "client");
    if (!inst) {
        PyErr_SetString(PyExc_ValueError, "Invalid RakNet instance");
        return NULL;
    }
    inst->disconnect();
    free(inst);

    // 清空 capsule 指针，避免重复释放
    PyCapsule_SetPointer(py_inst, NULL);

    Py_RETURN_NONE;
}

// 6. 将 Python 方法名映射到 C++ 函数
static PyMethodDef RakNetMethods[] = {
    {"get_client",  raknet_get_client, METH_NOARGS, "Create a new Client instance"},
    {"startUp", startUp, METH_VARARGS, ""},
    {"disconnect", disconnect, METH_VARARGS, ""},
    {"delete",      client_delete,      METH_VARARGS, "Destroy Client instance"},
    {NULL, NULL, 0, NULL}  // 方法表结束标记
};

// Module init (Python 3) - this whole file is dead code (never registered),
// kept only so it still compiles. The live _client lives in engine.cpp.
static struct PyModuleDef _client_module = { PyModuleDef_HEAD_INIT, "_client", NULL, -1, RakNetMethods };
static PyObject* _initclient(void)
{
    return PyModule_Create(&_client_module);
}
