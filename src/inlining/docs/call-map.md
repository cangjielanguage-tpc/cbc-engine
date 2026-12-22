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

`RecordCall` записывает хэндл caller и адрес инструкции вызова. `TryPublish` передаёт заполненный буфер фоновому потоку, если удаётся взять mutex. После завершения fiber фоновый поток также считывает остаток буфера.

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
      │  └─ FunctionHandleManager::FindInlineCallOffset
      │     └─ InlineContext::FindContainingCbcOffset
      ├─ ParseProfiledCall                      данные для лога
      ├─ LogProfilerPass
      ├─ BuildInlinePlans                      только горячие места
      │  └─ CheckInlineEligibility
      │     ├─ WouldInlineRecursively
      │     ├─ DecodeRuntimeBytecode
      │     └─ IsSupportedBody
      └─ ApplyInlinePlans
         └─ FunctionHandleManager::RebuildAndPublish
```

`ResolveCall` проверяет, что записанный адрес принадлежит текущей версии caller, и находит callee по хэндлу из операнда `DIRECT_CALL_2I`. `InlineContext` восстанавливает CBC-смещение по карте фрейма, которому принадлежит вызов: физического caller или уже существующей вставки. `BuildInlinePlans` группирует разрешённые места по версии caller и сортирует их по runtime-смещению.

## Перестроение runtime-байткода

```text
FunctionHandleManager::RebuildAndPublish
├─ RuntimeInliner::Rebuild
│  ├─ PrepareInlining
│  │  ├─ PlanInlineFrames
│  │  │  ├─ ExpandFrame
│  │  │  ├─ PlaceInlineFrame                     смещения слотов и сохранений для каждого места
│  │  │  └─ PlanArguments                        размещение стековых аргументов
│  │  ├─ DecodeRuntimeBytecode                   caller
│  │  ├─ PrepareSites
│  │  │  └─ PrepareSite
│  │  │     ├─ InlineContext::FindContainingCbcOffset
│  │  │     ├─ WouldInlineRecursively
│  │  │     ├─ DecodeRuntimeBytecode             callee
│  │  │     ├─ RelocateInlineBody                перенос тела callee
│  │  │     │  ├─ IsSupportedBody
│  │  │     │  ├─ EmitRelocatedInstruction
│  │  │     │  ├─ PrepareBranchPatches
│  │     │  └─ ApplyBranchPatches
│  │  │     └─ MakeInlineFrameCode               сохранение, восстановление и обнуление
│  │  ├─ EmitBytecode                            байты, карта правок и новые позиции вставок
│  │  │  ├─ EmitRelocatedInstruction
│  │  │  ├─ PrepareBranchPatches
│  │  │  │  └─ RelocateRewrittenPosition
│  │  │  └─ ApplyBranchPatches
│  │  └─ RelocateMetadata
│  │     ├─ AppendInlineStatePoints             GC-карты и карты стековых указателей
│  │     │  └─ RelocateRewrittenPosition         позиции внутри тела callee
│  │     ├─ RelocateMetadataPosition             в том числе позиции StackCallSite
│  │     │  └─ RelocateRewrittenPosition
│  │     ├─ BuildInlineContext                  дерево логических фреймов
│  │     │  └─ RelocateRegions                   таблицы исключений вставок
│  │     ├─ RelocateRegions                      таблица исключений физического caller
│  │     └─ InstructionOffsetsIndex::RelocateRewrittenOffsets
│  │        └─ RelocateRewrittenPosition
└─ Публикация ExecBytecodeInfo
   ├─ Повторная проверка версии caller под mutex
   ├─ Добавление в bytecodeVersions
   ├─ RuntimeInliner::PublishContext
   └─ fuh->bytecode.store(published)
```

При переносе тела callee финальный `RET` удаляется, ранние `RET` заменяются переходами к выходу из вставки, а финальный `THROW` сохраняется. Таблицы исключений физического caller и каждой вставки переводятся в координаты нового RT-байткода, но не сливаются.
