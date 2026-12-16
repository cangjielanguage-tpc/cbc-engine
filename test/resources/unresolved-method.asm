@main_type "default"

@method_ref nope = default@ref nope()I64

@type std.core:Object
  @flags PUBLIC
@end

@type default:Foo
  @flags PUBLIC

  @super std.core:Object@aref

  @method bad()I64 {
    @flags VIRTUAL REF_RECEIVER
    @code
      call.direct #nope
      movi.64 IR1, 0x1
      ret.64 IR1
    @end
  @end
@end
