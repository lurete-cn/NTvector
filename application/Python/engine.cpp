// engine.cpp
#include <Python.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "Logger.h"
#include "StringSplitUtils.h"
#include "ConnectInstance.h"
#include "PacketCommon.h"
#include "ClientInstance.h"
#include "ConfigLoader.h"
#include "VectorUI.h"
#include "Py3Compat.h"
#include "InventoryTransaction.h"
#include "ContainerOpen.h"
#include "InventoryContent.h"
#include "BlockActorData.h"
#include "BlockDataStore.h"
#include "SubChunkClient.h"
#include "ErrorPython.h"
#include <json/json.h>
#include <map>
#include <cstdint>
#include <string_view>

extern ClientInstance* g_client_instance;

#ifdef Linker_NtUniSdk
#include "NtUniSdkBase.h"
#include "MPayDelegate.h"

extern NtUniSDK::INtUniSdkGamerInterface* ctx;
std::string str;
#endif // !Linker_NtUniSdk
// 事件处理器结构
typedef struct {
    PyObject* callback;
    char* event_name;
    intptr_t callback_id;  // 回调函数的唯一 ID，使用内存地址
    bool is_kernel_event; // 是否为内核事件，用于区分清理范围
} EventHandler;

// 全局事件处理器数组
static EventHandler* event_handlers = NULL;
static int handler_count = 0;
static int handler_capacity = 0;

// 判断两个可调用对象是否相同
static bool are_callables_equal(PyObject* callback1, PyObject* callback2) {
    // 1. 先比较对象指针
    if (callback1 == callback2) {
        return true;
    }

    // 2. 比较函数名称和代码信息
    if (PyFunction_Check(callback1) && PyFunction_Check(callback2)) {
        // 获取函数名
        PyObject* name1 = PyObject_GetAttrString(callback1, "__name__");
        PyObject* name2 = PyObject_GetAttrString(callback2, "__name__");

        // 获取代码对象
        PyObject* code1 = PyObject_GetAttrString(callback1, "__code__");
        PyObject* code2 = PyObject_GetAttrString(callback2, "__code__");

        bool equal = false;
        if (name1 && name2 && code1 && code2) {
            // 比较函数名
            if (PyObject_RichCompareBool(name1, name2, Py_EQ) == 1) {
                // 比较代码所在文件名和首行行号
                PyObject* filename1 = PyObject_GetAttrString(code1, "co_filename");
                PyObject* filename2 = PyObject_GetAttrString(code2, "co_filename");
                PyObject* firstlineno1 = PyObject_GetAttrString(code1, "co_firstlineno");
                PyObject* firstlineno2 = PyObject_GetAttrString(code2, "co_firstlineno");

                if (filename1 && filename2 && firstlineno1 && firstlineno2) {
                    equal = (PyObject_RichCompareBool(filename1, filename2, Py_EQ) == 1) &&
                        (PyObject_RichCompareBool(firstlineno1, firstlineno2, Py_EQ) == 1);
                }

                Py_XDECREF(filename1);
                Py_XDECREF(filename2);
                Py_XDECREF(firstlineno1);
                Py_XDECREF(firstlineno2);
            }
        }

        Py_XDECREF(name1);
        Py_XDECREF(name2);
        Py_XDECREF(code1);
        Py_XDECREF(code2);

        return equal;
    }

    return false;
}

// 使用回调对象的内存地址作为唯一标识
static intptr_t get_callback_id(PyObject* callback) {
    return reinterpret_cast<intptr_t>(callback);
}

// 检查回调是否至少声明了一个参数
static int check_function_accepts_args(PyObject* callback) {
    PyObject* func_code = PyObject_GetAttrString(callback, "__code__");
    if (!func_code) {
        return 0;
    }

    PyObject* co_argcount = PyObject_GetAttrString(func_code, "co_argcount");
    if (!co_argcount) {
        Py_DECREF(func_code);
        return 0;
    }

    int argcount = PyLong_AsLong(co_argcount);
    Py_DECREF(co_argcount);
    Py_DECREF(func_code);

    return argcount >= 1;
}

