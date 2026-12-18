#include "cbc.h"
#include <string.h>

int cbc_public_c_smoke(void) {
    CbcFile* file = cbc_file_create();
    CbcCode* code = cbc_code_create(file);
    CbcLabel const* label = cbc_code_new_label(code);
    cbc_code_emit_jump(code, label);
    cbc_code_bind_label(code, label);
    cbc_code_emit_nop(code);
    int failed = cbc_code_instruction_count(code) != 3
        || cbc_value_validate(file, cbc_code_finish(code), NULL, NULL) != CBC_SUCCESS;
    CbcBuffer output = {0};
    failed |= cbc_generate(file, cbc_file_root(file), &output, NULL, NULL) != CBC_SUCCESS;
    failed |= !output.data || output.size < 16;
    if (output.data) failed |= memcmp(output.data, "EFMT:CBC", 8) != 0;
    cbc_buffer_release(&output);
    cbc_file_destroy(file);
    return failed;
}
