#ifndef AES_ECB_H
#define AES_ECB_H

#include <Python.h>
#include <stdint.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

// 初始化 OpenSSL（线程安全，可多次调用）
PyMODINIT_FUNC PyInit_aes(void);

#ifdef __cplusplus
}
#endif

#endif