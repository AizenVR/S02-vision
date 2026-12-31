#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>

// Read-only acquisition contract shared by network and movement adapters.
// A validated local actor is supplied by the existing roster/visuals source;
// its implementation type is not inferred from obfuscated dump class names.
namespace local_command_snapshot {
enum class Status : uint8_t {
    Valid,
    MissingLocal,
    OwnerUnreadable,
    NotLocal,
    WorldUnreadable,
    WrongWorld,
    StoreUnreadable,
    WrongStore,
    CommandUnreadable,
    WrongCommand,
    TokenUnreadable,
    WorldChanged,
    CommandChanged,
    OwnerChanged,
    StoreChanged,
    TokenChanged,
};
struct Snapshot {
    uint64_t world{};
    uint64_t store{};
    uint64_t command{};
    uint32_t token{};
};
inline constexpr const char* label(Status status) noexcept {
    switch (status) {
        case Status::Valid: return "Comando local validado";
        case Status::MissingLocal: return "Aguardando jogador local";
        case Status::OwnerUnreadable: return "Propriedade de jogador local ilegível";
        case Status::NotLocal: return "Jogador local não confirmado";
        case Status::WorldUnreadable: return "Mundo local indisponível";
        case Status::WrongWorld: return "Classe do mundo local incompatível";
        case Status::StoreUnreadable: return "Armazenamento de comandos indisponível";
        case Status::WrongStore: return "Classe do armazenamento incompatível";
        case Status::CommandUnreadable: return "Comando local indisponível";
        case Status::WrongCommand: return "Classe do comando local incompatível";
        case Status::TokenUnreadable: return "Token do comando local ilegível";
        case Status::WorldChanged: return "Mundo local alterado durante leitura";
        case Status::CommandChanged: return "Comando local alterado durante leitura";
        case Status::OwnerChanged: return "Proprietário local alterado durante leitura";
        case Status::StoreChanged: return "Armazenamento local alterado durante leitura";
        case Status::TokenChanged: return "Token local alterado durante leitura";
    }
    return "Falha desconhecida do comando local";
}
template <class Read, class Pointer, class Type>
Status acquire(uint64_t local, uint64_t owned_offset, uint64_t world_offset,
               Read&& read, Pointer&& pointer, Type&& has_type,
               Snapshot& out) {
    out = {};
    Snapshot candidate{};
    if (!pointer(local)) return Status::MissingLocal;
    if (local > UINT64_MAX - owned_offset || local > UINT64_MAX - world_offset)
        return Status::MissingLocal;
    uint8_t owned = 0;
    if (!read(local + owned_offset, &owned, sizeof(owned)))
        return Status::OwnerUnreadable;
    if (!owned) return Status::NotLocal;
    if (!read(local + world_offset, &candidate.world, sizeof(candidate.world)) || !pointer(candidate.world))
        return Status::WorldUnreadable;
    if (!has_type(candidate.world, "ggk")) return Status::WrongWorld;
    if (!read(candidate.world + 0x28, &candidate.store, sizeof(candidate.store)) || !pointer(candidate.store))
        return Status::StoreUnreadable;
    if (!has_type(candidate.store, "lyp")) return Status::WrongStore;
    if (!read(candidate.store + 0x10, &candidate.command, sizeof(candidate.command)) || !pointer(candidate.command))
        return Status::CommandUnreadable;
    if (!has_type(candidate.command, "ubz")) return Status::WrongCommand;
    if (!read(candidate.command + 0x10, &candidate.token, sizeof(candidate.token)))
        return Status::TokenUnreadable;
    uint64_t world_after = 0, command_after = 0, store_after = 0;
    uint32_t token_after = 0;
    uint8_t owner_after = 0;
    if (!read(local + world_offset, &world_after, sizeof(world_after)) ||
        world_after != candidate.world) return Status::WorldChanged;
    if (!read(candidate.world + 0x28, &store_after, sizeof(store_after)) ||
        store_after != candidate.store) return Status::StoreChanged;
    if (!read(candidate.store + 0x10, &command_after, sizeof(command_after)) ||
        command_after != candidate.command) return Status::CommandChanged;
    if (!read(candidate.command + 0x10, &token_after, sizeof(token_after)) ||
        token_after != candidate.token) return Status::TokenChanged;
    if (!read(local + owned_offset, &owner_after, sizeof(owner_after)) ||
        owner_after != owned) return Status::OwnerChanged;
    out = candidate;
    return Status::Valid;
}
// Retry a short-lived command-pool rotation, never a class/owner mismatch.
template<class Read, class Pointer, class Type>
Status acquire_stable(uint64_t local, uint64_t owner_offset, uint64_t world_offset,
                      Read&& read, Pointer&& pointer, Type&& type, Snapshot& out) {
    Status status = Status::MissingLocal;
    for (unsigned attempt=0; attempt<3; ++attempt) {
        Snapshot candidate{};
        status=acquire(local,owner_offset,world_offset,read,pointer,type,candidate);
        if (status==Status::Valid) {out=candidate;return status;}
        if (status != Status::WorldChanged && status != Status::StoreChanged &&
            status != Status::CommandChanged && status != Status::TokenChanged &&
            status != Status::OwnerChanged) break;
    }
    out={};
    return status;
}
}  // namespace local_command_snapshot
