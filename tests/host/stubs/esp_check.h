// SPDX-License-Identifier: Apache-2.0
#pragma once
#define ESP_RETURN_ON_FALSE(cond, err, tag, ...) do { \
    (void)(tag); \
    if (!(cond)) { return (err); } \
} while (0)
