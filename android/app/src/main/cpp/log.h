// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include <android/log.h>

#define PAD_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "PadInstant", __VA_ARGS__)
#define PAD_LOGW(...) __android_log_print(ANDROID_LOG_WARN, "PadInstant", __VA_ARGS__)