// 注册用户事件，允许同一事件关联多个回调
static PyObject* engine_register(PyObject* self, PyObject* args) {
    PyObject* callback;
    char* event_name;

    // 解析回调对象和事件名称
    if (!PyArg_ParseTuple(args, "Os", &callback, &event_name)) {
        return NULL;
    }

    // 检查第一个参数是否可调用
    if (!PyCallable_Check(callback)) {
        PyErr_SetString(PyExc_TypeError, "The first argument must be a callable object");
        return NULL;
    }

    // 检查回调是否至少声明了一个参数
    if (!check_function_accepts_args(callback)) {
        PyErr_SetString(PyExc_TypeError, "The registered function must accept at least one argument.");
        return NULL;
    }

    // 检查相同事件是否已注册相同回调
    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0) {
            if (are_callables_equal(callback, event_handlers[i].callback)) {
                // 同一事件已有该回调，替换旧注册项
                Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] Info: The same callback function has already been registered to the event '" + event_name + "', perform overwrite operation");

                // 释放旧资源
                Py_DECREF(event_handlers[i].callback);
                free(event_handlers[i].event_name);

                // 增加新回调的引用计数
                Py_INCREF(callback);

                // 更新事件处理器
                event_handlers[i].callback = callback;
                event_handlers[i].event_name = strdup(event_name);
                event_handlers[i].callback_id = get_callback_id(callback);

                if (!event_handlers[i].event_name) {
                    Py_DECREF(callback);
                    PyErr_NoMemory();
                    return NULL;
                }

                PyObject* repr_str = PyObject_Repr(callback);
                std::string c_str = repr_str ? (PyUnicode_AsUTF8(repr_str) ? PyUnicode_AsUTF8(repr_str) : "") : "";
                // 回调对象的字符串表示，例如：
                // <common.system.eventHandler.EventHandler object at 0x12345678>
                Py_DECREF(repr_str);
                Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] RegisterEngineHandler: Minecraft:Engine:" + event_name +
                    " "+c_str+" (Coverage)");
                Logger::getInstance().log(LOG_WARN, std::string() + " *********************** register_event_id ************************ BusID: 0, EventID: " +
                    std::to_string(i + 1) + " (Overwrite update)");

                Py_RETURN_NONE;
            }
        }
    }

    // 增加引用计数，防止回调被回收
    Py_INCREF(callback);

    // 扩容事件处理器数组
    if (handler_count >= handler_capacity) {
        int new_capacity = handler_capacity == 0 ? 10 : handler_capacity * 2;
        EventHandler* new_handlers = (EventHandler*)realloc(event_handlers,
            new_capacity * sizeof(EventHandler));
        if (!new_handlers) {
            Py_DECREF(callback);
            PyErr_NoMemory();
            return NULL;
        }
        event_handlers = new_handlers;
        handler_capacity = new_capacity;
    }

    // 存储事件处理器
    event_handlers[handler_count].callback = callback;
    event_handlers[handler_count].event_name = strdup(event_name);
    event_handlers[handler_count].callback_id = get_callback_id(callback);

    if (!event_handlers[handler_count].event_name) {
        Py_DECREF(callback);
        PyErr_NoMemory();
        return NULL;
    }

    int new_handler_index = handler_count;
    handler_count++;

    // 统计该事件注册的回调数量
    int event_handler_count = 0;
    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0) {
            event_handler_count++;
        }
    }

    PyObject* repr_str = PyObject_Repr(callback);
    std::string c_str = repr_str ? (PyUnicode_AsUTF8(repr_str) ? PyUnicode_AsUTF8(repr_str) : "") : "";
    // 回调对象的字符串表示，例如：
    // <common.system.eventHandler.EventHandler object at 0x12345678>
    Py_DECREF(repr_str);
    Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] RegisterEngineHandler: Minecraft:Engine:" + event_name +
        " "+c_str);
    Logger::getInstance().log(LOG_WARN, std::string() + " *********************** register_event_id ************************ BusID: 0, EventID: " +
        std::to_string(new_handler_index + 1) + ", EventHandlers: " + std::to_string(event_handler_count));

    Py_RETURN_NONE;
}
// 注册内核事件，允许同一事件关联多个回调
static PyObject* register_kernel_event(PyObject* self, PyObject* args) {
    PyObject* callback;
    char* event_name;

    // 解析回调对象和事件名称
    if (!PyArg_ParseTuple(args, "Os", &callback, &event_name)) {
        return NULL;
    }

    // 检查第一个参数是否可调用
    if (!PyCallable_Check(callback)) {
        PyErr_SetString(PyExc_TypeError, "The first argument must be a callable object");
        return NULL;
    }

    // 检查回调是否至少声明了一个参数
    if (!check_function_accepts_args(callback)) {
        PyErr_SetString(PyExc_TypeError, "The registered function must accept at least one argument.");
        return NULL;
    }

    // 检查相同事件是否已注册相同回调
    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0) {
            if (are_callables_equal(callback, event_handlers[i].callback)) {
                // 同一事件已有该回调，替换旧注册项
                Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] Info: The same callback function has already been registered to the event '" + event_name + "', perform overwrite operation");

                // 释放旧资源
                Py_DECREF(event_handlers[i].callback);
                free(event_handlers[i].event_name);

                // 增加新回调的引用计数
                Py_INCREF(callback);

                // 更新事件处理器
                event_handlers[i].callback = callback;
                event_handlers[i].event_name = strdup(event_name);
                event_handlers[i].callback_id = get_callback_id(callback);

                if (!event_handlers[i].event_name) {
                    Py_DECREF(callback);
                    PyErr_NoMemory();
                    return NULL;
                }

                PyObject* repr_str = PyObject_Repr(callback);
                std::string c_str = repr_str ? (PyUnicode_AsUTF8(repr_str) ? PyUnicode_AsUTF8(repr_str) : "") : "";
                // 回调对象的字符串表示，例如：
                // <common.system.eventHandler.EventHandler object at 0x12345678>
                Py_DECREF(repr_str);
                Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] RegisterEngineHandler: Minecraft:Engine:" + event_name +
                    " "+c_str+" (Coverage)");
                Logger::getInstance().log(LOG_WARN, std::string() + " *********************** register_event_id ************************ BusID: 0, EventID: " +
                    std::to_string(i + 1) + " (Overwrite update)");

                Py_RETURN_NONE;
            }
        }
    }

    // 增加引用计数，防止回调被回收
    Py_INCREF(callback);

    // 扩容事件处理器数组
    if (handler_count >= handler_capacity) {
        int new_capacity = handler_capacity == 0 ? 10 : handler_capacity * 2;
        EventHandler* new_handlers = (EventHandler*)realloc(event_handlers,
            new_capacity * sizeof(EventHandler));
        if (!new_handlers) {
            Py_DECREF(callback);
            PyErr_NoMemory();
            return NULL;
        }
        event_handlers = new_handlers;
        handler_capacity = new_capacity;
    }

    // 存储事件处理器
    event_handlers[handler_count].callback = callback;
    event_handlers[handler_count].event_name = strdup(event_name);
    event_handlers[handler_count].callback_id = get_callback_id(callback);
    event_handlers[handler_count].is_kernel_event = true; // 标记为内核事件

    if (!event_handlers[handler_count].event_name) {
        Py_DECREF(callback);
        PyErr_NoMemory();
        return NULL;
    }

    int new_handler_index = handler_count;
    handler_count++;

    // 统计该事件注册的回调数量
    int event_handler_count = 0;
    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0) {
            event_handler_count++;
        }
    }

    PyObject* repr_str = PyObject_Repr(callback);
    std::string c_str = repr_str ? (PyUnicode_AsUTF8(repr_str) ? PyUnicode_AsUTF8(repr_str) : "") : "";
    // 回调对象的字符串表示，例如：
    // <common.system.eventHandler.EventHandler object at 0x12345678>
    Py_DECREF(repr_str);
    Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] RegisterEngineHandler: Minecraft:Engine:" + event_name +
        " "+ c_str);
    Logger::getInstance().log(LOG_WARN, std::string() + " *********************** register_event_id ************************ BusID: 0, EventID: " +
        std::to_string(new_handler_index + 1) + ", EventHandlers: " + std::to_string(event_handler_count));

    Py_RETURN_NONE;
}

// 注销事件回调
static PyObject* engine_unregister(PyObject* self, PyObject* args) {
    PyObject* callback = NULL;
    char* event_name = NULL;

    // 解析事件名称和可选的回调对象
    if (!PyArg_ParseTuple(args, "s|O", &event_name, &callback)) {
        return NULL;
    }

    // 未提供回调时，删除该事件的所有处理器
    if (callback == NULL) {
        int removed_count = 0;

        for (int i = 0; i < handler_count; i++) {
            if (strcmp(event_handlers[i].event_name, event_name) == 0) {
                // 释放资源
                Py_DECREF(event_handlers[i].callback);
                free(event_handlers[i].event_name);

                // 将最后一个元素移到当前位置
                if (i < handler_count - 1) {
                    event_handlers[i] = event_handlers[handler_count - 1];
                }

                handler_count--;
                i--; // 重新检查当前位置，因为该位置已换入其他元素
                removed_count++;
            }
        }

        if (removed_count > 0) {
            Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] Success from events '" + event_name +
                "' Remove from " + std::to_string(removed_count) + " processor");
            Py_RETURN_TRUE;
        }
        else {
            Logger::getInstance().log(LOG_WARN, std::string() + "[Engine] Warning: Event '" + event_name +
                "' No processor found");
            Py_RETURN_FALSE;
        }
    }

    // 提供回调时，只删除匹配的处理器
    if (!PyCallable_Check(callback)) {
        PyErr_SetString(PyExc_TypeError, "The second argument must be a callable object");
        return NULL;
    }

    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0 &&
            are_callables_equal(callback, event_handlers[i].callback)) {

            PyObject* repr_str = PyObject_Repr(callback);
            std::string c_str = repr_str ? (PyUnicode_AsUTF8(repr_str) ? PyUnicode_AsUTF8(repr_str) : "") : "";
            // 回调对象的字符串表示，例如：
            // <common.system.eventHandler.EventHandler object at 0x12345678>
            Py_DECREF(repr_str);
            // 记录日志
            Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] UnregisterEngineHandler: Minecraft:Engine:" + event_name +
                " "+ c_str);

            // 释放资源
            Py_DECREF(event_handlers[i].callback);
            free(event_handlers[i].event_name);

            // 将最后一个元素移到当前位置
            if (i < handler_count - 1) {
                event_handlers[i] = event_handlers[handler_count - 1];
            }

            handler_count--;

            Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] Success from events '" + event_name + "' Remove the specified processor");
            Py_RETURN_TRUE;
        }
    }

    Logger::getInstance().log(LOG_WARN, std::string() + "[Engine] Warning: Not in event '" + event_name +
        "' Find the specified processor");
    Py_RETURN_FALSE;
}
/*
// 取消事件回调注册
static PyObject* engine_unregister(PyObject* self, PyObject* args) {
    PyObject* callback;
    char* event_name;

    if (!PyArg_ParseTuple(args, "Os", &callback, &event_name)) {
        Py_RETURN_NONE;
    }

    int found_index = -1;
    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0) {
            if (are_callables_equal(callback, event_handlers[i].callback)) {
                found_index = i;
                break;
            }
        }
    }

    if (found_index != -1) {
        // 找到匹配的事件处理器并将其移除
        Py_DECREF(event_handlers[found_index].callback);
        free(event_handlers[found_index].event_name);

        // 将后续元素前移
        for (int i = found_index; i < handler_count - 1; i++) {
            event_handlers[i] = event_handlers[i + 1];
        }

        handler_count--;

        Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] Unregister Event: " + event_name +
            ", Number of remaining handlers: " + std::to_string(handler_count));
    }
    else {
        Logger::getInstance().log(LOG_WARN, std::string() + "[Engine] Warning: No event handler found to unregister '" + event_name + "'");
    }

    Py_RETURN_NONE;
}
*/
// 检查事件回调是否已注册
static PyObject* engine_is_registered(PyObject* self, PyObject* args) {
    PyObject* callback;
    char* event_name;

    if (!PyArg_ParseTuple(args, "Os", &callback, &event_name)) {
        return NULL;
    }

    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0) {
            if (are_callables_equal(callback, event_handlers[i].callback)) {
                Py_RETURN_TRUE;
            }
        }
    }

    Py_RETURN_FALSE;
}

