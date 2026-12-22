#include "cbc.h"
#ifdef CBC_WIP_ENCODER
#include "cbc_binary.h"
#endif
#include <string.h>

int cbc_public_c_smoke(void) {
    CbcFile* file = cbc_file_create();
    CbcCode* code = cbc_code_create(file);
    CbcLabel const* label = cbc_code_new_label(code);
    cbc_code_emit_jump(code, label);
    cbc_code_bind_label(code, label);
    cbc_code_emit_nop(code);
    CbcValue absent = CBC_INVALID_VALUE_HANDLE;
    CbcValue metadata =
        cbc_code_metadata(code, label, absent, absent, absent, absent, absent, cbc_value_integer(file, 42));
    int failed = cbc_code_instruction_count(code) != 3 ||
                 cbc_value_validate(file, metadata, NULL, NULL) != CBC_SUCCESS ||
                 cbc_value_validate(file, cbc_code_finish(code), NULL, NULL) != CBC_SUCCESS;
    CbcBuffer output = {0};
    failed |= cbc_generate(file, cbc_file_root(file), &output, NULL, NULL) != CBC_SUCCESS;
    failed |= !output.data || output.size < 16;
    if (output.data) {
        failed |= memcmp(output.data, "EFMT:CBC", 8) != 0;
    }
    cbc_buffer_release(&output);
#ifdef CBC_WIP_ENCODER
    cbc_file_set_file_version(file, 1);
    failed |= !cbc_encode_binary(file, cbc_file_root(file), &output, NULL);
    failed |= !output.data || output.size < 37;
    if (output.data) {
        failed |= memcmp(output.data, "CBC\1", 4) != 0;
    }
    cbc_buffer_release(&output);
#endif
    cbc_file_destroy(file);
    return failed;
}

#ifdef CBC_BINARY_SMOKE_MAIN
int main(void) { return cbc_public_c_smoke(); }
#endif
