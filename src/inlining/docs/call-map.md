# Карта вызовов профилировщика и инлайнера

## Поток интерпретатора

```text
engine_fiber_data_init
└─ CreateFiberProfile
   └─ FiberProfileManager::RegisterFiber

DIRECT_CALL_2I
└─ FiberProfile::RecordCall
   └─ FiberProfile::TryPublish                  при заполнении буфера

FiberDestroy
└─ DestroyFiberProfile
```

`RecordCall` записывает хэндл caller и адрес инструкции вызова. `TryPublish` передаёт заполненный буфер фоновому потоку, если удаётся взять mutex. После завершения fiber фоновый поток также считывает остаток буфера. [Инициализация fiber](../../runtimesupport/impl/entrypoint.cpp#L204) · [Запись вызова](../../interpreter/interpretation_loop.cpp#L1401) · [Буфер](../../profiler/fiber_profile.h#L26) · [Публикация буфера](../../profiler/fiber_profile.cpp#L5)

## Фоновый поток профилировщика

```text
FiberProfileManager::Run
└─ ConsumeActiveProfiles
   ├─ ConsumeProfile                           для каждого fiber
   │  ├─ ConsumePublished
   │  │  └─ ProcessBuffer
   │  └─ ProcessBuffer                         остаток после завершения fiber
   └─ ProcessCollectedCalls
      ├─ ResolveCall                           для каждого места вызова
      │  └─ InstructionOffsetsIndex::FindContainingCbcOffset
      ├─ ParseProfiledCall                      данные для лога
      ├─ LogProfilerPass
      ├─ BuildInlinePlans                      только горячие места
      │  └─ CheckInlineEligibility
      │     ├─ HasSupportedInlineAbi
      │     ├─ DecodeRuntimeBytecode
      │     ├─ IsSupportedBody
      │     │  └─ IsSupportedInstruction
      │     └─ HasSupportedInlineGC
      └─ ApplyInlinePlans
         └─ FunctionHandleManager::RebuildAndPublish
```

`ResolveCall` проверяет, что записанный адрес принадлежит текущей версии caller, и находит callee по литералу `DIRECT_CALL_2I`. Интерпретатор читает тот же литерал перед записью вызова. `BuildInlinePlans` группирует разрешённые места по версии caller и сортирует их по runtime-смещению. [Запись вызова](../../interpreter/interpretation_loop.cpp#L1400) · [Разбор вызова](../../profiler/profiler.cpp#L135) · [Построение плана](../../profiler/profiler.cpp#L169) · [Фильтр callee](../inline_eligibility.cpp#L15)

## Перестроение runtime-байткода

```text
FunctionHandleManager::RebuildAndPublish
├─ Cbc::Rebuild
│  ├─ PrepareInlining
│  │  ├─ PlanInlineFrames
│  │  │  ├─ ExpandFrame
│  │  │  └─ PlaceInlineFrame                     смещения слотов и сохранений для каждого места
│  │  ├─ DecodeRuntimeBytecode                   caller
│  │  ├─ PrepareSites
│  │  │  ├─ AppendLiteralTable                   таблица caller и уникальные таблицы callee
│  │  │  └─ PrepareSite
│  │  │     ├─ InstructionOffsetsIndex::FindContainingCbcOffset
│  │  │     ├─ HasSupportedInlineAbi
│  │  │     ├─ DecodeRuntimeBytecode             callee
│  │  │     ├─ IsSupportedBody и HasSupportedInlineGC
│  │  │     ├─ RelocateInlineBody                тело callee без RET
│  │  │     │  ├─ EmitRelocatedInstruction
│  │  │     │  ├─ PrepareBranchPatches
│  │  │     │  └─ ApplyBranchPatches
│  │  │     └─ MakeInlineFrameCode               сохранение, восстановление и обнуление
│  │  ├─ EmitBytecode                            байты, карта правок и новые позиции вставок
│  │  │  ├─ EmitRelocatedInstruction
│  │  │  ├─ PrepareBranchPatches
│  │  │  │  └─ RelocateRewrittenPosition
│  │  │  └─ ApplyBranchPatches
│  │  └─ RelocateMetadata
│  │     ├─ AppendInlineStatePoints             GC-карты и карты стековых указателей
│  │     │  └─ RelocateRewrittenPosition         позиции внутри тела callee
│  │     ├─ RelocateMetadataPosition
│  │     │  └─ RelocateRewrittenPosition         позиции caller
│  │     ├─ InstructionOffsetsIndex::RelocateRewrittenOffsets
│  │     │  └─ RelocateRewrittenPosition
│  │     └─ RelocateInlineFrames
│  └─ CloneLiterals                              объединённая таблица с пересчитанными дельтами
└─ Публикация ExecBytecodeInfo
   ├─ Повторная проверка версии caller под mutex
   ├─ Добавление в bytecodeVersions
   └─ fuh->bytecode.store(published)
```