// 获取指定事件注册的回调数量
static PyObject* engine_get_event_handler_count(PyObject* self, PyObject* args) {
    char* event_name;

    if (!PyArg_ParseTuple(args, "s", &event_name)) {
        return NULL;
    }

    int count = 0;
    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0) {
            count++;
        }
    }

    return PyLong_FromLong(count);
}

// 供 C++ 调用的事件触发函数
namespace {
// Counts every event dispatch as an in-flight task so VectorUI can tell
// Idle / Busy / Portal apart; also flags chat activity for the third state.
struct UiTaskScope {
    UiTaskScope() { VectorUI::TaskBegin(); }
    ~UiTaskScope() { VectorUI::TaskEnd(); }
};
} // namespace

void trigger_event(const char* event_name, PyObject* args_array) {
    UiTaskScope uiTaskScope;
    if (event_name && strcmp(event_name, "on_text") == 0) VectorUI::NotifyChat();
    Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] do cpp Engine Wrapper Event: " + event_name);
    //PyGILState_STATE oldstate = PyGILState_Ensure();
    if (!event_handlers || !args_array) return;

    // 确保 args_array 是列表或元组
    if (!PyList_Check(args_array) && !PyTuple_Check(args_array)) {
        Logger::getInstance().log(LOG_ERROR, "[Engine] The parameter must be a list or a tuple");
        return;
    }

    int triggered_count = 0;
    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0) {
            // 将参数数组作为一个元组元素传给回调
            PyObject* arg_tuple = PyTuple_New(1);
            Py_INCREF(args_array); // 增加引用计数
            PyTuple_SetItem(arg_tuple, 0, args_array);
            PyObject* result;
            try {
                result = PyObject_CallObject(event_handlers[i].callback, arg_tuple);
                Py_DECREF(arg_tuple);

                if (result == NULL) {
                    PyErr_Print(); // 打印 Python 异常
                }
                else {
                    Py_DECREF(result);
                }
            }
            catch (...) {
                Logger::getInstance().log(LOG_ERROR, "python call object error.");
                PyErr_Print(); // 打印 Python 异常
            }
            triggered_count++;
        }
    }

    if (triggered_count > 0) {
        Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] Event Triggered: " + event_name +
            ", Number of remaining handlers: " + std::to_string(triggered_count));
    }
    else {
        Logger::getInstance().log(LOG_WARN, std::string() + "[Engine] Warning: Event '" + event_name + "' has no registered handler");
    }

    //PyGILState_Release(oldstate);
}

// 通过可变参数构建列表并触发事件
void trigger_event_with_args(const char* event_name, int arg_count, ...) {
    if (!event_handlers) return;

    PyGILState_STATE gstate = PyGILState_Ensure();

    // 创建参数列表
    PyObject* args_list = PyList_New(arg_count);
    if (!args_list) {
        PyGILState_Release(gstate);
        return;
    }

    va_list vl;
    va_start(vl, arg_count);

    for (int i = 0; i < arg_count; i++) {
        PyObject* arg = va_arg(vl, PyObject*);
        Py_INCREF(arg); // 增加引用计数
        PyList_SetItem(args_list, i, arg);
    }

    va_end(vl);

    // 触发事件
    int triggered_count = 0;
    for (int i = 0; i < handler_count; i++) {
        if (strcmp(event_handlers[i].event_name, event_name) == 0) {
            PyObject* arg_tuple = PyTuple_New(1);
            if (arg_tuple) {
                Py_INCREF(args_list);
                PyTuple_SetItem(arg_tuple, 0, args_list);

                PyObject* result = PyObject_CallObject(event_handlers[i].callback, arg_tuple);
                Py_DECREF(arg_tuple);

                if (result == NULL) {
                    PyErr_Print();
                }
                else {
                    Py_DECREF(result);
                }

                triggered_count++;
            }
        }
    }

    Py_DECREF(args_list);
    PyGILState_Release(gstate);

    Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] Unregister Event: " + event_name +
        ", Number of remaining handlers: " + std::to_string(triggered_count));
}

// 供 Python 调用的事件触发函数
static PyObject* engine_trigger(PyObject* self, PyObject* args) {
    char* event_name;
    PyObject* args_array = NULL;

    if (!PyArg_ParseTuple(args, "s|O", &event_name, &args_array)) {
        return NULL;
    }

    if (args_array == NULL) {
        // 用户未提供参数时创建空列表
        args_array = PyList_New(0);
    }
    else if (!PyList_Check(args_array) && !PyTuple_Check(args_array)) {
        // 将其他参数类型包装为列表
        PyObject* temp = args_array;
        args_array = PyList_New(1);
        if (args_array) {
            Py_INCREF(temp);
            PyList_SetItem(args_array, 0, temp);
        }
    }
    else {
        Py_INCREF(args_array);
    }

    if (args_array) {
        trigger_event(event_name, args_array);
        Py_DECREF(args_array);
    }

    Py_RETURN_NONE;
}

// 获取已注册事件处理器的总数
static PyObject* engine_get_handler_count(PyObject* self, PyObject* args) {
    return PyLong_FromLong(handler_count);
}

// 清理所有事件处理器，释放持有的资源
static PyObject* engine_cleanup(PyObject* self, PyObject* args) {
    for (int i = 0; i < handler_count; i++) {
        Py_DECREF(event_handlers[i].callback);
        free(event_handlers[i].event_name);
    }
    free(event_handlers);
    event_handlers = NULL;
    handler_count = 0;
    handler_capacity = 0;

    Logger::getInstance().log(LOG_INFO, "Clear all event handlers.");
    Py_RETURN_NONE;
}
// 清理用户事件处理器，保留内核事件
static PyObject* engine_user_cleanup(PyObject* self, PyObject* args) {
    // 1. 空数组保护
    if (event_handlers == NULL || handler_count == 0) {
        Logger::getInstance().log(LOG_INFO, "No user event handlers to clear.");
        Py_RETURN_NONE;
    }

    // 2. 释放用户事件资源，并将保留项向前压紧
    int new_count = 0; // 记录保留的内核事件数量
    for (int i = 0; i < handler_count; i++) {
        if (!event_handlers[i].is_kernel_event) {
            // 释放用户事件资源
            if (event_handlers[i].callback != NULL) {
                Py_DECREF(event_handlers[i].callback);
                event_handlers[i].callback = NULL;
            }
            if (event_handlers[i].event_name != NULL) {
                free(event_handlers[i].event_name);
                event_handlers[i].event_name = NULL;
            }
        }
        else {
            // 将内核事件前移以填补空位
            event_handlers[new_count] = event_handlers[i];
            new_count++;
        }
    }

    // 3. 更新有效元素数量
    handler_count = new_count;

    Logger::getInstance().logv(LOG_INFO, "Clear all user event handlers, total remaining handlers: %d", handler_count);
    Py_RETURN_NONE;
}
// 清理内核事件处理器，保留用户事件
static PyObject* engine_kernel_cleanup(PyObject* self, PyObject* args) {
    // 1. 空数组保护
    if (event_handlers == NULL || handler_count == 0) {
        Logger::getInstance().log(LOG_INFO, "No kernel event handlers to clear.");
        Py_RETURN_NONE;
    }

    // 2. 释放内核事件资源，并将保留项向前压紧
    int new_count = 0; // 记录保留的用户事件数量
    for (int i = 0; i < handler_count; i++) {
        if (event_handlers[i].is_kernel_event) {
            // 释放内核事件资源
            if (event_handlers[i].callback != NULL) {
                Py_DECREF(event_handlers[i].callback);
                event_handlers[i].callback = NULL;
            }
            if (event_handlers[i].event_name != NULL) {
                free(event_handlers[i].event_name);
                event_handlers[i].event_name = NULL;
            }
        }
        else {
            // 将用户事件前移以填补空位
            event_handlers[new_count] = event_handlers[i];
            new_count++;
        }
    }

    // 3. 更新有效元素数量
    handler_count = new_count;

    Logger::getInstance().logv(LOG_INFO, "Clear all kernel event handlers, total remaining handlers: %d", handler_count);
    Py_RETURN_NONE;
}

