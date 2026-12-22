#include "engine.h"
#include "decode/decoder.h"
#include "engine/field_layout.h"
#include "engine/image/io/random_access_file.h"
#include "engine/method_table.h"
#include "engine/options.h"
#include "engine/statics_manager.h"
#include "engine/terms.h"
#include "engine/typeinfo_manager.h"
#include "image/cbc_file.h"
#include "image/io/stream_file_reader.h"
#include "image/reader.h"
#include "interpreter/function_handle.h"
#include "utils/assertion.h"
#include "utils/heap.h"
#include "utils/options.h"
#include "utils/sharedobj.h"
#include "utils/vector.h"
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_set>

namespace Engine {

using namespace Image;

static Engine* g_engineInstance;

/////////////////////////////////////////////////////////////////
// Impl definitions

class Engine::Impl {
public:
    Impl(
        Utils::Vector<CbcFile>&& files,
        Utils::Vector<std::unique_ptr<IO::RandomAccessFile>>&& rafs,
        class Dependencies&& deps,
        class Dependencies&& foreignLibs
    )
        : files(std::move(files)),
          rafs(std::move(rafs)),
          typeInfoManager(TypeInfoManager::NewInstance()),
          dependencies(std::move(deps)),
          foreignLibs(std::move(foreignLibs))
    {}

    static Engine::Impl& Of(Engine& engine) { return *engine.impl; }

    std::optional<CbcFile*> FindCbcFile(std::string_view filePath);

    friend class Session;
    Utils::Vector<CbcFile> files;
    Utils::Vector<std::unique_ptr<IO::RandomAccessFile>> rafs;

    Interpretation::FunctionHandleManager fuhManager;
    TermManager termManager;
    StaticsManager staticsManager;
    std::unique_ptr<TypeInfoManager> typeInfoManager;
    class Dependencies dependencies;
    class Dependencies foreignLibs;
};

class Loader::Impl {
public:
    Impl() : fileCounter(0) {}

