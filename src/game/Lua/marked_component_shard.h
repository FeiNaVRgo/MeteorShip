#ifndef METEORSHIP_MARKED_COMPONENT_SHARD_H
#define METEORSHIP_MARKED_COMPONENT_SHARD_H

// What each lua_marked_components_<k>_bindings.cpp (made by CMakeLists.txt, in the build
// folder) compiles: one shard of the component registry (engine/Scripting/ComponentRegistry.h)
// over everything in ms. Every shard includes the same headers in the same order, so they
// all number the components alike.

#include "game/Lua/marked_headers.h" // made by cmake/FindMarkedHeaders.cmake
#include "engine/Scripting/ComponentRegistry.h"

namespace ms::lua {
    template<std::size_t Shard, std::size_t Shards>
    void bind_marked_shard([[maybe_unused]] sol::state& lua, [[maybe_unused]] sol::usertype<engine::ecs::ECS>& ecsType,
                           [[maybe_unused]] sol::table& types) {
#if defined(__cpp_impl_reflection)
        engine::scripting::bind_marked_components<^^ms, Shard, Shards>(lua, ecsType, types);
#endif
    }
}

#endif // METEORSHIP_MARKED_COMPONENT_SHARD_H