// 获取所有注册事件的信息，用于调试
static PyObject* engine_get_events_info(PyObject* self, PyObject* args) {
    PyObject* result_dict = PyDict_New();

    for (int i = 0; i < handler_count; i++) {
        PyObject* event_name = PyTextFromUtf8(event_handlers[i].event_name);
        PyObject* callback_id = PyLong_FromLongLong(static_cast<long long>(event_handlers[i].callback_id));

        // 将回调 ID 加入对应事件的处理器列表
        PyObject* handler_list = PyDict_GetItem(result_dict, event_name);
        if (!handler_list) {
            handler_list = PyList_New(0);
            PyDict_SetItem(result_dict, event_name, handler_list);
            Py_DECREF(handler_list);
        }

        PyList_Append(handler_list, callback_id);
        Py_DECREF(callback_id);
        Py_DECREF(event_name);
    }

    return result_dict;
}

static PyObject* rpc(PyObject* self, PyObject* args) {
    char* data;
    Py_ssize_t length;
    if (!PyArg_ParseTuple(args, "y#", &data, &length))
        return NULL;
    PyRpc rpc{};
    rpc.Data = std::string(data, length);
    g_client_instance->getInstance()->WritePacket(rpc);
    Py_RETURN_NONE;
}
static PyObject* settingscommand(PyObject* self, PyObject* args) {
    char* data;
    Py_ssize_t length;
    // command text: Py3 's#' accepts str and yields UTF-8 (this fixes the GBK issue)
    if (!PyArg_ParseTuple(args, "s#", &data, &length))
        return NULL;
    SettingsCommand cmd{};
    cmd.command = std::string(data, length);
    g_client_instance->getInstance()->WritePacket(cmd);
    Py_RETURN_NONE;
}
static PyObject* get_mcp_load_config(PyObject* self, PyObject* args) {
    return PyBool_FromLong(ConfigLoader::use_mcp);
}

static PyObject* message(PyObject* self, PyObject* args) {
    char* name;
    char* msg;
    if (!PyArg_ParseTuple(args, "ss", &name, &msg))
        return NULL;
    VectorUI::NotifyChat();   // outgoing chat also drives the Portal state
    Text text{};
    text.Type = 1;
    text.SourceName = std::string(name);
    text.Message = std::string(msg);
    g_client_instance->getInstance()->WritePacket(text);
    Py_RETURN_NONE;
}
static PyObject* command(PyObject* self, PyObject* args) {
    char* name;
    if (!PyArg_ParseTuple(args, "s", &name))
        return NULL;
    std::string padding;
    padding = Easy::fillRandomBytes(padding, 16);
    CommandRequest cmd;
    cmd.SetRandomUUID(padding);
    cmd.SetCommand(name);
    g_client_instance->getInstance()->WritePacket(cmd);
    Py_RETURN_NONE;
}
static PyObject* command_guid(PyObject* self, PyObject* args) {
    char* name;
    char* guid;
    Py_ssize_t length;
    if (!PyArg_ParseTuple(args, "sy#", &name, &guid, &length))
        return NULL;
    std::string padding;
    CommandRequest cmd;
    cmd.SetRandomUUID(std::string(guid, length));
    cmd.SetCommand(name);
    g_client_instance->getInstance()->WritePacket(cmd);
    Py_RETURN_NONE;
}
static PyObject* send_binary(PyObject* self, PyObject* args) {
    char* data;
    Py_ssize_t length;
    if (!PyArg_ParseTuple(args, "y#", &data, &length))
        return NULL;
    std::string pack(data,length);
    g_client_instance->getInstance()->WritePacket(pack);
    Py_RETURN_NONE;
}

extern ConnectInstance* RakNet_connect;
static PyObject* do_login(PyObject* self, PyObject* args) {
    //NtUniSDK::SdkMgr

#ifdef Linker_NtUniSdk
    Logger::getInstance().log(LOG_INFO, "[UniSdk] do login.");
    NtUniSDK::INtUniSdkGamerInterface* ptr = *(NtUniSDK::INtUniSdkGamerInterface**)ctx;
    auto CallLoginFunction = reinterpret_cast<void(__stdcall*)(NtUniSDK::INtUniSdkGamerInterface*)>(ptr->func15);
    auto RunLoopFunc = reinterpret_cast<void(__stdcall*)(NtUniSDK::INtUniSdkGamerInterface*, float)>(ptr->func20);
    auto GetSauth = reinterpret_cast<char* (__stdcall*)(NtUniSDK::INtUniSdkGamerInterface*, const char*)>(ptr->func12);
    CallLoginFunction(ctx);
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        if (RunLoopFunc) {
            RunLoopFunc(ctx, 0.05f);
        }
        std::string dstr = (char*)GetSauth(ctx, "SAUTH_JSON");
        if (dstr != str) {
            str = dstr;
            break;
        }
    }

    std::cout << str << std::endl;
#endif // !Linker_NtUniSdk

    Py_RETURN_NONE;
}
// 执行系统命令
static PyObject* system_cmd(PyObject* self, PyObject* args) {
    char* message;

    // 解析参数
    if (!PyArg_ParseTuple(args, "s", &message)) {
        return NULL;
    }
    // 调用系统命令接口
    system(message);

    Py_RETURN_NONE;
}
static PyObject* exit_process(PyObject* self, PyObject* args) {
    // 1. 释放 Python 解释器资源
    Py_Finalize();
    // 2. 正常退出进程，EXIT_SUCCESS 为标准成功退出码
    exit(EXIT_SUCCESS);
    // exit 已终止进程，以下返回语句不会执行
    Py_RETURN_NONE;
}
static PyObject* get_server_ip(PyObject* self, PyObject* args) {
    return PyTextFromUtf8(Params::ServerIP.c_str());
}
static PyObject* get_server_port(PyObject* self, PyObject* args) {
    return PyLong_FromLong(Params::ServerPort);
}
static PyObject* get_server_sid(PyObject* self, PyObject* args) {
    return PyTextFromUtf8(Params::NeteaseServerID.c_str());
}
#define INT_TO_BOOL(x)  ((x) != 0 ? 1 : 0)
static std::string HexEncode(const std::vector<uint8_t>& data) {
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(data.size() * 2);
    for (uint8_t b : data) {
        out.push_back(hex[b >> 4]);
        out.push_back(hex[b & 0x0F]);
    }
    return out;
}

static void dict_set_item(PyObject* dict, const char* key, PyObject* value) {
    PyDict_SetItemString(dict, key, value);
    Py_DECREF(value);
}

