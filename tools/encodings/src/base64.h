#ifndef BASE64_H
#define BASE64_H
#include <stddef.h>
#include <stdint.h>

// Estimates the buffer size required to Base64-encode `input_len` bytes. Includes +1 byte for the null terminator.
// Returns 0 on integer overflow.
size_t base64_encoded_size(size_t input_len);

// Encodes `input_len` bytes from `src` into `dst` as a null-terminated Base64 string.
size_t base64_encode(const uint8_t* src, size_t input_len, char* dst, size_t dst_size);

#endif // BASE64_H