    uint32_t fileCounter;
    void* resolverCtx = nullptr;
    SymbolResolveFn resolverFn = nullptr;
    Utils::Vector<CbcFile> files;
    Utils::Vector<std::unique_ptr<IO::RandomAccessFile>> rafs;
};

/////////////////////////////////////////////////////////////////
// Session implementation
Session::Session(Engine& engine) : arena(), engine(engine) { decoder = new Decode::Decoder(*this); }

Session::~Session() { delete decoder; }

std::unique_ptr<IO::RandomAccessFile>& Session::FileOf(FileId fileId) const
{
    // TODO: add session-scoped buffered rafs.
    return engine.impl->rafs.At(fileId);
}

CbcFile& Session::CbcFileOf(FileId fileId) const
{
    // TODO: add session-scoped buffered rafs.
    return engine.impl->files.At(fileId);
}

std::tuple<Image::CbcFile&, IO::RandomAccessFile&> Session::File(FileId fileId) const
{
    return { engine.impl->files.At(fileId), *engine.impl->rafs.At(fileId) };
}

Arena& Session::Allocator() { return arena; }

Loader::Loader(void* resolverCtx, SymbolResolveFn resolverFn) : loader(std::make_unique<Loader::Impl>())
{
    loader->resolverCtx = resolverCtx;
    loader->resolverFn  = resolverFn;
}

Loader::Loader(Loader&& other) = default;
Loader::~Loader()              = default;

Memory::Heap& Engine::CodeHeap() const { return Memory::Heap::SharedHeap(); }

/////////////////////////////////////////////////////////////////
// Loader implementation

std::optional<CbcFile> TryReadCbcFile(Image::FileId fileId, IO::RandomAccessFile* file, std::string_view name)
{
    // TODO: file verification is required.
    IO::StreamFileReader reader(file, 0);
    static const uint32_t FILE_VERSION_SHIFT = 24;
    static constexpr auto MAGIC              = "CBC\x01";

    char magic[4];
    auto fileLength = file->FileLength();
    if (fileLength < sizeof(magic)) {
        return std::nullopt;
    }
    reader.Read(magic, sizeof(magic));

    if (memcmp(magic, MAGIC, sizeof(magic)) != 0)
        return std::nullopt;
    // TODO: file version checks

    // Do not bother with verification further.

    auto typeIndexOffset = reader.ReadU32();
    auto poolOffset      = reader.ReadU32();

    auto directCallAotTableOffset    = reader.ReadU32();
    auto virtualCallAotTableOffset   = reader.ReadU32();
    auto interfaceCallAotTableOffset = reader.ReadU32();
    auto staticFieldAotTableOffset   = reader.ReadU32();
    auto instanceFieldAotTableOffset = reader.ReadU32();

    auto extSeqStartOffset = reader.ReadU32();
    IO::StreamFileReader extSeqReader(file, extSeqStartOffset);
    auto extSeqSize  = extSeqReader.ReadULEB();
    auto extSeqStart = extSeqReader.Position();

    auto regionOffset = reader.ReadU32();

    std::optional<Identifier<String>> mainTypeName = std::nullopt;
    if (auto mainType = reader.ReadS32(); mainType >= 0) {
        mainTypeName = Image::Identifier(Offset<String>(mainType), fileId);
    }

    auto fingerprintOffset = reader.ReadS32();
    auto cbcDeps          = reader.ReadS32();
    auto aotDeps          = reader.ReadS32();
    // TODO: cbc_deps/aot_deps entries in `.cbc` would be removed;
    //       symbols are resolved through the external resolver instead.
    auto foreignLibs = reader.ReadS32();
    auto coverageId  = reader.ReadULEB();

    IO::StreamFileReader typeIndexReader(file, typeIndexOffset);
    IO::StreamFileReader directCallTableReader(file, directCallAotTableOffset);
    IO::StreamFileReader virtualCallTableReader(file, virtualCallAotTableOffset);
    IO::StreamFileReader interfaceCallTableReader(file, interfaceCallAotTableOffset);
    IO::StreamFileReader instanceFieldTableReader(file, instanceFieldAotTableOffset);
    IO::StreamFileReader staticFieldTableReader(file, staticFieldAotTableOffset);

    return Image::CbcFile {
        .typeIndex             = Decode::ReadIndex(typeIndexReader, fileId),
        .regionData            = Decode::ReadRegion(fileId, *file, regionOffset),
        .directCallAotTable    = Decode::ReadIndex(directCallTableReader, fileId),
        .virtualCallAotTable   = Decode::ReadIndex(virtualCallTableReader, fileId),
        .interfaceCallAotTable = Decode::ReadIndex(interfaceCallTableReader, fileId),
        .staticFieldAotTable   = Decode::ReadIndex(staticFieldTableReader, fileId),
        .instanceFieldAotTable = Decode::ReadIndex(instanceFieldTableReader, fileId),
        .extensions            = OffsetSequence<Extension>(fileId, extSeqStart, extSeqStart + extSeqSize),
        .aotDeps               = aotDeps,
        .cbcDeps               = cbcDeps,
        .foreignLibs           = foreignLibs,
        .fingerprintOffset     = fingerprintOffset,
        .mainTypeName          = mainTypeName,
        .poolOffset            = poolOffset,
        .id                    = fileId,
        .name                  = std::string(name),
    };
}

bool Loader::Load(std::unique_ptr<IO::RandomAccessFile> file, std::string_view fileName)
{
    IO::StreamFileReader reader(*file, 0);
    auto id = loader->fileCounter;
    auto f  = TryReadCbcFile(FileId(id), file.get(), fileName);
    if (f) {
        loader->fileCounter++;
        loader->files.EmplaceBack(std::move(*f));
        loader->rafs.EmplaceBack(std::move(file));
        return true;
    }
    return false;
}

static std::string UpdateSharedObjName(std::string_view name)
{
    std::string res;
#if defined(_WIN32) || defined(_WIN64)
    res.reserve(name.size() + 4);
    res += name;
    res += ".dll";
#elif defined(__APPLE__)
    res.reserve(name.size() + 9);
    res += "lib";
    res += name;
    res += ".dylib";
#else
    res.reserve(name.size() + 6);
    res += "lib";
    res += name;
    res += ".so";
#endif
    return res;
}

// TODO: shared object opening would be removed together with
//       cbc_deps/aot_deps entries in `.cbc` (see TryReadCbcFile).
static Dependencies ReadDependencies(
    Loader::Impl* loader,
    std::optional<Offset<String>> (CbcFile::*offsetOf)() const,
    Utils::Vector<Utils::SharedObject>& base
)
{
    static constexpr char delim = ':';
    std::unordered_set<std::string_view> names;
    Utils::Vector<Utils::SharedObject> objects(std::move(base));
    Utils::Vector<char> nameBuffer;

    auto addObject = [&](std::string_view name) {
        if (names.find(name) != names.end()) {
            return;
        }
        names.emplace(name);
        auto obj = Utils::SharedObject::Open(UpdateSharedObjName(name));
        if (obj.IsOpened()) {
            objects.EmplaceBack(std::move(obj));
        }
    };

    ASSERT(loader->files.Size() == loader->rafs.Size());
    auto sz = loader->files.Size();

    for (size_t i = 0; i < sz; i++) {
        auto raf   = loader->rafs[i].get();
        auto& file = loader->files[i];

        auto deps = (file.*offsetOf)();
        if (!deps) {
            continue;
        }

        IO::StreamFileReader reader(raf, *deps + POOL_OFFSET_ADJUSTMENT);

        uint32_t size = reader.ReadULEB();
        nameBuffer.Clear();
        nameBuffer.Resize(size);
        reader.Read(nameBuffer.Data(), size);

        std::string_view depsStr(nameBuffer.Data(), size);
        while (!depsStr.empty()) {
            auto pos = depsStr.find(delim);
            addObject(depsStr.substr(0, pos));
            if (pos == std::string_view::npos) {
                break;
            }
            depsStr = depsStr.substr(pos + 1);
        }
    }

    return Dependencies(std::move(objects), loader->resolverCtx, loader->resolverFn);
}

bool cbc_only = false;

constexpr Options::Option options[] = {
    { "engine.cbc.only", &cbc_only, &Options::SetBoolValue },
};

Options::Table optTable(options);

OPTIONS_CONSTRUCTOR void Init() { Options::AddTable(&g_tables, &optTable); }

Engine& Loader::Build()
{
    Dependencies deps({}, loader->resolverCtx, loader->resolverFn);
    Dependencies foreignLibs({}, loader->resolverCtx, loader->resolverFn);

    if (!cbc_only) {
        // FIXME: remove aot/foreign libs handling entirely with .cbc format changes.
        Utils::Vector<Utils::SharedObject> aotBase;
        Utils::Vector<Utils::SharedObject> foreignBase;

        // FIXME: Do not inject `executable` as dependency unconditionally.
        //        Use special name for such dependencies as `aot deps` field in cbc file.
        aotBase.EmplaceBack(Utils::SharedObject::OpenCurrentExecutable());

        foreignBase.EmplaceBack(Utils::SharedObject::OpenLibc());
        foreignBase.EmplaceBack(Utils::SharedObject::OpenCurrentExecutable());

        deps        = ReadDependencies(loader.get(), &CbcFile::AotDependencies, aotBase);
        foreignLibs = ReadDependencies(loader.get(), &CbcFile::ForeignLibs, foreignBase);
    }

    auto engineInstance = new Engine(std::make_unique<Engine::Impl>(
        std::move(loader->files), std::move(loader->rafs), std::move(deps), std::move(foreignLibs)
    ));
    g_engineInstance    = engineInstance;
    return *engineInstance;
}

/////////////////////////////////////////////////////////////////
// Engine implementation

Engine::Engine(std::unique_ptr<Engine::Impl>&& impl) : impl(std::move(impl)) {}

Engine::Engine(Engine&& other) = default;
Engine::~Engine()              = default;

Engine& GetEngineInstance()
{
    ASSERTION(g_engineInstance != nullptr, "engine is not initialized");
    // FIXME: load acquire
    return *g_engineInstance;
}

std::optional<CbcFile*> Engine::Impl::FindCbcFile(std::string_view filePath)
{
    for (auto& file : this->files) {
        if (file.GetPath() == filePath) {
            return &file;
        }
    }
    return std::nullopt;
}

std::optional<Identifier<Image::TypeDefinition>> Engine::FindType(Session& session, std::string_view typeName)
{
    for (auto& file : impl->files) {
        auto res = Reader::Find(session, file.GetTypeIndex(), typeName);
        if (res.has_value()) {
            return res;
        }
    }

    return std::nullopt;
}

Utils::Span<Image::CbcFile const> Engine::Files() const { return impl->files; }

Dependencies const& Engine::ForeignLibs() const { return impl->foreignLibs; }

Dependencies const& Engine::Dependencies() const { return impl->dependencies; }

std::optional<Identifier<MethodDefinition>> Engine::FindMethodInType(
    Session& session, Identifier<TypeDefinition> typeId, std::string_view methodName
)
{
    auto type               = Decode::Read(session, typeId);
    const auto& methodIndex = type.GetMethods();

    std::optional<Identifier<MethodDefinition>> result = std::nullopt;
    int mcount                                         = 0;
    for (auto m : Reader::FindBucket(session, methodIndex, methodName)) {
        mcount++;
        result = m;
    }
    // Zero methods is legitimate: images may contain types with empty method sets
    // (e.g. std.core:Future stub emitted by the hotfix patch for field layout only).
    // The callers fall back to other sources (std core, helpers) in that case.
    ASSERTION(mcount <= 1, "unexpected method count");
    return result;
}

std::optional<Identifier<MethodDefinition>> Engine::FindMethod(
    Session& session, std::string_view filePath, std::string_view typeName, std::string_view methodName
)
{
    auto file = impl->FindCbcFile(filePath);
    if (!file.has_value()) {
        return std::nullopt;
    }
    auto f        = file.value();
    auto declType = Reader::Find(session, f->GetTypeIndex(), typeName);
    if (declType.has_value()) {
        return FindMethodInType(session, declType.value(), methodName);
    }
    return std::nullopt;
}

std::optional<Identifier<MethodDefinition>> Engine::FindMain(Session& session, std::string_view filePath)
{
    auto file = impl->FindCbcFile(filePath);
    if (!file.has_value()) {
        return std::nullopt;
    }
    auto f            = file.value();
    auto mainTypeName = f->GetMainTypeName();
    if (!mainTypeName.has_value()) {
        return std::nullopt;
    }
    auto type = Decode::Read(session, *mainTypeName);
    return FindMethod(session, filePath, type, "main");
}

} // namespace Engine