// engine.openContainer(x, y, z)
// Sends an InventoryTransaction (use_item / click_block) to open the container
// at (x, y, z) and returns a dict:
//   { "x", "y", "z", "success",
//     "block_data": { "nbt": {...}, "nbt_len", "raw_nbt" } | None,
//     "container":  { "window_id", "window_type", "entity_unique_id",
//                     "slots": [ {network_id,count,metadata,block_runtime_id,has_stack_id,stack_id,extra_hex} ] } | None }
// Container contents arrive asynchronously (ContainerOpen 46 / InventoryContent 49)
// and are cached by BlockDataStore; register_protocol_event(46/49/56, cb, False)
// delivers the raw packet bytes to Python as they arrive.
static PyObject* open_container(PyObject* self, PyObject* args) {
    int x = 0, y = 0, z = 0;
    if (!PyArg_ParseTuple(args, "iii", &x, &y, &z)) {
        return NULL;
    }
    if (!g_client_instance || !g_client_instance->getInstance()) {
        SetApiError(ApiConnectionError, "client instance not ready");
        return NULL;
    }

    InventoryTransaction it;
    it.BlockPosition.x = x;
    it.BlockPosition.y = y;
    it.BlockPosition.z = z;
    it.BlockFace = 1;
    it.HotbarSlot = 0;
    LocalPlayer* lp = g_client_instance->getInstance()->getClientInstance()->getLocalPlayer();
    const LocalPlayerSnapshot player = lp ? lp->GetSnapshot() : LocalPlayerSnapshot{};
    if (!player.positionAvailable) {
        SetApiError(ApiConnectionError, "server-confirmed player position is not available");
        return NULL;
    }
    it.PlayerPosition = player.position;
    it.WorldPosition = Vec3{ (float)x + 0.5f, (float)y + 0.5f, (float)z + 0.5f };
    g_client_instance->getInstance()->WritePacket(it);

    PyObject* dict = PyDict_New();
    if (!dict) return NULL;
    dict_set_item(dict, "x", PyLong_FromLong(x));
    dict_set_item(dict, "y", PyLong_FromLong(y));
    dict_set_item(dict, "z", PyLong_FromLong(z));
    dict_set_item(dict, "success", PyBool_FromLong(1));

    // cached block entity data (sign text, command block command, ...)
    std::vector<uint8_t> rawNbt;
    std::map<std::string, std::string> fields;
    if (BlockDataStore::GetBlockActor(BlockPos{ x, y, z }, rawNbt, fields)) {
        PyObject* bd = PyDict_New();
        PyObject* nbt = PyDict_New();
        for (const auto& kv : fields) {
            dict_set_item(nbt, kv.first.c_str(), PyTextFromUtf8(kv.second.c_str()));
        }
        dict_set_item(bd, "nbt", nbt);
        dict_set_item(bd, "nbt_len", PyLong_FromLong((long)rawNbt.size()));
        dict_set_item(bd, "raw_nbt", PyTextFromUtf8(HexEncode(rawNbt).c_str()));
        dict_set_item(dict, "block_data", bd);
    } else {
        Py_INCREF(Py_None);
        dict_set_item(dict, "block_data", Py_None);
    }

    // cached container contents for this block (from a previous open)
    ContainerOpenInfo info;
    std::vector<SlotItem> slots;
    if (BlockDataStore::GetContainerAt(BlockPos{ x, y, z }, info, slots)) {
        PyObject* cont = PyDict_New();
        dict_set_item(cont, "window_id", PyLong_FromLong(info.WindowID));
        dict_set_item(cont, "window_type", PyLong_FromLong(info.WindowType));
        dict_set_item(cont, "entity_unique_id", PyLong_FromLongLong(info.EntityUniqueID));
        PyObject* slotList = PyList_New((Py_ssize_t)slots.size());
        for (size_t i = 0; i < slots.size(); ++i) {
            const SlotItem& s = slots[i];
            PyObject* sd = PyDict_New();
            dict_set_item(sd, "network_id", PyLong_FromLong(s.NetworkID));
            dict_set_item(sd, "count", PyLong_FromLong(s.Count));
            dict_set_item(sd, "metadata", PyLong_FromLong(s.Metadata));
            dict_set_item(sd, "block_runtime_id", PyLong_FromLong(s.BlockRuntimeID));
            dict_set_item(sd, "has_stack_id", PyBool_FromLong(s.HasStackID ? 1 : 0));
            dict_set_item(sd, "stack_id", PyLong_FromLong(s.StackID));
            dict_set_item(sd, "extra_hex", PyTextFromUtf8(HexEncode(s.Extra).c_str()));
            PyList_SetItem(slotList, (Py_ssize_t)i, sd);   // steals reference
        }
        dict_set_item(cont, "slots", slotList);
        dict_set_item(dict, "container", cont);
    } else {
        Py_INCREF(Py_None);
        dict_set_item(dict, "container", Py_None);
    }

    return dict;
}
static PyObject* command_update(PyObject* self, PyObject* args) {
    int x;
    int y;
    int z;
    int type;
    PyObject* keep_redstone;
    bool keep_redstone_;
    PyObject* co;
    bool co_;
    int tick;
    PyObject* sta_tick;
    bool sta_tick_;
    char* cmd;
    char* cName;
    if (!PyArg_ParseTuple(args, "iiiiOOiOss", &x, &y, &z, &type, &keep_redstone, &co, &tick, &sta_tick, &cmd, &cName)) {
        return NULL;
    }
    if (!PyBool_Check(keep_redstone)) {
        PyErr_SetString(PyExc_TypeError, "Expected a boolean argument (True/False)");
        return NULL; // 抛出类型错误并返回 NULL
    }
    keep_redstone_ = INT_TO_BOOL(PyObject_IsTrue(keep_redstone));
    if (!PyBool_Check(co)) {
        PyErr_SetString(PyExc_TypeError, "Expected a boolean argument (True/False)");
        return NULL; // 抛出类型错误并返回 NULL
    }
    co_ = INT_TO_BOOL(PyObject_IsTrue(co));
    if (!PyBool_Check(sta_tick)) {
        PyErr_SetString(PyExc_TypeError, "Expected a boolean argument (True/False)");
        return NULL; // 抛出类型错误并返回 NULL
    }
    sta_tick_ = INT_TO_BOOL(PyObject_IsTrue(sta_tick));
    CommandBlockUpdate cbu;
    BlockPos pos;
    pos.x = x;
    pos.y = y;
    pos.z = z;
    cbu.Block = true;
    cbu.Position = pos;
    cbu.Conditional = co_;
    cbu.ExecuteOnFirstTick = sta_tick_;
    cbu.Mode = type;
    cbu.Name = cName;
    cbu.Command = cmd;
    cbu.NeedsRedstone = keep_redstone_;
    cbu.ShouldTrackOutput = false;
    cbu.TickDelay = tick;

    // 通过统一发送接口发送 CommandBlockUpdate 数据包
    g_client_instance->getInstance()->WritePacket(cbu);
    Py_RETURN_NONE;
}
/**
 * @brief 将 Params::params 转换为 Python 列表。
 * @param self Python 模块或实例对象。
 * @param args Python 参数对象，此处未使用。
 * @return 成功时返回 Python 列表，失败时返回 NULL 并设置异常。
 */
static PyObject* getparams(PyObject* self, PyObject* args) {
    // 1. 获取 C++ 字符串 vector
    const std::vector<std::string>& cpp_params = Params::params;

    // 2. 创建与 vector 等长的 Python 列表
    PyObject* py_list = PyList_New(cpp_params.size());
    if (py_list == NULL) {
        // 创建失败时设置 Python 内存异常
        PyErr_SetString(PyExc_MemoryError, "Failed to create Python list for params");
        return NULL;
    }

    // 3. 遍历 vector，将各元素转换为 Python 字符串
    for (size_t i = 0; i < cpp_params.size(); ++i) {
        // 将 C++ 字符串按 GBK 转换为 Python 字符串
        PyObject* py_str = PyTextFromGbk(cpp_params[i].c_str());
        if (py_str == NULL) {
            // 转换失败时释放列表并设置异常
            Py_DECREF(py_list);
            PyErr_SetString(PyExc_ValueError, "Failed to convert param string");
            return NULL;
        }

        // 将字符串放入列表的对应位置
        int ret = PyList_SetItem(py_list, i, py_str);
        if (ret != 0) {
            // 设置失败时释放对象并设置异常
            Py_DECREF(py_list);
            Py_DECREF(py_str);
            PyErr_SetString(PyExc_RuntimeError, "Failed to set param to list");
            return NULL;
        }
        // PyList_SetItem 接管 py_str 的引用，成功后无需手动 DECREF
    }

    // 4. 返回转换后的 Python 列表
    return py_list;
}

