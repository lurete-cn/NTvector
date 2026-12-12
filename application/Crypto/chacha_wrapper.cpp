#include "chacha_wrapper.h"
#include "ErrorPython.h"
#include <Python.h>
#include "ChaChaX.h"

#ifdef __cplusplus
extern "C" {
#endif
    extern PyTypeObject PyChaChaX_Type;
    // ChaChaX 的 Python 包装结构
    typedef struct {
        PyObject_HEAD
            ChaChaX* chacha;  // 实际的 C++ 对象指针
    } PyChaChaX;

    // 销毁函数：_chacha.delete(ct)
    static PyObject* chacha_delete(PyObject* self, PyObject* args) {
        PyObject* py_obj = NULL;
        if (!PyArg_ParseTuple(args, "O", &py_obj))
            return NULL;

        // 检查是否为 PyChaChaX 对象
        if (Py_TYPE(py_obj) != &PyChaChaX_Type) {
            PyErr_SetString(PyExc_TypeError, "Expected ChaChaX object");
            return NULL;
        }

        PyChaChaX* chacha_obj = (PyChaChaX*)py_obj;
        if (chacha_obj->chacha) {
            delete chacha_obj->chacha;  // 删除 C++ 对象
            chacha_obj->chacha = NULL;
        }

        Py_RETURN_NONE;
    }

    // 创建函数：_chacha.get_chacha()
    static PyObject* chacha_get_chacha(PyObject* self, PyObject* args) {
        uint32_t rounds;
        PyObject* key_bytes;

        if (!PyArg_ParseTuple(args, "IO", &rounds, &key_bytes))
            return NULL;

        // 检查 key 是否为 bytes
        if (!PyBytes_Check(key_bytes)) {
            PyErr_SetString(PyExc_TypeError, "Key must be bytes");
            return NULL;
        }

        // 检查 key 长度
        Py_ssize_t key_len = PyBytes_Size(key_bytes);
        if (key_len < 32) {
            PyErr_SetString(PyExc_ValueError, "Key must be at least 32 bytes");
            return NULL;
        }

        // 创建 Python 对象
        PyChaChaX* py_chacha = PyObject_New(PyChaChaX, &PyChaChaX_Type);
        if (!py_chacha)
            return NULL;

        // 创建 C++ 对象
        uint8_t* key_data = (uint8_t*)PyBytes_AsString(key_bytes);
        py_chacha->chacha = new ChaChaX(rounds, key_data);

        return (PyObject*)py_chacha;
    }

    // 处理函数：ct.process(data)
    static PyObject* chacha_process(PyObject* self, PyObject* args) {
        PyObject* py_obj = NULL;
        PyObject* data_bytes = NULL;

        if (!PyArg_ParseTuple(args, "OO", &py_obj, &data_bytes))
            return NULL;

        // 解析参数
        if (Py_TYPE(py_obj) != &PyChaChaX_Type) {
            PyErr_SetString(PyExc_TypeError, "Expected ChaChaX object");
            return NULL;
        }

        // 检查数据是否为 bytes
        if (!PyBytes_Check(data_bytes)) {
            PyErr_SetString(PyExc_TypeError, "Data must be bytes");
            return NULL;
        }

        PyChaChaX* chacha_obj = (PyChaChaX*)py_obj;
        if (!chacha_obj->chacha) {
            SetApiError(ApiCryptoError, "ChaChaX object already deleted");
            return NULL;
        }

        // 复制数据，processData 会原地修改缓冲区
        Py_ssize_t data_len = PyBytes_Size(data_bytes);
        uint8_t* data = (uint8_t*)malloc(data_len);
        if (!data) {
            PyErr_SetString(PyExc_MemoryError, "Failed to allocate memory");
            return NULL;
        }

        memcpy(data, PyBytes_AsString(data_bytes), data_len);

        // 处理数据
        chacha_obj->chacha->processData(data, data_len);

        // 返回处理后的 bytes
        PyObject* result = PyBytes_FromStringAndSize((char*)data, data_len);
        free(data);

        return result;
    }

    // 方法表
    static PyMethodDef ChaChaMethods[] = {
        {"get_chacha", chacha_get_chacha, METH_VARARGS, "Create ChaChaX object"},
        {"delete", chacha_delete, METH_VARARGS, "Delete ChaChaX object"},
        {"process", chacha_process, METH_VARARGS, "Process data"},
        {NULL, NULL, 0, NULL}
    };

    // PyTypeObject (Python 3) - fields assigned in PyInit__chacha
    PyTypeObject PyChaChaX_Type = { PyVarObject_HEAD_INIT(NULL, 0) };

    // Module init (Python 3)
    static struct PyModuleDef _chacha_module = { PyModuleDef_HEAD_INIT, "_chacha", NULL, -1, ChaChaMethods };
    PyMODINIT_FUNC PyInit__chacha(void) {
        PyChaChaX_Type.tp_name = "_chacha.ChaChaX";
        PyChaChaX_Type.tp_basicsize = sizeof(PyChaChaX);
        PyChaChaX_Type.tp_flags = Py_TPFLAGS_DEFAULT;
        PyChaChaX_Type.tp_doc = "ChaChaX wrapper object";
        PyChaChaX_Type.tp_new = PyType_GenericNew;
        if (PyType_Ready(&PyChaChaX_Type) < 0)
            return NULL;

        PyObject* module = PyModule_Create(&_chacha_module);
        if (!module)
            return NULL;

        Py_INCREF(&PyChaChaX_Type);
        PyModule_AddObject(module, "ChaChaX", (PyObject*)&PyChaChaX_Type);
        return module;
    }

#ifdef __cplusplus
}
#endif
