#define ISA_OPCODES(X)                                                                                                 \
    X(Bcc32Eq, (BranchSpecialized<Width::W32, CC::EQ>[w]))                                                             \
    X(Bcc32Ne, (BranchSpecialized<Width::W32, CC::NE>[w]))                                                             \
    X(Bcc32Lt, (BranchSpecialized<Width::W32, CC::LT>[w]))                                                             \
    X(Bcc32Ge, (BranchSpecialized<Width::W32, CC::GE>[w]))                                                             \
    X(Bcc32Ult, (BranchSpecialized<Width::W32, CC::ULT>[w]))                                                           \
    X(Bcc32Uge, (BranchSpecialized<Width::W32, CC::UGE>[w]))                                                           \
    X(Bcc64Eq, (BranchSpecialized<Width::W64, CC::EQ>[w]))                                                             \
    X(Bcc64Ne, (BranchSpecialized<Width::W64, CC::NE>[w]))                                                             \
    X(Bcc64Lt, (BranchSpecialized<Width::W64, CC::LT>[w]))                                                             \
    X(Bcc64Ge, (BranchSpecialized<Width::W64, CC::GE>[w]))                                                             \
    X(Bcc64Ult, (BranchSpecialized<Width::W64, CC::ULT>[w]))                                                           \
    X(Bcc64Uge, (BranchSpecialized<Width::W64, CC::UGE>[w]))                                                           \
    X(BccReq, (BranchSpecialized<Width::W64, CC::REQ>[w]))                                                             \
    X(BccRne, (BranchSpecialized<Width::W64, CC::RNE>[w]))                                                             \
    X(Bcc32, BranchGeneric<Width::W32>[w])                                                                             \
    X(Bcc64, BranchGeneric<Width::W64>[w])                                                                             \
    X(BccImm32, BranchImm<Width::W32>[w])                                                                              \
    X(BccImm64, BranchImm<Width::W64>[w])                                                                              \
    X(Jump, Jump[w])                                                                                                   \
    X(WidePrefix, Unreachable)                                                                                         \
    X(Mov32, Mov<Width::W32>)                                                                                          \
    X(Mov64, Mov<Width::W64>)                                                                                          \
    X(Mov32i, MovImm<Width::W32>)                                                                                      \
    X(Mov64i, MovImm<Width::W64>)                                                                                      \
    X(MovRef, MovRef)                                                                                                  \
    X(FMov32, FMov<Width::W32>)                                                                                        \
    X(FMov64, FMov<Width::W64>)                                                                                        \
    X(FMov32i, FMovImm<Width::W32>)                                                                                    \
    X(FMov64i, FMovImm<Width::W64>)                                                                                    \
    X(MovBP, MovBasePtr)                                                                                               \
    X(BFX, BFX)                                                                                                        \
    X(Add32, (BinarySpecialized<Common::ADD, Width::W32>))                                                             \
    X(Sub32, (BinarySpecialized<Common::SUB, Width::W32>))                                                             \
    X(Mul32, (BinarySpecialized<Common::MUL, Width::W32>))                                                             \
    X(And32, (BinarySpecialized<Common::AND, Width::W32>))                                                             \
    X(Or32, (BinarySpecialized<Common::OR, Width::W32>))                                                               \
    X(Xor32, (BinarySpecialized<Common::XOR, Width::W32>))                                                             \
    X(UDiv32, (BinarySpecialized<Common::UDIV, Width::W32>))                                                           \
    X(URem32, (BinarySpecialized<Common::UREM, Width::W32>))                                                           \
    X(LSR32, (BinarySpecialized<Common::LSR, Width::W32>))                                                             \
    X(ASR32, (BinarySpecialized<Common::ASR, Width::W32>))                                                             \
    X(LSL32, (BinarySpecialized<Common::LSL, Width::W32>))                                                             \
    X(Add64, (BinarySpecialized<Common::ADD, Width::W64>))                                                             \
    X(Sub64, (BinarySpecialized<Common::SUB, Width::W64>))                                                             \
    X(Mul64, (BinarySpecialized<Common::MUL, Width::W64>))                                                             \
    X(And64, (BinarySpecialized<Common::AND, Width::W64>))                                                             \
    X(Or64, (BinarySpecialized<Common::OR, Width::W64>))                                                               \
    X(Xor64, (BinarySpecialized<Common::XOR, Width::W64>))                                                             \
    X(UDiv64, (BinarySpecialized<Common::UDIV, Width::W64>))                                                           \
    X(URem64, (BinarySpecialized<Common::UREM, Width::W64>))                                                           \
    X(LSR64, (BinarySpecialized<Common::LSR, Width::W64>))                                                             \
    X(ASR64, (BinarySpecialized<Common::ASR, Width::W64>))                                                             \
    X(LSL64, (BinarySpecialized<Common::LSL, Width::W64>))                                                             \
    X(Binary32, BinaryGeneric<Width::W32>)                                                                             \
    X(Binary64, BinaryGeneric<Width::W64>)                                                                             \
    X(BinaryImm32, BinaryImm<Width::W32>)                                                                              \
    X(BinaryImm64, BinaryImm<Width::W64>)                                                                              \
    X(Cast, Cast)                                                                                                      \
    X(CheckedCast, CheckedCast)                                                                                        \
    X(NewArr, NewArr)                                                                                                  \
    X(NewArrGeneric, NewArrGeneric)                                                                                    \
    X(GcPoint, GcPoint)                                                                                                \
    X(PrepareRecord, PrepareRecord)                                                                                    \
    X(TodoDelete, PrepareRecord)                                                                                       \
    X(Scc32, Scc<Width::W32>)                                                                                          \
    X(Scc64, Scc<Width::W64>)                                                                                          \
    X(SccImm32, SccImm<Width::W32>)                                                                                    \
    X(SccImm64, SccImm<Width::W64>)                                                                                    \
    X(InstanceOf, InstanceOf)                                                                                          \
    X(LoadTypeInfoObj, LoadTypeInfoObj)                                                                                \
    X(RegSymGroup, RegSymGroup)                                                                                        \
    X(RegGroup, RegGroup)                                                                                              \
    X(InitObj, InitObj)                                                                                                \
    X(InitString, InitString)                                                                                          \
    X(ArrayLength, ArrayLength)                                                                                        \
    X(ArrayIndexCheck, ArrayIndexCheck)                                                                                \
    X(Float32, FloatOp<Width::W32>)                                                                                    \
    X(Float64, FloatOp<Width::W64>)                                                                                    \
    X(LoadStackRec, LoadStackRec)                                                                                      \
    X(Nop, Nop)                                                                                                        \
    X(LoadUntyped, LoadUntyped)                                                                                        \
    X(StoreUntyped, StoreUntyped)                                                                                      \
    X(StoreUntypedImm, StoreUntypedImm)                                                                                \
    X(LoadArray, LoadArray)                                                                                            \
    X(StoreArray, StoreArray)                                                                                          \
    X(TypeArg, TypeArg)                                                                                                \
    X(Box, Box)                                                                                                        \
    X(BoxGeneric, BoxGeneric)                                                                                          \
    X(BoxT, BoxT)                                                                                                      \
    X(BoxTGeneric, BoxTGeneric)                                                                                        \
    X(Unbox, Unbox)                                                                                                    \
    X(UnboxT, UnboxT)                                                                                                  \
    X(BoxRec, BoxRec)                                                                                                  \
    X(UnboxRec, UnboxRec)                                                                                              \
    X(Offset, Offset)                                                                                                  \
    X(AddOffset, AddOffset)                                                                                            \
    X(TagGeneric, TagGeneric)                                                                                          \
    X(PayloadGeneric, PayloadGeneric)                                                                                  \
    X(NewNoneGeneric, NewNoneGeneric)                                                                                  \
    X(NewSomeGeneric, NewSomeGeneric)                                                                                  \
    X(LoadRawMemory, LoadRawMemory)                                                                                    \
    X(StoreRawMemory, StoreRawMemory)                                                                                  \
    X(CallInterfGeneric, CallInterfGeneric)                                                                            \
    X(AssignGeneric, AssignGeneric)                                                                                    \
    X(InstanceOfGeneric, InstanceOfGeneric)                                                                            \
    X(AtomicLoad, AtomicLoad)                                                                                          \
    X(AtomicStore, AtomicStore)                                                                                        \
    X(CAS, CAS)                                                                                                        \
    X(Swap, AtomicSwap)                                                                                                \
    X(AtomicFetchAdd, AtomicFetchAdd)                                                                                  \
    X(AtomicFetchSub, AtomicFetchSub)                                                                                  \
    X(AtomicFetchAnd, AtomicFetchAnd)                                                                                  \
    X(AtomicFetchOr, AtomicFetchOr)                                                                                    \
    X(AtomicFetchXor, AtomicFetchXor)                                                                                  \
    X(CBinary8, CBinaryGeneric<Width::W8>)                                                                             \
    X(CBinary16, CBinaryGeneric<Width::W16>)                                                                           \
    X(CBinary32, CBinaryGeneric<Width::W32>)                                                                           \
    X(CBinary64, CBinaryGeneric<Width::W64>)                                                                           \
    X(CBinaryImm8, CBinaryImm<Width::W8>)                                                                              \
    X(CBinaryImm16, CBinaryImm<Width::W16>)                                                                            \
    X(CBinaryImm32, CBinaryImm<Width::W32>)                                                                            \
    X(CBinaryImm64, CBinaryImm<Width::W64>)                                                                            \
    X(Ld, Ld)                                                                                                          \
    X(LdStatic, LdStatic)                                                                                              \
    X(LdTyped, LdTyped)                                                                                                \
    X(LdDerived, LdDerived)                                                                                            \
    X(LdGeneric, LdGeneric)                                                                                            \
    X(Lea, Lea)                                                                                                        \
    X(LeaStatic, LeaStatic)                                                                                            \
    X(LeaGeneric, LeaGeneric)                                                                                          \
    X(LeaBox, LeaBox)                                                                                                  \
    X(St, St)                                                                                                          \
    X(StStatic, StStatic)                                                                                              \
    X(StTyped, StTyped)                                                                                                \
    X(StDerived, StDerived)                                                                                            \
    X(StGeneric, StGeneric)                                                                                            \
    X(LoadTailParam, LoadTailParam)                                                                                    \
    X(Copy, Copy)                                                                                                      \
    X(CopyGeneric, CopyGeneric)                                                                                        \
    X(Index, LeaIndex)                                                                                                 \
    X(IndexGeneric, LeaIndexGeneric)                                                                                   \
    X(ConstIndexGeneric, LeaConstIndexGeneric)                                                                         \
    X(ZeroValGeneric, ZeroValGeneric)                                                                                  \
    X(FMathUnary32, FMathUnary32)                                                                                      \
    X(FMathUnary64, FMathUnary64)                                                                                      \
    X(SBin8, SBinGeneric<Width::W8>)                                                                                   \
    X(SBin16, SBinGeneric<Width::W16>)                                                                                 \
    X(SBin32, SBinGeneric<Width::W32>)                                                                                 \
    X(SBin64, SBinGeneric<Width::W64>)                                                                                 \
    X(SBinImm8, SBinImmGeneric<Width::W8>)                                                                             \
    X(SBinImm16, SBinImmGeneric<Width::W16>)                                                                           \
    X(SBinImm32, SBinImmGeneric<Width::W32>)                                                                           \
    X(SBinImm64, SBinImmGeneric<Width::W64>)                                                                           \
    X(CallDirect, CallDirect)                                                                                          \
    X(CallVirt, CallVirt)                                                                                              \
    X(CallInterf, CallInterf)                                                                                          \
    X(CallClosure, CallClosure)                                                                                        \
    X(CallClosureGeneric, CallClosureGeneric)                                                                          \
    X(LeaCFunc, LeaCFunc)                                                                                              \
    X(CallCFunc, CallCFunc)                                                                                            \
    X(CopyLocal, CopyLocal)                                                                                            \
    X(CopyToLocal, CopyToLocal)                                                                                        \
    X(CopyFromLocal, CopyFromLocal)                                                                                    \
    X(CopyLocalGeneric, CopyLocalGeneric)                                                                              \
    X(CopyToLocalGeneric, CopyToLocalGeneric)                                                                          \
    X(CopyFromLocalGeneric, CopyFromLocalGeneric)                                                                      \
    X(CopyTypeSlot, CopyTypeSlot)                                                                                      \
    X(CopyToTypeSlot, CopyToTypeSlot)                                                                                  \
    X(CopyFromTypeSlot, CopyFromTypeSlot)                                                                              \
    X(CopyTypeSlotGeneric, CopyTypeSlotGeneric)                                                                        \
    X(CopyToTypeSlotGeneric, CopyToTypeSlotGeneric)                                                                    \
    X(CopyFromTypeSlotGeneric, CopyFromTypeSlotGeneric)                                                                \
    X(FPowi32, FPowi32)                                                                                                \
    X(FPowi64, FPowi64)                                                                                                \
    X(Float16, FloatOp<Width::W16>)                                                                                    \
    X(FMov16, FMov<Width::W16>)                                                                                        \
    X(FMov16i, FMovImm<Width::W16>)                                                                                    \
    X(Bcc16, BranchGeneric<Width::W16>[w])                                                                             \
    X(Scc16, Scc<Width::W16>)                                                                                          \
    X(FMathUnary16, FMathUnary16)                                                                                      \
    X(TypeSize, TypeSize)                                                                                              \
    X(TypeAlign, TypeAlign)                                                                                            \
    X(_END, Unreachable)