// 发送 MovePlayer 旋转包（1.21.120，mode=3），让服务器应用视角变化
static void sendHeadRotationPacket(ClientInstance* ci, const LocalPlayerSnapshot& player) {
    MovePlayer mp;
    mp.EntityRuntimeID = player.entityRuntimeID;
    mp.Position = player.position;
    mp.Pitch = player.headRotation.x;   // 俯仰角
    mp.Yaw = player.headRotation.y;     // 偏转角
    mp.HeadYaw = player.headYaw;
    mp.Mode = 3;                     // rotation
    mp.OnGround = true;
    mp.RiddenRuntimeID = 0;
    mp.Tick = (__int64)ci->getTick();
    g_client_instance->getInstance()->WritePacket(mp);
}
static PyObject* add_head_x(PyObject* self, PyObject* args) {
    float input_num;
    if (!PyArg_ParseTuple(args, "f", &input_num)) {
        return NULL;
    }
    // add_head_x 调整俯仰角 pitch，对应 headRotation.x
    ClientInstance* ci = g_client_instance->getInstance()->getClientInstance();
    LocalPlayer* lp = ci->getLocalPlayer();
    lp->AddHeadRotation(input_num, 0);
    sendHeadRotationPacket(ci, lp->GetSnapshot());
    ci->updateLocalPlayerStateOnServer();
    Py_RETURN_NONE;
}
static PyObject* add_head_y(PyObject* self, PyObject* args) {
    float input_num;
    if (!PyArg_ParseTuple(args, "f", &input_num)) {
        return NULL;
    }
    // add_head_y 调整偏转角 yaw，对应 headRotation.y；headYaw 随身体水平旋转
    ClientInstance* ci = g_client_instance->getInstance()->getClientInstance();
    LocalPlayer* lp = ci->getLocalPlayer();
    lp->AddHeadRotation(0, input_num);
    sendHeadRotationPacket(ci, lp->GetSnapshot());
    ci->updateLocalPlayerStateOnServer();
    Py_RETURN_NONE;
}
static bool getConfirmedPlayerState(LocalPlayerSnapshot& state) {
    if (!g_client_instance || !g_client_instance->getInstance()) return false;
    LocalPlayer* player = g_client_instance->getInstance()->getClientInstance()->getLocalPlayer();
    if (!player) return false;
    state = player->GetSnapshot();
    return state.available;
}
static PyObject* get_head_x(PyObject* self, PyObject* args) {
    // get_head_x 返回俯仰角 pitch
    LocalPlayerSnapshot state;
    if (!getConfirmedPlayerState(state) || !state.rotationAvailable) Py_RETURN_NONE;
    return PyFloat_FromDouble(state.headRotation.x);
}
static PyObject* get_head_y(PyObject* self, PyObject* args) {
    // get_head_y 返回偏转角 yaw
    LocalPlayerSnapshot state;
    if (!getConfirmedPlayerState(state) || !state.rotationAvailable) Py_RETURN_NONE;
    return PyFloat_FromDouble(state.headRotation.y);
}
static PyObject* add_pot_x(PyObject* self, PyObject* args) {
    float input_num;
    if (!PyArg_ParseTuple(args, "f", &input_num)) {
        return NULL;
    }
    g_client_instance->getInstance()->getClientInstance()->getLocalPlayer()->AddPosition(input_num, 0, 0);
    g_client_instance->getInstance()->getClientInstance()->updateLocalPlayerStateOnServer();
    Py_RETURN_NONE;
}
static PyObject* add_pot_y(PyObject* self, PyObject* args) {
    float input_num;
    if (!PyArg_ParseTuple(args, "f", &input_num)) {
        return NULL;
    }
    g_client_instance->getInstance()->getClientInstance()->getLocalPlayer()->AddPosition(0, input_num, 0);
    g_client_instance->getInstance()->getClientInstance()->updateLocalPlayerStateOnServer();
    Py_RETURN_NONE;
}
static PyObject* add_pot_z(PyObject* self, PyObject* args) {
    float input_num;
    if (!PyArg_ParseTuple(args, "f", &input_num)) {
        return NULL;
    }
    g_client_instance->getInstance()->getClientInstance()->getLocalPlayer()->AddPosition(0, 0, input_num);
    g_client_instance->getInstance()->getClientInstance()->updateLocalPlayerStateOnServer();
    Py_RETURN_NONE;
}
static PyObject* get_pot_x(PyObject* self, PyObject* args) {
    LocalPlayerSnapshot state;
    if (!getConfirmedPlayerState(state) || !state.positionAvailable) Py_RETURN_NONE;
    return PyFloat_FromDouble(state.position.x);
}
static PyObject* get_pot_y(PyObject* self, PyObject* args) {
    LocalPlayerSnapshot state;
    if (!getConfirmedPlayerState(state) || !state.positionAvailable) Py_RETURN_NONE;
    return PyFloat_FromDouble(state.position.y);
}
static PyObject* get_pot_z(PyObject* self, PyObject* args) {
    LocalPlayerSnapshot state;
    if (!getConfirmedPlayerState(state) || !state.positionAvailable) Py_RETURN_NONE;
    return PyFloat_FromDouble(state.position.z);
}
static PyObject* get_entity_runtime_id(PyObject* self, PyObject* args) {
    LocalPlayerSnapshot state;
    if (!getConfirmedPlayerState(state)) Py_RETURN_NONE;
    return PyLong_FromLongLong(state.entityRuntimeID);
}
static PyObject* move(PyObject* self, PyObject* args) {
    float x;
    float y;
    float z;
    if (!PyArg_ParseTuple(args, "fff", &x, &y, &z)) {
        return NULL;
    }
    ClientInstance* ci = g_client_instance->getInstance()->getClientInstance();
    LocalPlayer* lp = ci->getLocalPlayer();
    const LocalPlayerSnapshot player = lp->GetSnapshot();
    // 1. 发送 MovePlayer 传送包（1.21.120，mode=2），无需 /tp 指令权限
    MovePlayer mp;
    mp.EntityRuntimeID = player.entityRuntimeID;
    mp.Position = Vec3{ x, y, z };
    mp.Pitch = player.headRotation.x;   // 保持当前视角
    mp.Yaw = player.headRotation.y;
    mp.HeadYaw = player.headYaw;
    mp.Mode = 2;                     // teleport
    mp.OnGround = true;
    mp.RiddenRuntimeID = 0;
    mp.Cause = 3;                    // command
    mp.SourceEntityType = 0;
    mp.Tick = (__int64)ci->getTick();
    g_client_instance->getInstance()->WritePacket(mp);
    // 2. 同步本地坐标；服务器确认后由 onIDMovePlayer 再次校正
    lp->SetPosition(Vec3{ x, y, z }, false);
    ci->updateLocalPlayerStateOnServer();
    Py_RETURN_NONE;
}
static PyObject* JsonValueToPy(const Json::Value& v) {
    if (v.isString()) return PyUnicode_FromString(v.asCString());
    if (v.isBool()) return PyBool_FromLong(v.asBool() ? 1 : 0);
    if (v.isInt() || v.isUInt() || v.isInt64() || v.isUInt64()) return PyLong_FromLongLong(v.asInt64());
    if (v.isDouble()) return PyFloat_FromDouble(v.asDouble());
    if (v.isArray()) {
        PyObject* list = PyList_New((Py_ssize_t)v.size());
        for (Json::ArrayIndex i = 0; i < v.size(); i++) {
            PyList_SetItem(list, i, JsonValueToPy(v[i]));
        }
        return list;
    }
    if (v.isObject()) {
        PyObject* dict = PyDict_New();
        for (auto it = v.begin(); it != v.end(); ++it) {
            PyDict_SetItemString(dict, it.key().asCString(), JsonValueToPy(*it));
        }
        return dict;
    }
    Py_RETURN_NONE;
}

