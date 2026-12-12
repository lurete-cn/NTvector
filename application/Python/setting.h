#pragma once

#include <Python.h>

#ifdef __cplusplus
extern "C" {
#endif

	// Python 模块初始化函数
	//PyMODINIT_FUNC initengine(void);
	PyMODINIT_FUNC PyInit_setting(void);

#ifdef __cplusplus
}
#endif