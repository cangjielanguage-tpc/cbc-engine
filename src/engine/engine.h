#pragma once

#include <optional>

#include "arena.h"
#include "identifiers.h"
#include "image/cbc_file.h"
#include "image/io/random_access_file.h"
#include "utils/heap.h"
#include "utils/sharedobj.h"
#include "utils/span.h"
#include "utils/vector.h"

namespace Decode {
struct Decoder;
};

namespace Engine {

using FileId = Image::FileId;

/// Optional fallback symbol resolver consulted by `Dependencies::FindSymbol`
/// when none of the loaded dependency objects contains the requested symbol.
/// On failure the resolver must return null and fill `errBuffer`
/// (at least 256 bytes long) with a human readable error message.
using SymbolResolveFn = void* (*)(void* ctx, char const* name, char* errBuffer);

/// List of dependencies that engine is using.
class Dependencies {
    using SharedObject = Utils::SharedObject;

public:
    Dependencies(
        Utils::Vector<SharedObject>&& objects,
        void* resolverCtx = nullptr,
        SymbolResolveFn resolverFn = nullptr
    )
        : objects(std::move(objects)), resolverCtx(resolverCtx), resolverFn(resolverFn)
    {}

    Dependencies() = default;

    /// Return symbol's pointer or null on error.
    void* FindSymbol(std::string_view linkageName) const;
    void* FindSymbol(char const* linkageName) const;

private:
    Utils::Vector<SharedObject> objects;
    void* resolverCtx = nullptr;
    SymbolResolveFn resolverFn = nullptr;
};

class Loader;
class Session;
class TypeEnvironment;
class FieldLayoutManager;

/// The main instance of cbc engine.
/// Mainly the engine is responsible for:
/// - storage of the information about loaded cbc files;
/// - (TODO) locating the resources, and providing access to cbc-defined types;
class Engine {
public:
    using MethodDefinition = Image::MethodDefinition;
    using TypeDefinition   = Image::TypeDefinition;

    class Impl;
    friend class Loader;
    friend class Session;
    friend class Impl;

    ~Engine();
    Memory::Heap& CodeHeap() const;

    std::optional<Identifier<MethodDefinition>> FindMain(Session& session, std::string_view filePath);
    std::optional<Identifier<MethodDefinition>> FindMethod(
        Session& session, std::string_view filePath, std::string_view typeName, std::string_view methodName
    );
    std::optional<Identifier<MethodDefinition>> FindMethodInType(
        Session& session, Identifier<TypeDefinition> type, std::string_view methodName
    );
    std::optional<Identifier<TypeDefinition>> FindType(Session& session, std::string_view typeName);

    Utils::Span<Image::CbcFile const> Files() const;
    Dependencies const& ForeignLibs() const;
    Dependencies const& Dependencies() const;

private:
    Engine(std::unique_ptr<Impl>&& impl);
    Engine(Engine&& other);

    std::unique_ptr<Impl> impl;
};

Engine& GetEngineInstance();

/// Temporal context for `Engine` usage.
/// Almost all accesses to the engine is performed in the presence of `Session`.
class Session {
public:
    std::unique_ptr<IO::RandomAccessFile>& FileOf(FileId fileId) const;
    Image::CbcFile& CbcFileOf(FileId fileId) const;
    std::tuple<Image::CbcFile&, IO::RandomAccessFile&> File(FileId fileId) const;

    Session(Engine& engine);
    ~Session();

    Engine& GetEngine() const { return engine; }

    Arena& Allocator();

    Decode::Decoder& Decoder() const { return *decoder; }

private:
    friend class TypeEnvironment;
    friend class FieldLayoutManager;
    std::unique_ptr<TypeEnvironment> typeEnvironment;
    std::unique_ptr<FieldLayoutManager> fieldLayoutManager;
    Decode::Decoder* decoder;
    Arena arena;
    Engine& engine;
};

/// Builder of an engine.
class Loader {
public:
    Loader(void* resolverCtx = nullptr, SymbolResolveFn resolverFn = nullptr);
    Loader(Loader&& other);
    ~Loader();

    bool Load(std::unique_ptr<IO::RandomAccessFile> file, std::string_view fileName);
    Engine& Build();

    class Impl;

private:
    std::unique_ptr<Impl> loader;
};

} // namespace Engine