static PyObject* get_subchunk_blocks(PyObject* self, PyObject* args) {
    int ox, oy, oz;
    PyObject* offsets_list;
    if (!PyArg_ParseTuple(args, "iiiO", &ox, &oy, &oz, &offsets_list)) {
        return NULL;
    }
    if (!PyList_Check(offsets_list)) {
        PyErr_SetString(PyExc_TypeError, "offsets must be a list of (dx,dy,dz)");
        return NULL;
    }
    std::vector<std::array<int8_t, 3>> offsets;
    Py_ssize_t n = PyList_Size(offsets_list);
    for (Py_ssize_t i = 0; i < n; i++) {
        PyObject* item = PyList_GetItem(offsets_list, i);
        if (!PySequence_Check(item) || PySequence_Size(item) < 3) {
            PyErr_SetString(PyExc_TypeError, "each offset must be a 3-tuple/list");
            return NULL;
        }
        std::array<int8_t, 3> o{};
        for (int j = 0; j < 3; j++) {
            PyObject* v = PySequence_GetItem(item, j);
            long iv = PyLong_AsLong(v);
            Py_DECREF(v);
            if (iv == -1 && PyErr_Occurred()) return NULL;
            o[j] = (int8_t)iv;
        }
        offsets.push_back(o);
    }

    std::vector<SubChunkClient::BlockData> blocks;
    bool req_ok;
    Py_BEGIN_ALLOW_THREADS   // 等待响应时释放 GIL，让接收线程处理 174 包及 Python 回调
    req_ok = SubChunkClient::RequestBlocks(ox, oy, oz, offsets, blocks);
    Py_END_ALLOW_THREADS
    if (!req_ok) {
        SetApiError(ApiConnectionError, "SubChunk request failed or timed out");
        return NULL;
    }

    PyObject* result = PyList_New((Py_ssize_t)blocks.size());
    Json::Reader jreader;
    for (size_t i = 0; i < blocks.size(); i++) {
        const auto& b = blocks[i];
        PyObject* d = PyDict_New();
        PyDict_SetItemString(d, "x", PyLong_FromLong(b.x));
        PyDict_SetItemString(d, "y", PyLong_FromLong(b.y));
        PyDict_SetItemString(d, "z", PyLong_FromLong(b.z));
        PyDict_SetItemString(d, "name", PyUnicode_FromString(b.name.c_str()));
        Json::Value sj;
        if (jreader.parse(b.states_json, sj)) {
            PyDict_SetItemString(d, "states", JsonValueToPy(sj));
        } else {
            PyDict_SetItemString(d, "states", PyDict_New());
        }
        PyList_SetItem(result, (Py_ssize_t)i, d);
    }
    return result;
}

static PyObject* disabled_auth_input(PyObject* self, PyObject* args) {
    g_client_instance->getInstance()->getClientInstance()->SetSourceAuthInput(false);
    Py_RETURN_NONE;
}
static PyObject* enable_auth_input(PyObject* self, PyObject* args) {
    g_client_instance->getInstance()->getClientInstance()->SetSourceAuthInput(true);
    Py_RETURN_NONE;
}
static PyObject* get_auth_input(PyObject* self, PyObject* args) {
    return PyBool_FromLong(g_client_instance->getInstance()->getClientInstance()->GetSourceAuthInput());
}
static PyObject* respawn(PyObject* self, PyObject* args) {
    g_client_instance->getInstance()->getClientInstance()->respawn();
    Py_RETURN_NONE;
}

static bool inputDataForName(const char* name, PlayerAuthInputData& output)
{
    const std::string value(name);
    static const std::pair<const char*, PlayerAuthInputData> names[] = {
        {"ascend", ASCEND}, {"descend", DESCEND}, {"jump", JUMP_DOWN},
        {"sprint", SPRINT_DOWN}, {"sneak", SNEAK_DOWN}, {"forward", UP},
        {"backward", DOWN}, {"left", LEFT}, {"right", RIGHT},
        {"forward_left", UP_LEFT}, {"forward_right", UP_RIGHT},
        {"sprinting", SPRINTING}, {"sneaking", SNEAKING},
    };
    for (const auto& item : names) {
        if (value == item.first) { output = item.second; return true; }
    }
    return false;
}

static PyObject* key_down(PyObject*, PyObject* args)
{
    const char* name = nullptr;
    if (!PyArg_ParseTuple(args, "s", &name)) return NULL;
    if (!g_client_instance || !g_client_instance->getInstance()) {
        SetApiError(ApiConnectionError, "client connection is not available");
        return NULL;
    }
    PlayerAuthInputData input;
    if (!inputDataForName(name, input)) {
        PyErr_Format(PyExc_ValueError, "unknown input name: %s", name);
        return NULL;
    }
    g_client_instance->getInstance()->getClientInstance()->getLocalPlayer()->AddInput(input);
    Py_RETURN_NONE;
}

static PyObject* key_up(PyObject*, PyObject* args)
{
    const char* name = nullptr;
    if (!PyArg_ParseTuple(args, "s", &name)) return NULL;
    if (!g_client_instance || !g_client_instance->getInstance()) {
        SetApiError(ApiConnectionError, "client connection is not available");
        return NULL;
    }
    PlayerAuthInputData input;
    if (!inputDataForName(name, input)) {
        PyErr_Format(PyExc_ValueError, "unknown input name: %s", name);
        return NULL;
    }
    g_client_instance->getInstance()->getClientInstance()->getLocalPlayer()->RemoveInput(input);
    Py_RETURN_NONE;
}
static PyObject* register_protocol_event(PyObject* self, PyObject* args) {
    PyObject* callback;
    uint32_t packet_id;
    PyObject* is_kernel;
    bool is_kernel_c;
    if (!PyArg_ParseTuple(args, "IOO", &packet_id, &callback, &is_kernel)) {
        return NULL;
    }
    if (!PyBool_Check(is_kernel)) {
        PyErr_SetString(PyExc_TypeError, "Expected a boolean argument (True/False)");
        return NULL; // 抛出类型错误并返回 NULL
    }
    is_kernel_c = INT_TO_BOOL(PyObject_IsTrue(is_kernel));

    if (!PyCallable_Check(callback)) {
        PyErr_SetString(PyExc_TypeError, "parameter must be callable");
        return NULL;
    }
    if (!check_function_accepts_args(callback)) {
        PyErr_SetString(PyExc_TypeError, "The registered function must accept at least one argument.");
        return NULL;
    }
    g_client_instance->getInstance()->RegisterReceiveCallBack(packet_id, callback, is_kernel_c);
    PyObject* repr_str = PyObject_Repr(callback);
    std::string c_str = repr_str ? (PyUnicode_AsUTF8(repr_str) ? PyUnicode_AsUTF8(repr_str) : "") : "";
    // 回调对象的字符串表示，例如：
    // <common.system.eventHandler.EventHandler object at 0x12345678>


    Logger::getInstance().log(LOG_INFO, std::string() + "[Engine] RegisterEngineHandler: Minecraft:Engine:" + std::to_string(packet_id) +
        " "+ c_str);
    Logger::getInstance().log(LOG_WARN, std::string() + " *********************** register_event_id ************************ BusID: 0, EventID: " +
        std::to_string(packet_id + 1) + ", EventHandlers: " + std::to_string(packet_id));
    Py_DECREF(repr_str);

    Py_RETURN_NONE;
}
static PyObject* register_structured_protocol_event(PyObject* self, PyObject* args) {
    PyObject* callback = nullptr;
    uint32_t packet_id = 0;
    int is_kernel = 0;
    if (!PyArg_ParseTuple(args, "IO|p", &packet_id, &callback, &is_kernel)) return NULL;
    if (!PyCallable_Check(callback)) {
        PyErr_SetString(PyExc_TypeError, "callback must be callable");
        return NULL;
    }
    if (!g_client_instance || !g_client_instance->getInstance()) {
        SetApiError(ApiConnectionError, "client connection is not available");
        return NULL;
    }
    g_client_instance->getInstance()->RegisterStructuredReceiveCallBack(packet_id, callback, is_kernel != 0);
    Py_RETURN_NONE;
}
static PyObject* clear_all_protocol_event(PyObject* self, PyObject* args) {
    g_client_instance->getInstance()->ClearAllEvent();
    Py_RETURN_NONE;
}
static PyObject* clear_all_kernel_protocol_event(PyObject* self, PyObject* args) {
    g_client_instance->getInstance()->ClearKernelEvent();
    Py_RETURN_NONE;
}
static PyObject* clear_all_user_protocol_event(PyObject* self, PyObject* args) {
    g_client_instance->getInstance()->ClearUserEvent();
    Py_RETURN_NONE;
}


