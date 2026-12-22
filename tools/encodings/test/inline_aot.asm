@main_type "default"
@aot_deps "aot"
@aot.direct directData = "test_direct"
@aot.virtual virtualData = 3 4
@aot.interface interfaceData = 5
@aot.static staticData = "test_static"
@aot.instance instanceData = 6
@method_ref directRef = aot@aref testPrint(I64)I64 #directData
@method_ref virtualRef = aot:A@aref foo()I64 [REF_RECEIVER] #virtualData
@method_ref interfaceRef = aot:I@aref foo()I64 [REF_RECEIVER] #interfaceData
@field_ref staticRef = aot@aref testStaticVar I64 #staticData
@field_ref instanceRef = aot:Foo@aref x I64 #instanceData
@type default
  @field unusedRef missing:External@ref
  @end
  @field unusedRecord missing:Record[missing:External@ref,I64]@rec
  @end
  @field unusedAotRecord missing:AotRecord@arec
  @end
  @method main()I64
    @typed_slots std.core:String@arec
    @code
      const.string $0, "none"
      movi.64 IR1, 42
      call.direct #directRef, IR1
      call.virt #virtualRef, IRZ
      call.interf #interfaceRef, IRZ
      ld.static IR2, #staticRef
      ld.field IR3, IRZ, #instanceRef
      ret.64 IR3
    @end
  @end
@end
@extension %0
  @type_vars 1
  @constraints I64
@end
@extension %0
  @type_vars 2
@end
