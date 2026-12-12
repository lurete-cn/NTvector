// _websocket.cpp
#include <Python.h>
#include <string>
#include <cstring>
#include <memory>
#include "WebSockeVirtualWrapper.h"
#include "engine_wrapper.h"
#include "ErrorPython.h"

class EventWebSocketWrapper {
public:
    int _EventID;
	void onDataReceived(const std::string& content, size_t) {
		Logger::getInstance().log(LOG_INFO, "WebSocketMessage: ", content);
		Logger::getInstance().log(LOG_INFO, "_websocket python event wrapper: on_message");
		PythonEventEngine e;
		e.trigger("websocket_message", _EventID, content);
	}
	void onConnection(bool connected) {
		Logger::getInstance().log(LOG_INFO, "_websocket python event wrapper: on_connection");
		PythonEventEngine e;
		e.trigger("websocket_connection", _EventID, connected);
	}
private:
};


// 前置声明
static void WebSocket_dealloc(PyObject* self);
static PyObject* WebSocket_new(PyTypeObject* type, PyObject* args, PyObject* kwds);
static int WebSocket_init(PyObject* self, PyObject* args, PyObject* kwds);
static PyObject* WebSocket_connect(PyObject* self, PyObject* args);
static PyObject* WebSocket_send(PyObject* self, PyObject* args);
static PyObject* WebSocket_close(PyObject* self, PyObject* args);
static PyObject* WebSocket_get_id(PyObject* self, void* closure);

// 客户端状态存储在 self 中，无需全局 map 和 mutex
static int g_next_id = 1000;
static int _self_event_id = 0;
PythonEventEngine g_event_engine;

// 生成唯一 ID
static int generate_id() {
    return g_next_id++;
}

// WebSocket 包装结构，直接存储 WebSocketClient 指针
typedef struct {
    PyObject_HEAD
        int id;
    char* ip;
    int port;
    char* path;
    // 将 WebSocketClient 保存在对象中，避免使用全局 map
    WebSocketClient* ws_client;  // 存储客户端实例
    EventWebSocketWrapper* ws_event_wrapper;  // 存储客户端事件包装器
} WebSocketObject;


// 类型对象
static PyMethodDef WebSocket_methods[] = {
    {"connect", (PyCFunction)WebSocket_connect, METH_VARARGS, "Connect to server"},
    {"send", (PyCFunction)WebSocket_send, METH_VARARGS, "Send data"},
    {"close", (PyCFunction)WebSocket_close, METH_VARARGS, "Close connection"},
    {NULL, NULL, 0, NULL}
};

// 属性定义
static PyGetSetDef WebSocket_getsetters[] = {
    {(char*)"event_id", (getter)WebSocket_get_id, NULL, (char*)"Event ID", NULL},
    {NULL}
};

// PyTypeObject (Python 3) - fields are assigned in PyInit__websocket to avoid
// depending on the exact 3.12 struct layout.
static PyTypeObject WebSocketType = { PyVarObject_HEAD_INIT(NULL, 0) };

// 析构函数，释放 self 中的 WebSocketClient
static void WebSocket_dealloc(PyObject* self) {
    WebSocketObject* ws_obj = (WebSocketObject*)self;

    // 释放 WebSocketClient 实例
    if (ws_obj->ws_client) {
        delete ws_obj->ws_client;
        ws_obj->ws_client = nullptr;
    }

    // 释放字符串资源
    if (ws_obj->ip) {
        free(ws_obj->ip);
        ws_obj->ip = NULL;
    }
    if (ws_obj->path) {
        free(ws_obj->path);
        ws_obj->path = NULL;
    }

    // 释放 Python 对象自身
    Py_TYPE(self)->tp_free(self);
}

// 构造函数
static PyObject* WebSocket_new(PyTypeObject* type, PyObject* args, PyObject* kwds) {
    WebSocketObject* self = (WebSocketObject*)type->tp_alloc(type, 0);
    if (self) {
        self->id = 0;
        self->ip = NULL;
        self->port = 0;
        self->path = NULL;
        self->ws_client = nullptr;  // 初始化客户端指针
        self->ws_event_wrapper = nullptr;  // 初始化事件包装器指针
    }
    return (PyObject*)self;
}

// 初始化函数，将 WebSocketClient 保存在 self 中
static int WebSocket_init(PyObject* self, PyObject* args, PyObject* kwds) {
    WebSocketObject* ws_obj = (WebSocketObject*)self;
    const char* ip = NULL;
    int port = 0;
    const char* path = NULL;

    // 解析参数
    if (!PyArg_ParseTuple(args, "sis", &ip, &port, &path)) {
        PyErr_SetString(PyExc_TypeError, "Expected: (str ip, int port, str path)");
        return -1;
    }

    // 设置对象属性
    ws_obj->ip = strdup(ip);
    ws_obj->port = port;
    ws_obj->path = strdup(path);
    ws_obj->id = generate_id();

    // 创建 WebSocketClient 并存储到 self 中
    ws_obj->ws_client = new WebSocketClient(ip, port, "Minecraft-Bedrock", path);
    ws_obj->ws_event_wrapper = new EventWebSocketWrapper()
    ;
    ws_obj->ws_event_wrapper->_EventID = ws_obj->id;

    return 0;
}