// 模块方法表
static PyMethodDef EngineMethods[] = {
    {"get_mcp_load_config", get_mcp_load_config, METH_NOARGS, "get mcp config"},
    {"rpc", rpc, METH_VARARGS, "Send netease rpc."},
    {"settingscommand", settingscommand, METH_VARARGS, "Send command."},
    {"register", engine_register, METH_VARARGS, "Register an event handler function, which must accept an array parameter."},

    {"register_protocol_event", register_protocol_event, METH_VARARGS, "***"},
    {"register_structured_protocol_event", register_structured_protocol_event, METH_VARARGS,
     "Register callback(packet_event) for a structured protocol event."},
    {"clear_all_protocol_event", clear_all_protocol_event, METH_NOARGS, "***"},
    {"clear_all_kernel_protocol_event", clear_all_kernel_protocol_event, METH_NOARGS, "***"},
    {"clear_all_user_protocol_event", clear_all_user_protocol_event, METH_NOARGS, "***"},

    {"register_kernel_event", register_kernel_event, METH_VARARGS, "***"},
    {"unregister", engine_unregister, METH_VARARGS, "Unregister an event handler function."},
    {"is_registered", engine_is_registered, METH_VARARGS, "Check if an event handler is registered."},
    {"get_event_handler_count", engine_get_event_handler_count, METH_VARARGS, "Get handler count for specific event."},
    {"get_events_info", engine_get_events_info, METH_NOARGS, "Get all registered events information."},
    {"trigger", engine_trigger, METH_VARARGS, "Trigger event (for testing)"},
    {"get_handler_count", engine_get_handler_count, METH_NOARGS, "Get the number of event handlers."},
    {"cleanup_all", engine_cleanup, METH_NOARGS, "Clear all event handlers."},
    {"cleanup_user", engine_user_cleanup, METH_NOARGS, "Clear all event handlers."},
    {"cleanup_kernel", engine_kernel_cleanup, METH_NOARGS, "Clear all event handlers."},
    {"message", message, METH_VARARGS, "Send game text packet."},
    {"command", command, METH_VARARGS, "Send game command request packet."},
    {"command_guid", command_guid, METH_VARARGS, "Send game command request packet."},
    {"send", send_binary, METH_VARARGS, "send to server binary data."},
    {"do_login", do_login, METH_NOARGS, "ntunisdk login."},
    {"system", system_cmd, METH_VARARGS, "execute windows cmd."},
    {"exit", exit_process, METH_VARARGS, "exit process."},
    {"get_server_ip", get_server_ip, METH_VARARGS, "getip"},
    {"get_server_port", get_server_port, METH_VARARGS, "getport"},
    {"get_server_sid", get_server_sid, METH_VARARGS, "getsid"},
    {"command_update", command_update, METH_VARARGS, "set command block"},
    {"openContainer", open_container, METH_VARARGS, "Open container at (x, y, z) and return cached block data."},
    {"getparams", getparams, METH_VARARGS, "get program start param"},

    {"add_head_x", add_head_x, METH_VARARGS, ""},
    {"add_head_y", add_head_y, METH_VARARGS, ""},
    {"get_head_x", get_head_x, METH_NOARGS, ""},
    {"get_head_y", get_head_y, METH_NOARGS, ""},
    {"add_pot_x", add_pot_x, METH_VARARGS, ""},
    {"add_pot_y", add_pot_y, METH_VARARGS, ""},
    {"add_pot_z", add_pot_z, METH_VARARGS, ""},
    {"get_pot_x", get_pot_x, METH_NOARGS, ""},
    {"get_pot_y", get_pot_y, METH_NOARGS, ""},
    {"get_pot_z", get_pot_z, METH_NOARGS, ""},
    {"move", move, METH_VARARGS, ""},
    {"get_subchunk_blocks", get_subchunk_blocks, METH_VARARGS, "Request subchunks, return [{x,y,z,name,states}]"},
    {"get_entity_runtime_id", get_entity_runtime_id, METH_NOARGS, ""},
    {"get_auth_input", get_auth_input, METH_NOARGS, ""},
    {"disabled_auth_input", disabled_auth_input, METH_NOARGS, ""},
    {"enable_auth_input", enable_auth_input, METH_NOARGS, ""},
    {"key_down", key_down, METH_VARARGS, "Press a named player input."},
    {"key_up", key_up, METH_VARARGS, "Release a named player input."},
    {"respawn", respawn, METH_VARARGS, ""},


    {NULL, NULL, 0, NULL} // 方法表结束标记
};

// Module init (Python 3)
static struct PyModuleDef engine_module = { PyModuleDef_HEAD_INIT, "engine", NULL, -1, EngineMethods };
PyMODINIT_FUNC PyInit_engine(void) {
    return PyModule_Create(&engine_module);
}


































// 2. 创建客户端实例
static PyObject*
raknet_get_client(PyObject* self, PyObject* args)
{
    // 分配 C++ 客户端对象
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
    delete inst;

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

// Module init (Python 3)
static struct PyModuleDef _client_module = { PyModuleDef_HEAD_INIT, "_client", NULL, -1, RakNetMethods };
PyMODINIT_FUNC PyInit__client(void)
{
    return PyModule_Create(&_client_module);
}








class ClientInstancePythonWrapper
{
public:
    static void startUp(std::string MD5Token,
        std::string DisplayName,
        std::string UserID,
        std::string EngineVersion,
        std::string PatchVersion,
        std::string AuthServerUrl,
        std::string NeteaseServerID,
        std::string ServerIP,
        int port)
    {
        ChainPair Pair;
        Pair.AuthServerUrl = AuthServerUrl;
        Pair.DisplayName = DisplayName;
        Pair.EngineVersion = EngineVersion;
        Pair.PatchVersion = PatchVersion;
        Pair.MD5Token = MD5Token;
        Pair.UserID = UserID;
        Pair.NeteaseServerID = NeteaseServerID;

        // 使用登录 API 创建 LoginSession
        LoginSession session = LoginAuth::Login(Pair, ConfigLoader::SkinData);
        if (!session.valid()) {
            LOG(LOG_ERROR, "[ClientInstancePythonWrapper] Login failed");
            SetApiError(ApiClientError, "Login failed");
            throw py::error_already_set();
        }

        if (g_client_instance) {
            g_client_instance->disconnect();
            delete g_client_instance;
        }
        g_client_instance = new ClientInstance();
        g_client_instance->startUp(std::move(session), ServerIP, port);
    }

    static void disconnect()
    {
        if (g_client_instance) {
            g_client_instance->disconnect();
            delete g_client_instance;
            g_client_instance = nullptr;
        }
    }
};


#include <pybind11/pybind11.h>

namespace py = pybind11;

PYBIND11_MODULE(client_instance, m) {
    m.def("startUp", &ClientInstancePythonWrapper::startUp);
    m.def("disconnect", &ClientInstancePythonWrapper::disconnect);
}
