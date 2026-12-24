"""Layout descriptors: frame slots, function handles, bytecode info."""

from api import Debugger, Frame, TypeKind, map_opt
from enum import IntEnum
from typing import Any, Optional, TypeVar, overload

T = TypeVar("T")

class ExportTag(IntEnum):
    # Stable IDs from include/cbc_engine.h, not layout offsets.
    FUH_BC_OFFSET = 1
    FUH_METHOD_DEF_OFFSET = 2
    FUH_DEBUG_NAME_OFFSET = 3
    EXEC_BC_SIZE_OFFSET = 4
    EXEC_BC_START_OFFSET = 5
    EXEC_BC_FRAME_SIZE_OFFSET = 6
    EXEC_BC_STATIC_FRAME_SIZE_OFFSET = 7
    FRAME_FUH_SLOT_OFFSET = 8
    FRAME_CURSOR_SLOT_OFFSET = 9


class Field:
    def __init__(self, tag: ExportTag, tk: TypeKind, *, below_fp: bool = False) -> None:
        self.tag = tag
        self.below_fp = below_fp
        self.tk = tk

    @overload
    def __get__(self, instance: None, owner: type) -> "Field": ...

    @overload
    def __get__(self, instance: Any, owner: type | None = None) -> int: ...

    def __get__(self, instance: Any, owner: type | None = None) -> Any:
        raise Exception(f"{instance} of {owner} must be processed by @with_layout")


def with_layout(c: type[T]) -> type[T]:
    for attr, value in c.__dict__.items():
        if isinstance(value, Field):
            def read(t, v: Field):
                dbg = t.dbg
                ptr = t.ptr
                assert isinstance(dbg, Debugger)
                assert isinstance(ptr, int)
                offset = dbg.engine_export(v.tag)
                return dbg.read(ptr - offset if v.below_fp else ptr + offset, v.tk)
            setattr(c, attr, property(lambda self, v=value: read(self, v)))
    return c


@with_layout
class ExecBytecodeInfo:
    bc_size           = Field(ExportTag.EXEC_BC_SIZE_OFFSET, TypeKind.U64)
    start             = Field(ExportTag.EXEC_BC_START_OFFSET, TypeKind.U64)
    frame_size        = Field(ExportTag.EXEC_BC_FRAME_SIZE_OFFSET, TypeKind.U32)
    static_frame_size = Field(ExportTag.EXEC_BC_STATIC_FRAME_SIZE_OFFSET, TypeKind.U32)

    def __init__(self, dbg: Debugger, ptr: int) -> None:
        self.ptr = ptr
        self.dbg = dbg

    @property
    def end(self) -> int:
        return self.start + self.bc_size

    def __repr__(self) -> str:
        return (f"ExecBytecodeInfo(ptr=0x{self.ptr:x}, "
                f"start=0x{self.start:x}, bc_size=0x{self.bc_size:x}, "
                f"frame_size={self.frame_size}, static_frame_size={self.static_frame_size})")


@with_layout
class DynamicFunctionHandle:
    bytecode_ptr = Field(ExportTag.FUH_BC_OFFSET, TypeKind.U64)
    mdef         = Field(ExportTag.FUH_METHOD_DEF_OFFSET, TypeKind.U64)
    mdef_name    = Field(ExportTag.FUH_DEBUG_NAME_OFFSET, TypeKind.U64)

    def __init__(self, dbg: Debugger, ptr: int) -> None:
        self.ptr = ptr
        self.dbg = dbg

    @property
    def bytecode(self) -> Optional[ExecBytecodeInfo]:
        return map_opt(self.bytecode_ptr, lambda x: ExecBytecodeInfo(self.dbg, x))

    @property
    def name(self) -> str:
        addr = self.mdef_name
        if not addr:
            return "<unknown>"
        return self.dbg.read_cstring(addr) or "<unreadable>"

    def __repr__(self) -> str:
        return f"DynamicFunctionHandle(addr=0x{self.ptr:x}, mdef=0x{self.mdef:x})"


@with_layout
class FrameLayout:
    dyn_fuh_ptr = Field(ExportTag.FRAME_FUH_SLOT_OFFSET, TypeKind.U64, below_fp=True)
    cursor      = Field(ExportTag.FRAME_CURSOR_SLOT_OFFSET, TypeKind.U64, below_fp=True)

    def __init__(self, dbg: Debugger, fp: int, sp: int) -> None:
        assert fp >= sp
        self.fp = fp
        self.ptr = fp
        self.sp = sp
        self.dbg = dbg

    @property
    def dyn_fuh(self) -> Optional[DynamicFunctionHandle]:
        return map_opt(self.dyn_fuh_ptr, lambda x: DynamicFunctionHandle(self.dbg, x))

    @property
    def size(self) -> int:
        return self.fp - self.sp

    def __repr__(self) -> str:
        return f"FrameLayout(fp=0x{self.fp:x}, sp=0x{self.sp:x}, size={self.size})"


def make_int_frame_layout(dbg: Debugger, frame: Frame) -> Optional[FrameLayout]:
    fp = frame.fp
    name = frame.name
    if not name or not name == "perform_2i_call":
        return None
    if not fp:
        return None
    return FrameLayout(dbg, fp, frame.sp)