// 连接方法，确保回调类型匹配
static PyObject* WebSocket_connect(PyObject* self, PyObject* args) {  
   WebSocketObject* ws_obj = (WebSocketObject*)self;  

   // 解析可选参数
   if (!PyArg_ParseTuple(args, "")) {  
       return NULL;  
   }  

   // 检查客户端是否存在
   if (!ws_obj->ws_client || !(ws_obj->ws_client)) {  
       SetApiError(ApiConnectionError, "WebSocket client not initialized");  
       return NULL;  
   }  

   // 使用 lambda 包装 std::bind 以匹配回调类型
   auto onDataReceivedWrapper = [wrapper = ws_obj->ws_event_wrapper](const std::string& content, size_t size) {  
       wrapper->onDataReceived(content, size);  
   };  

   (ws_obj->ws_client)->connect(  
       onDataReceivedWrapper,  
       std::bind(&EventWebSocketWrapper::onConnection, ws_obj->ws_event_wrapper, std::placeholders::_1)  
   );  

   // 返回 0，对应 Python 的 False
   return PyBool_FromLong(0);  
}

// 发送方法，使用 self 中的客户端
static PyObject* WebSocket_send(PyObject* self, PyObject* args) {
    WebSocketObject* ws_obj = (WebSocketObject*)self;
    const char* data = NULL;
    int len = 0;

    // 解析参数
    if (!PyArg_ParseTuple(args, "s#", &data, &len)) {
        return NULL;
    }

    // 检查客户端是否存在
    if (!ws_obj->ws_client || !(ws_obj->ws_client)) {
        SetApiError(ApiConnectionError, "WebSocket client not found");
        return NULL;
    }

    // 发送数据
    bool result = (ws_obj->ws_client)->sendData(std::string(data, len));
    return PyBool_FromLong(result ? 1 : 0);
}

// 关闭方法，使用 self 中的客户端
static PyObject* WebSocket_close(PyObject* self, PyObject* args) {
    WebSocketObject* ws_obj = (WebSocketObject*)self;

    // 解析可选参数
    if (!PyArg_ParseTuple(args, "")) {
        return NULL;
    }

    // 关闭连接
    if (ws_obj->ws_client && (ws_obj->ws_client)) {
        (ws_obj->ws_client)->disconnect();
    }

    Py_RETURN_NONE;
}

// 获取 event_id 属性
static PyObject* WebSocket_get_id(PyObject* self, void* closure) {
    WebSocketObject* ws_obj = (WebSocketObject*)self;
    return PyLong_FromLong(ws_obj->id);
}

// 模块级方法：get_websocket
static PyObject* get_websocket(PyObject* self, PyObject* args) {

    //std::unique_ptr<WebSocketClient> wsc = std::make_unique<WebSocketClient>("45.253.177.75", 8899, "Minecraft-Bedrock", "/4034328500471339769/2881323365/1MYbM/W6znswDilR/8NBNA==/lqb546Yzvm5HL93jAL3BZw==");
    //wsc->connect();
    //cin.get();

    const char* ip = NULL;
    int port = 0;
    const char* path = NULL;

    if (!PyArg_ParseTuple(args, "sis", &ip, &port, &path)) {
        return NULL;
    }

    PyObject* arg_tuple = Py_BuildValue("(sis)", ip, port, path);
    PyObject* obj = PyObject_CallObject((PyObject*)&WebSocketType, arg_tuple);
    Py_DECREF(arg_tuple);

    return obj;
}

// 模块级方法：delete，销毁 self 中的客户端
static PyObject* delete_websocket(PyObject* self, PyObject* args) {
    PyObject* obj = NULL;

    if (!PyArg_ParseTuple(args, "O", &obj)) {
        return NULL;
    }

    // 检查参数
    if (!PyObject_TypeCheck(obj, &WebSocketType)) {
        PyErr_SetString(PyExc_TypeError, "Expected WebSocket object");
        return NULL;
    }

    WebSocketObject* ws_obj = (WebSocketObject*)obj;

    // 释放客户端实例
    if (ws_obj->ws_client) {
        delete ws_obj->ws_client;
        ws_obj->ws_client = nullptr;
    }
    if (ws_obj->ws_event_wrapper) {
        delete ws_obj->ws_event_wrapper;
        ws_obj->ws_event_wrapper = nullptr;
    }

    Py_RETURN_NONE;
}

// 模块方法表
static PyMethodDef ModuleMethods[] = {
    {"get_websocket", get_websocket, METH_VARARGS, "Create WebSocket"},
    {"delete", delete_websocket, METH_VARARGS, "Delete WebSocket"},
    {NULL, NULL, 0, NULL}
};

// Module init (Python 3)
static struct PyModuleDef _websocket_module = { PyModuleDef_HEAD_INIT, "_websocket", NULL, -1, ModuleMethods };
PyMODINIT_FUNC PyInit__websocket(void) {
    WebSocketType.tp_name = "_websocket.WebSocket";
    WebSocketType.tp_basicsize = sizeof(WebSocketObject);
    WebSocketType.tp_dealloc = (destructor)WebSocket_dealloc;
    WebSocketType.tp_flags = Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE;
    WebSocketType.tp_doc = "WebSocket client";
    WebSocketType.tp_methods = WebSocket_methods;
    WebSocketType.tp_getset = WebSocket_getsetters;
    WebSocketType.tp_init = (initproc)WebSocket_init;
    WebSocketType.tp_new = WebSocket_new;
    if (PyType_Ready(&WebSocketType) < 0) {
        return NULL;
    }
    PyObject* module = PyModule_Create(&_websocket_module);
    if (!module) {
        return NULL;
    }
    Py_INCREF(&WebSocketType);
    PyModule_AddObject(module, "WebSocket", (PyObject*)&WebSocketType);
    return module;
}