#define ISA_REG_SYM_GROUP_OPCODES(X)                                                                                   \
    X(LoadTypeInfoSig)                                                                                                 \
    X(LoadTypeInfoGeneric)                                                                                             \
    X(NewObj)                                                                                                          \
    X(TypeSize)                                                                                                        \
    X(TypeAlign)                                                                                                       \
    X(Unused2)                                                                                                         \
    X(Spawn)                                                                                                           \
    X(SpawnFuture)                                                                                                     \
    X(Unused3)                                                                                                         \
    X(NewClosure)                                                                                                      \
    X(Unused4)                                                                                                         \
    X(NewObjGeneric)                                                                                                   \
    X(NewClosureGeneric)                                                                                               \
    X(_END)

#define ISA_REG_GROUP_OPCODES(X)                                                                                       \
    X(Ret32)                                                                                                           \
    X(Ret64)                                                                                                           \
    X(FRet32)                                                                                                          \
    X(FRet64)                                                                                                          \
    X(DivCheck)                                                                                                        \
    X(Catch)                                                                                                           \
    X(Throw)                                                                                                           \
    X(RetRef)                                                                                                          \
    X(NullCheck)                                                                                                       \
    X(FRet16)                                                                                                          \
    X(Alloca)                                                                                                          \
    X(_END)
