#include "base64.h"

#include <stddef.h>
#include <stdint.h>

static const char B64_TABLE[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

size_t base64_encoded_size(size_t input_len) {
    if (input_len > ((SIZE_MAX - 1) / 4) * 3 - 2) {
        return 0; // Overflow protection
    }
    return ((input_len + 2) / 3) * 4 + 1;
}

size_t base64_encode(const uint8_t* src, size_t input_len, char* dst, size_t dst_size) {
    if (!dst || (!src && input_len > 0)) {
        return 0;
    }

    size_t required = base64_encoded_size(input_len);
    if (required == 0 || dst_size < required) {
        return 0;
    }

    size_t i = 0;
    size_t j = 0;

    // Process full 3-byte chunks
    while (i + 2 < input_len) {
        uint32_t triple = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8) | ((uint32_t)src[i + 2]);

        dst[j++] = B64_TABLE[(triple >> 18) & 0x3F];
        dst[j++] = B64_TABLE[(triple >> 12) & 0x3F];
        dst[j++] = B64_TABLE[(triple >> 6) & 0x3F];
        dst[j++] = B64_TABLE[triple & 0x3F];
        i += 3;
    }

    // Handle remaining 1 or 2 bytes with '=' padding
    if (i < input_len) {
        uint32_t triple = (uint32_t)src[i] << 16;
        if (i + 1 < input_len) {
            triple |= (uint32_t)src[i + 1] << 8;
        }

        dst[j++] = B64_TABLE[(triple >> 18) & 0x3F];
        dst[j++] = B64_TABLE[(triple >> 12) & 0x3F];
        dst[j++] = (i + 1 < input_len) ? B64_TABLE[(triple >> 6) & 0x3F] : '=';
        dst[j++] = '=';
    }

    dst[j] = '\0';
    return j;
}