/////////////////////////////////////////////////////////////////
// Engine accessors

namespace Interpretation {

FunctionHandleManager& FunctionHandleManager::Of(Engine::Engine& engine)
{
    return Engine::Engine::Impl::Of(engine).fuhManager;
}

FunctionHandleManager& FunctionHandleManager::Of(Engine::Session& session)
{
    return FunctionHandleManager::Of(session.GetEngine());
}

} // namespace Interpretation

namespace Image {

using EngineImpl = Engine::Engine::Impl;

} // namespace Image

namespace Engine {

FieldLayoutManager& FieldLayoutManager::Of(Session& session)
{
    if (!session.fieldLayoutManager) {
        session.fieldLayoutManager = New(session);
    }
    return *session.fieldLayoutManager;
}

TypeEnvironment& TypeEnvironment::Of(Session& session)
{
    if (!session.typeEnvironment) {
        session.typeEnvironment = std::make_unique<TypeEnvironment>(session);
    }
    return *session.typeEnvironment;
}

TermManager& TermManager::Of(Engine& engine) { return EngineImpl::Of(engine).termManager; }

TermManager& TermManager::Of(Session& session) { return TermManager::Of(session.GetEngine()); }

TypeInfoManager& TypeInfoManager::Of(Engine& engine) { return *EngineImpl::Of(engine).typeInfoManager; }

TypeInfoManager& TypeInfoManager::Of(Session& session) { return TypeInfoManager::Of(session.GetEngine()); }

StaticsManager& StaticsManager::Of(Engine& engine) { return EngineImpl::Of(engine).staticsManager; }

StaticsManager& StaticsManager::Of(Session& session) { return StaticsManager::Of(session.GetEngine()); }

} // namespace Engine
