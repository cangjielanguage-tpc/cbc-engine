; Method-table construction only; bridge bodies are not executed.
@main_type "default"

@type Object
  @flags PUBLIC
@end

@type Source
  @flags PUBLIC INTERFACE
  @type_vars 1
  @method roundtrip([%0]) [%0]
    @flags PUBLIC VIRTUAL ABSTRACT REF_RECEIVER SRET HAS_OUTER_TI
  @end
  @method roundtrip([I64, I64]) [I64, I64]
    @flags PUBLIC VIRTUAL ABSTRACT REF_RECEIVER SRET HAS_OUTER_TI
  @end
@end

@type Other
  @flags PUBLIC INTERFACE
  @type_vars 1
  @method roundtrip([%0]) [%0]
    @flags PUBLIC VIRTUAL ABSTRACT REF_RECEIVER SRET HAS_OUTER_TI
  @end
@end

@type Concrete
  @flags PUBLIC
  @super Object@ref
  @interfaces Source[I64]@ref Other[I64]@ref
  @method roundtrip(Box[[I64]]) Box[[I64]]
    @flags PUBLIC VIRTUAL REF_RECEIVER SRET HAS_OUTER_TI
    @code
      @live.ref IR3
      ret.ref IR3
    @end
  @end
  @method roundtrip([I64, I64]) [I64, I64]
    @flags PUBLIC VIRTUAL REF_RECEIVER SRET HAS_OUTER_TI
    @code
      @live.prim IR1
      ret.64 IR1
    @end
  @end
@end

@type Derived
  @flags PUBLIC
  @super Concrete@ref
  @method roundtrip(Box[[I64]]) Box[[I64]]
    @flags PUBLIC VIRTUAL REF_RECEIVER SRET HAS_OUTER_TI
    @code
      @live.ref IR3
      ret.ref IR3
    @end
  @end
@end

@type Incompatible
  @flags PUBLIC
  @super Object@ref
  @interfaces Source[I64]@ref
  @method roundtrip(Box[[I64]]) Box[[I64]]
    @flags PUBLIC VIRTUAL REF_RECEIVER HAS_OUTER_TI
    @code
      @live.ref IR2
      ret.ref IR2
    @end
  @end
@end

@type default
  @method main() I64
    @code
      movi.64 IR1, 0
      ret.64 IR1
    @end
  @end
@end
