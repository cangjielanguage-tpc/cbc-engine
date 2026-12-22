#include "cbc/opcode_values.h"
#include "cbc/opcode_values.h"

#define CBC_EXPECT_OPCODE(opcode, handler) EXPECT_OPCODE_##opcode,
enum { ISA_OPCODES(CBC_EXPECT_OPCODE) };
#undef CBC_EXPECT_OPCODE

#define CBC_CHECK_OPCODE(opcode, handler)                                                                              \
    _Static_assert((int)CBC_OPCODE_##opcode == (int)EXPECT_OPCODE_##opcode, #opcode);
ISA_OPCODES(CBC_CHECK_OPCODE)
#undef CBC_CHECK_OPCODE

#define CBC_EXPECT_REG_SYM_OPCODE(opcode) EXPECT_REG_SYM_OPCODE_##opcode,
enum { ISA_REG_SYM_GROUP_OPCODES(CBC_EXPECT_REG_SYM_OPCODE) };
#undef CBC_EXPECT_REG_SYM_OPCODE

#define CBC_CHECK_REG_SYM_OPCODE(opcode)                                                                               \
    _Static_assert((int)CBC_REG_SYM_OPCODE_##opcode == (int)EXPECT_REG_SYM_OPCODE_##opcode, #opcode);
ISA_REG_SYM_GROUP_OPCODES(CBC_CHECK_REG_SYM_OPCODE)
#undef CBC_CHECK_REG_SYM_OPCODE

#define CBC_EXPECT_REG_OPCODE(opcode) EXPECT_REG_OPCODE_##opcode,
enum { ISA_REG_GROUP_OPCODES(CBC_EXPECT_REG_OPCODE) };
#undef CBC_EXPECT_REG_OPCODE

#define CBC_CHECK_REG_OPCODE(opcode)                                                                                   \
    _Static_assert((int)CBC_REG_OPCODE_##opcode == (int)EXPECT_REG_OPCODE_##opcode, #opcode);
ISA_REG_GROUP_OPCODES(CBC_CHECK_REG_OPCODE)
#undef CBC_CHECK_REG_OPCODE

_Static_assert(CBC_OPCODE_Bcc32Eq == 0, "first physical opcode");
_Static_assert(CBC_OPCODE_Box == 86, "primitive boxing opcode");
_Static_assert(CBC_OPCODE__END == 182, "physical opcode count");
_Static_assert(CBC_REG_SYM_OPCODE__END == 13, "register-symbol subgroup count");
_Static_assert(CBC_REG_OPCODE__END == 10, "register subgroup count");
