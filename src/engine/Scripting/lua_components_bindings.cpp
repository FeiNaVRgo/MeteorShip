// lua_components_bind and the component handles: see LuaComponents.h
#include "engine/Scripting/LuaComponents.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Angle.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>
#include <sol/sol.hpp>

#include "engine/Core/Log.h"
#include "engine/Core/Name.h"
#include "engine/Scripting/LuaComponent.h"
#include "engine/Scripting/LuaValues.h"
#include "engine/Scripting/lua_component_refs.h"

namespace ms::engine::scripting {
    namespace {
        // Each component has two metatables, kept in the Lua registry under addresses
        // inside its description (any two distinct addresses would do).
        const void* referenceKey(const ecs::ComponentInfo& info) { return &info.luaName; }
        const void* valueKey(const ecs::ComponentInfo& info) { return &info.luaType; }
        // the metatable field naming whose handles it makes
        constexpr const char* ComponentField = "__component";

        // what a field table holds for each field (as Lua-owned userdata)
        struct FieldBinding {
            LuaFieldAccess access;
            const char* name = nullptr;      // the field's Lua name (kept alive by its info)
            const char* typeName = nullptr;  // for errors (kept alive by its info)
            std::size_t typeNameLength = 0;
        };

        constexpr std::size_t MaxArguments = 8;
        constexpr std::size_t MaxValueSize = 64;

        // what a reflected method's closure holds (as Lua-owned userdata)
        struct MethodBinding {
            const ecs::ComponentInfo* info = nullptr;
            const ecs::ComponentMethodInfo* method = nullptr;
            const LuaValue* result = nullptr;
            std::array<const LuaValue*, MaxArguments> arguments{};
        };

        // ---- numbers, bool and strings, read and written with the Lua C API ----

        template<typename N>
        LuaValue numberValue() {
            return LuaValue{
                .name = ecs::componentTypeName<N>(),
                .push = [](lua_State* L, const void* value) {
                    const N number = *static_cast<const N*>(value);
                    if constexpr (std::is_integral_v<N>) lua_pushinteger(L, static_cast<lua_Integer>(number));
                    else lua_pushnumber(L, static_cast<lua_Number>(number));
                },
                .assign = [](lua_State* L, const int index, void* value) {
                    if (!lua_isnumber(L, index)) return false;
                    if constexpr (std::is_integral_v<N>) {
                        int exact = 0;
                        const lua_Integer integer = lua_tointegerx(L, index, &exact);
                        *static_cast<N*>(value) = exact ? static_cast<N>(integer) : static_cast<N>(lua_tonumber(L, index));
                    } else {
                        *static_cast<N*>(value) = static_cast<N>(lua_tonumber(L, index));
                    }
                    return true;
                },
                .ops = ecs::valueOps<N>(),
            };
        }

        void addKnownValues(LuaValues& values) {
            values.add(typeid(float), numberValue<float>());
            values.add(typeid(double), numberValue<double>());
            values.add(typeid(int), numberValue<int>());
            values.add(typeid(unsigned int), numberValue<unsigned int>());
            values.add(typeid(long), numberValue<long>());
            values.add(typeid(unsigned long), numberValue<unsigned long>());
            values.add(typeid(long long), numberValue<long long>());
            values.add(typeid(unsigned long long), numberValue<unsigned long long>());
            values.add(typeid(std::int8_t), numberValue<std::int8_t>());
            values.add(typeid(std::uint8_t), numberValue<std::uint8_t>());
            values.add(typeid(std::int16_t), numberValue<std::int16_t>());
            values.add(typeid(std::uint16_t), numberValue<std::uint16_t>());
            values.add(typeid(char32_t), numberValue<char32_t>()); // a typed character (sf::Event::TextEntered)
            values.add(typeid(bool), LuaValue{
                .name = "bool",
                .push = [](lua_State* L, const void* value) { lua_pushboolean(L, *static_cast<const bool*>(value)); },
                .assign = [](lua_State* L, const int index, void* value) {
                    *static_cast<bool*>(value) = lua_toboolean(L, index) != 0;
                    return true;
                },
                .ops = ecs::valueOps<bool>(),
            });
            values.add(typeid(std::string), LuaValue{
                .name = "string",
                .push = [](lua_State* L, const void* value) {
                    const auto& text = *static_cast<const std::string*>(value);
                    lua_pushlstring(L, text.data(), text.size());
                },
                .assign = [](lua_State* L, const int index, void* value) {
                    if (lua_type(L, index) != LUA_TSTRING && lua_type(L, index) != LUA_TNUMBER) return false;
                    std::size_t length = 0;
                    const char* text = lua_tolstring(L, index, &length);
                    static_cast<std::string*>(value)->assign(text, length);
                    return true;
                },
                .ops = ecs::valueOps<std::string>(),
            });
            // an interned word (an event's action, an ability's name), as a string
            values.add(typeid(core::Name), LuaValue{
                .name = "name",
                .push = [](lua_State* L, const void* value) {
                    const auto text = static_cast<const core::Name*>(value)->view();
                    lua_pushlstring(L, text.data(), text.size());
                },
                .assign = [](lua_State* L, const int index, void* value) {
                    if (lua_type(L, index) != LUA_TSTRING) return false;
                    std::size_t length = 0;
                    const char* text = lua_tolstring(L, index, &length);
                    *static_cast<core::Name*>(value) = core::Name(std::string_view(text, length));
                    return true;
                },
                .ops = ecs::valueOps<core::Name>(),
            });
            values.add(typeid(sf::Vector2f), sol_lua_value<sf::Vector2f>());
            values.add(typeid(sf::Vector2i), sol_lua_value<sf::Vector2i>());
            values.add(typeid(sf::Vector2u), sol_lua_value<sf::Vector2u>());
            values.add(typeid(sf::Vector3f), sol_lua_value<sf::Vector3f>());
            values.add(typeid(sf::FloatRect), sol_lua_value<sf::FloatRect>());
            values.add(typeid(sf::IntRect), sol_lua_value<sf::IntRect>());
            values.add(typeid(sf::Angle), sol_lua_value<sf::Angle>());
            values.add(typeid(sf::Color), sol_lua_value<sf::Color>());
        }

        // ---- reading and writing a field ----

        void pushField(lua_State* L, const FieldBinding& field, const void* object) { push_field(L, field.access, object); }

        void assignField(lua_State* L, const FieldBinding& field, void* object, const int index) {
            if (!assign_field(L, field.access, object, index)) {
                throw std::runtime_error(std::string("field '") + field.name + "' takes a " +
                                         std::string(field.typeName, field.typeNameLength) + ", not a " + luaL_typename(L, index));
            }
        }

        ComponentHandle& handleAt(lua_State* L, const int index) {
            auto* handle = component_handle(L, index);
            if (!handle) throw std::runtime_error("expected a component");
            return *handle;
        }

        // ---- what a type inherits (LuaComponent::base) ----

        using BasePusher = LuaComponent::BasePusher;

        BasePusher basePusherAt(lua_State* L, const int index) {
            if (lua_type(L, index) != LUA_TUSERDATA) return nullptr;
            return *static_cast<BasePusher*>(lua_touserdata(L, index));
        }

        // a function found on the base, called on the live component. Upvalues: the
        // handle, the function, the base pusher. Arguments: the handle, the rest.
        int callOnBase(lua_State* L) {
            const int top = lua_gettop(L);
            const auto& handle = handleAt(L, lua_upvalueindex(1));
            void* object = handle.object();
            lua_pushvalue(L, lua_upvalueindex(2));
            basePusherAt(L, lua_upvalueindex(3))(L, object);
            for (int index = 2; index <= top; ++index) lua_pushvalue(L, index);
            lua_call(L, std::max(top, 1), LUA_MULTRET);
            const int results = lua_gettop(L) - top;
            for (int index = top + 1; index <= lua_gettop(L); ++index) detail::copyIfReference(L, index);
            return results;
        }

        // ---- __index and __newindex ----
        //
        // Upvalues of __index: 1 fields, 2 getters, 3 the handle kind's own getters
        // (entity, for references), 4 the kind's own methods (is_valid, reference
        // methods), 5 methods, 6 the base pusher (or nil). Fields come first: they are
        // what scripts read most.
        int indexComponent(lua_State* L) {
            auto& handle = handleAt(L, 1);
            lua_pushvalue(L, 2);
            if (lua_rawget(L, lua_upvalueindex(1)) == LUA_TUSERDATA) {
                const auto& field = *static_cast<const FieldBinding*>(lua_touserdata(L, -1));
                lua_pop(L, 1);
                pushField(L, field, handle.object());
                return 1;
            }
            lua_pop(L, 1);
            for (const int getters : {2, 3}) {
                lua_pushvalue(L, 2);
                if (lua_rawget(L, lua_upvalueindex(getters)) == LUA_TFUNCTION) {
                    lua_pushvalue(L, 1);
                    lua_call(L, 1, 1);
                    return 1;
                }
                lua_pop(L, 1);
            }
            for (const int methods : {4, 5}) {
                lua_pushvalue(L, 2);
                if (lua_rawget(L, lua_upvalueindex(methods)) != LUA_TNIL) return 1;
                lua_pop(L, 1);
            }
            if (const BasePusher pushBase = basePusherAt(L, lua_upvalueindex(6))) {
                pushBase(L, handle.object());
                lua_pushvalue(L, 2);
                lua_gettable(L, -2);
                lua_remove(L, -2);
                if (lua_type(L, -1) == LUA_TFUNCTION) {
                    lua_pushvalue(L, 1);
                    lua_insert(L, -2);
                    lua_pushvalue(L, lua_upvalueindex(6));
                    lua_pushcclosure(L, &sol::detail::static_trampoline<&callOnBase>, 3);
                    return 1;
                }
                detail::copyIfReference(L, lua_gettop(L));
                return 1;
            }
            lua_pushnil(L);
            return 1;
        }

        // Upvalues: 1 fields, 2 the base pusher (or nil), 3 the component's Lua name
        int newIndexComponent(lua_State* L) {
            auto& handle = handleAt(L, 1);
            lua_pushvalue(L, 2);
            if (lua_rawget(L, lua_upvalueindex(1)) == LUA_TUSERDATA) {
                const auto& field = *static_cast<const FieldBinding*>(lua_touserdata(L, -1));
                lua_pop(L, 1);
                assignField(L, field, handle.object(), 3);
                return 0;
            }
            lua_pop(L, 1);
            if (const BasePusher pushBase = basePusherAt(L, lua_upvalueindex(2))) {
                pushBase(L, handle.object());
                lua_pushvalue(L, 2);
                lua_pushvalue(L, 3);
                lua_settable(L, -3);
                return 0;
            }
            const char* key = lua_tostring(L, 2);
            throw std::runtime_error(std::string(lua_tostring(L, lua_upvalueindex(3))) + " has no field '" +
                                     (key ? key : "?") + "'");
        }

        int destroyValue(lua_State* L) {
            auto* handle = component_handle(L, 1);
            if (handle && handle->value) {
                handle->info->ops.destroy(handle->value);
                handle->value = nullptr;
                handle->info = nullptr;
            }
            return 0;
        }

        int tostringComponent(lua_State* L) {
            const auto& handle = handleAt(L, 1);
            if (handle.isReference()) {
                lua_pushfstring(L, "%s of entity %d", handle.info->luaType.c_str(), static_cast<int>(handle.entity));
            } else {
                lua_pushfstring(L, "%s", handle.info->luaType.c_str());
            }
            return 1;
        }

        // ---- reflected methods ----

        // Upvalue: the MethodBinding. Arguments: the handle, the method's arguments.
        int callMethod(lua_State* L) {
            const auto& binding = *static_cast<const MethodBinding*>(lua_touserdata(L, lua_upvalueindex(1)));
            const auto& method = *binding.method;
            void* object = component_object(L, 1, *binding.info);
            const std::size_t count = method.arguments.size();

            // every argument and the result in a buffer of its own, destroyed whatever happens
            alignas(std::max_align_t) unsigned char storage[MaxArguments + 1][MaxValueSize];
            std::array<void*, MaxArguments> arguments{};
            std::size_t made = 0;
            bool resultMade = false;
            struct Cleanup {
                const MethodBinding& binding;
                unsigned char (&storage)[MaxArguments + 1][MaxValueSize];
                std::size_t& made;
                bool& resultMade;
                ~Cleanup() {
                    for (std::size_t i = 0; i < made; ++i) binding.arguments[i]->ops.destroy(storage[i]);
                    if (resultMade) binding.result->ops.destroy(storage[MaxArguments]);
                }
            } cleanup{binding, storage, made, resultMade};

            for (std::size_t i = 0; i < count; ++i) {
                const auto* value = binding.arguments[i];
                value->ops.construct(storage[i]);
                ++made;
                arguments[i] = storage[i];
                if (!value->assign(L, static_cast<int>(i) + 2, storage[i])) {
                    throw std::runtime_error(method.luaName + ": argument " + std::to_string(i + 1) + " should be a " +
                                             std::string(value->name));
                }
            }
            if (binding.result) {
                binding.result->ops.construct(storage[MaxArguments]);
                resultMade = true;
            }
            method.invoke(object, arguments.data(), binding.result ? storage[MaxArguments] : nullptr);
            if (!binding.result) return 0;
            binding.result->push(L, storage[MaxArguments]);
            return 1;
        }

        bool fits(const LuaValue* value) {
            return value && value->ops.construct && value->ops.size <= MaxValueSize &&
                   value->ops.alignment <= alignof(std::max_align_t);
        }

        void addReflectedMethods(lua_State* L, const ecs::ComponentInfo& info, sol::table& methods) {
            const auto& values = LuaValues::instance();
            for (const auto& method : info.methods) {
                MethodBinding binding{.info = &info, .method = &method};
                bool usable = method.arguments.size() <= MaxArguments;
                if (method.result) {
                    binding.result = values.find(*method.result);
                    usable = usable && fits(binding.result);
                }
                for (std::size_t i = 0; usable && i < method.arguments.size(); ++i) {
                    binding.arguments[i] = values.find(*method.arguments[i]);
                    usable = fits(binding.arguments[i]);
                }
                if (!usable) {
                    log::warn("Lua: {}:{} is left out: Lua can't pass one of its arguments or its result",
                              info.luaType, method.luaName);
                    continue;
                }
                auto* stored = static_cast<MethodBinding*>(lua_newuserdatauv(L, sizeof(MethodBinding), 0));
                *stored = binding;
                lua_pushcclosure(L, &sol::detail::static_trampoline<&callMethod>, 1);
                methods[method.luaName] = sol::stack::pop<sol::object>(L);
            }
        }

        // ---- the ecs functions; upvalue 1: the ComponentInfo ----

        const ecs::ComponentInfo& infoUpvalue(lua_State* L) {
            return *static_cast<const ecs::ComponentInfo*>(lua_touserdata(L, lua_upvalueindex(1)));
        }

        // The ECS usertype's own pointer: what sol itself reads for an ECS& argument
        // (its checked conversion walks the type's metatables, a third of a get_ call).
        ecs::ECS& ecsAt(lua_State* L, const int index) {
            if (lua_type(L, index) != LUA_TUSERDATA) throw std::runtime_error("expected an ecs (call it as ecs:...)");
            auto* ecs = sol::stack::get<ecs::ECS*>(L, index);
            if (!ecs) throw std::runtime_error("expected an ecs (call it as ecs:...)");
            return *ecs;
        }

        ecs::Entity entityAt(lua_State* L, const int index) {
            if (!lua_isinteger(L, index)) throw std::runtime_error("expected an entity");
            return static_cast<ecs::Entity>(lua_tointeger(L, index));
        }

        // the entity's own component if it has one already: add never resets it (ECS5)
        int addComponent(lua_State* L) {
            const auto& info = infoUpvalue(L);
            auto& ecs = ecsAt(L, 1);
            const auto entity = entityAt(L, 2);
            if (!ecs.isEntityAlive(entity)) throw std::runtime_error("add on a dead entity");
            (void)ecs.addComponent(info, entity);
            push_component_reference(L, info, ecs, entity);
            return 1;
        }

        int hasComponent(lua_State* L) {
            const auto& info = infoUpvalue(L);
            lua_pushboolean(L, ecsAt(L, 1).hasComponent(info, entityAt(L, 2)));
            return 1;
        }

        int getComponent(lua_State* L) {
            const auto& info = infoUpvalue(L);
            auto& ecs = ecsAt(L, 1);
            const auto entity = entityAt(L, 2);
            if (!ecs.hasComponent(info, entity)) throw std::runtime_error("entity has no " + info.luaName + " component");
            push_component_reference(L, info, ecs, entity);
            return 1;
        }

        int removeComponent(lua_State* L) {
            ecsAt(L, 1).removeComponent(infoUpvalue(L), entityAt(L, 2));
            return 0;
        }

        int entitiesWith(lua_State* L) {
            const auto entities = ecsAt(L, 1).entitiesWith(infoUpvalue(L));
            lua_createtable(L, static_cast<int>(entities.size()), 0);
            for (std::size_t i = 0; i < entities.size(); ++i) {
                lua_pushinteger(L, entities[i]);
                lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
            }
            return 1;
        }

        // The entity list is copied first, so the callback may add or remove components
        // and entities. Entities that lost the component during the loop are skipped.
        int forEach(lua_State* L) {
            const auto& info = infoUpvalue(L);
            auto& ecs = ecsAt(L, 1);
            luaL_checktype(L, 2, LUA_TFUNCTION);
            for (const auto entity : ecs.entitiesWith(info)) {
                if (!ecs.hasComponent(info, entity)) continue;
                lua_pushvalue(L, 2);
                lua_pushinteger(L, entity);
                push_component_reference(L, info, ecs, entity);
                if (lua_pcall(L, 2, 0, 0) != LUA_OK) {
                    std::string error = lua_tostring(L, -1) ? lua_tostring(L, -1) : "an error";
                    lua_pop(L, 1);
                    throw std::runtime_error("for_each_" + info.luaName + " callback failed: " + error);
                }
            }
            return 0;
        }

        // Type.new(): a value with its default constructor
        int newValue(lua_State* L) {
            const auto& info = infoUpvalue(L);
            auto* handle = static_cast<ComponentHandle*>(
                lua_newuserdatauv(L, sizeof(ComponentHandle) + info.ops.alignment + info.ops.size, 0));
            *handle = ComponentHandle{.info = &info};
            void* raw = handle + 1;
            std::size_t space = info.ops.alignment + info.ops.size;
            void* at = std::align(info.ops.alignment, info.ops.size, raw, space);
            info.ops.construct(at);
            handle->value = at;
            lua_rawgetp(L, LUA_REGISTRYINDEX, valueKey(info));
            lua_setmetatable(L, -2);
            return 1;
        }

        int isValid(lua_State* L) {
            const auto* handle = component_handle(L, 1);
            lua_pushboolean(L, handle && handle->find() != nullptr);
            return 1;
        }

        int entityOf(lua_State* L) {
            lua_pushinteger(L, handleAt(L, 1).entity);
            return 1;
        }

        template<lua_CFunction F>
        void pushWithInfo(lua_State* L, const ecs::ComponentInfo& info) {
            lua_pushlightuserdata(L, const_cast<ecs::ComponentInfo*>(&info));
            lua_pushcclosure(L, &sol::detail::static_trampoline<F>, 1);
        }

        template<lua_CFunction F>
        sol::object closure(lua_State* L, const ecs::ComponentInfo& info) {
            pushWithInfo<F>(L, info);
            return sol::stack::pop<sol::object>(L);
        }

        // the field table: Lua name -> FieldBinding; fields Lua can't hold are logged
        sol::table makeFields(sol::state& lua, const ecs::ComponentInfo& info) {
            lua_State* L = lua.lua_state();
            sol::table fields = lua.create_table();
            for (const auto& field : info.fields) {
                if (field.hidden) continue;
                const auto access = lua_field_access(field);
                if (!access) {
                    log::warn("Lua: {}.{} is left out: Lua has no way to hold a {} (see engine/Scripting/LuaValues.h)",
                              info.luaType, field.luaName, field.typeName);
                    continue;
                }
                const FieldBinding binding{.access = *access, .name = field.luaName.c_str(),
                                           .typeName = field.typeName.data(), .typeNameLength = field.typeName.size()};
                auto* stored = static_cast<FieldBinding*>(lua_newuserdatauv(L, sizeof(FieldBinding), 0));
                *stored = binding;
                fields[field.luaName] = sol::stack::pop<sol::object>(L);
            }
            return fields;
        }

        // pushes a metatable for one kind of handle of the component
        void pushMetatable(lua_State* L, const ecs::ComponentInfo& info, const char* name, const sol::table& fields,
                           const sol::table& getters, const sol::table& ownGetters, const sol::table& ownMethods,
                           const sol::table& methods, const BasePusher base, const bool finalizer) {
            lua_newtable(L);
            const int metatable = lua_gettop(L);
            const auto pushBase = [&] {
                if (!base) {
                    lua_pushnil(L);
                    return;
                }
                *static_cast<BasePusher*>(lua_newuserdatauv(L, sizeof(BasePusher), 0)) = base;
            };

            sol::stack::push(L, fields);
            sol::stack::push(L, getters);
            sol::stack::push(L, ownGetters);
            sol::stack::push(L, ownMethods);
            sol::stack::push(L, methods);
            pushBase();
            lua_pushcclosure(L, &sol::detail::static_trampoline<&indexComponent>, 6);
            lua_setfield(L, metatable, "__index");

            sol::stack::push(L, fields);
            pushBase();
            lua_pushstring(L, info.luaType.c_str());
            lua_pushcclosure(L, &sol::detail::static_trampoline<&newIndexComponent>, 3);
            lua_setfield(L, metatable, "__newindex");

            lua_pushcfunction(L, &sol::detail::static_trampoline<&tostringComponent>);
            lua_setfield(L, metatable, "__tostring");
            if (finalizer) {
                lua_pushcfunction(L, &destroyValue);
                lua_setfield(L, metatable, "__gc");
            }
            lua_pushlightuserdata(L, const_cast<ecs::ComponentInfo*>(&info));
            lua_setfield(L, metatable, ComponentField);
            lua_pushstring(L, name);
            lua_setfield(L, metatable, "__name");
        }

        constexpr const char* notRegistered =
            "a marked component is registered when C++ uses it as a component (addComponent<T>, "
            "getComponent<T>, ...) or when a .cpp names it with MS_USE_COMPONENT(T); one neither uses "
            "isn't there for Lua";

        // ECS's fallback for keys it doesn't have: a component accessor (add_x, get_x, ...)
        // for a component that isn't registered says so; anything else is nil as before
        int missingEcsKey(lua_State* L) {
            if (lua_type(L, 2) != LUA_TSTRING) return 0;
            const std::string_view key = lua_tostring(L, 2);
            static constexpr std::array prefixes{"add_", "has_", "get_", "remove_", "entities_with_", "for_each_"};
            for (const std::string_view prefix : prefixes) {
                if (key.size() > prefix.size() && key.starts_with(prefix)) {
                    const std::string name(key.substr(prefix.size()));
                    return luaL_error(L, "ecs has no %s: no registered component has the Lua name '%s'; %s",
                                      std::string(key).c_str(), name.c_str(), notRegistered);
                }
            }
            return 0;
        }

        // components[name] for a name no registered component has
        int missingComponent(lua_State* L) {
            const char* name = lua_type(L, 2) == LUA_TSTRING ? lua_tostring(L, 2) : "?";
            return luaL_error(L, "components.%s: no registered component is called '%s'; %s", name, name, notRegistered);
        }

        void bindOne(sol::state& lua, sol::usertype<ecs::ECS>& ecsType, sol::table& types, const ecs::ComponentInfo& info) {
            lua_State* L = lua.lua_state();
            sol::table type = lua.create_table();
            sol::table methods = lua.create_table();
            sol::table referenceMethods = lua.create_table();
            sol::table getters = lua.create_table();
            sol::table referenceGetters = lua.create_table();
            sol::table none = lua.create_table();
            const sol::table fields = makeFields(lua, info);

            addReflectedMethods(L, info, methods);
            lua_pushcfunction(L, &isValid);
            referenceMethods["is_valid"] = sol::stack::pop<sol::object>(L);
            lua_pushcfunction(L, &sol::detail::static_trampoline<&entityOf>);
            referenceGetters["entity"] = sol::stack::pop<sol::object>(L);
            if (info.ops.construct) type["new"] = closure<&newValue>(L, info);

            LuaComponent helper(lua, info, type, methods, referenceMethods, getters);
            if (info.luaHelper) info.luaHelper(helper);

            pushMetatable(L, info, ("ComponentRef_" + info.luaName).c_str(), fields, getters, referenceGetters,
                          referenceMethods, methods, helper.basePusher(), false);
            lua_rawsetp(L, LUA_REGISTRYINDEX, referenceKey(info));
            pushMetatable(L, info, info.luaType.c_str(), fields, getters, none, none, methods, helper.basePusher(),
                          !info.ops.triviallyDestructible);
            lua_rawsetp(L, LUA_REGISTRYINDEX, valueKey(info));

            ecsType["add_" + info.luaName] = closure<&addComponent>(L, info);
            ecsType["has_" + info.luaName] = closure<&hasComponent>(L, info);
            ecsType["get_" + info.luaName] = closure<&getComponent>(L, info);
            ecsType["remove_" + info.luaName] = closure<&removeComponent>(L, info);
            ecsType["entities_with_" + info.luaName] = closure<&entitiesWith>(L, info);
            ecsType["for_each_" + info.luaName] = closure<&forEach>(L, info);

            lua[info.luaType] = type;
            types[std::string(info.name)] = type;
        }
    }

    LuaValues& LuaValues::instance() {
        static LuaValues values = [] {
            LuaValues made;
            addKnownValues(made);
            return made;
        }();
        return values;
    }

    std::optional<LuaFieldAccess> lua_field_access(const core::FieldInfo& field) {
        LuaFieldAccess access{.offset = field.offset, .maybe = field.maybe};
        if (field.enumSize > 0) {
            access.enumSize = field.enumSize;
            access.enumSigned = field.enumSigned;
        } else if (!(access.value = LuaValues::instance().find(*field.type))) {
            return std::nullopt;
        }
        return access;
    }

    void push_field(lua_State* L, const LuaFieldAccess& field, const void* object) {
        const auto* at = static_cast<const unsigned char*>(object) + field.offset;
        if (field.maybe && *reinterpret_cast<const ecs::Entity*>(at) == ecs::NullEntity) {
            lua_pushnil(L);
            return;
        }
        if (field.value) {
            field.value->push(L, at);
            return;
        }
        std::int64_t number = 0;
        switch (field.enumSize) {
            case 1: number = field.enumSigned ? *reinterpret_cast<const std::int8_t*>(at) : *at; break;
            case 2: number = field.enumSigned ? *reinterpret_cast<const std::int16_t*>(at) : *reinterpret_cast<const std::uint16_t*>(at); break;
            case 4: number = field.enumSigned ? *reinterpret_cast<const std::int32_t*>(at) : *reinterpret_cast<const std::uint32_t*>(at); break;
            default: number = *reinterpret_cast<const std::int64_t*>(at); break;
        }
        lua_pushinteger(L, static_cast<lua_Integer>(number));
    }

    bool assign_field(lua_State* L, const LuaFieldAccess& field, void* object, const int index) {
        auto* at = static_cast<unsigned char*>(object) + field.offset;
        if (field.maybe && lua_isnil(L, index)) {
            constexpr ecs::Entity none = ecs::NullEntity;
            std::memcpy(at, &none, sizeof(none));
            return true;
        }
        if (field.value) return field.value->assign(L, index, at);
        if (!lua_isnumber(L, index)) return false;
        const auto number = static_cast<std::int64_t>(lua_tointeger(L, index));
        switch (field.enumSize) {
            case 1: { const auto v = static_cast<std::int8_t>(number); std::memcpy(at, &v, 1); break; }
            case 2: { const auto v = static_cast<std::int16_t>(number); std::memcpy(at, &v, 2); break; }
            case 4: { const auto v = static_cast<std::int32_t>(number); std::memcpy(at, &v, 4); break; }
            default: std::memcpy(at, &number, 8); break;
        }
        return true;
    }

    void* ComponentHandle::find() const {
        if (value) return value;
        return ecs && info ? ecs->tryGetComponent(*info, entity) : nullptr;
    }

    void* ComponentHandle::object() const {
        if (void* found = find()) return found;
        throw std::runtime_error("stale component reference: entity " + std::to_string(entity) + " no longer has its " +
                                 (info ? info->luaName : std::string("component")));
    }

    ComponentHandle* component_handle(lua_State* L, const int index) {
        if (lua_type(L, index) != LUA_TUSERDATA || !lua_getmetatable(L, index)) return nullptr;
        const bool ours = lua_getfield(L, -1, ComponentField) == LUA_TLIGHTUSERDATA;
        lua_pop(L, 2);
        return ours ? static_cast<ComponentHandle*>(lua_touserdata(L, index)) : nullptr;
    }

    void* component_object(lua_State* L, const int index, const ecs::ComponentInfo& info) {
        const auto* handle = component_handle(L, index);
        if (!handle || handle->info != &info) {
            throw std::runtime_error("expected a " + info.luaType + " (call it as value:method(...))");
        }
        return handle->object();
    }

    void push_component_reference(lua_State* L, const ecs::ComponentInfo& info, ecs::ECS& ecs, const ecs::Entity entity) {
        auto* handle = static_cast<ComponentHandle*>(lua_newuserdatauv(L, sizeof(ComponentHandle), 0));
        *handle = ComponentHandle{.info = &info, .ecs = &ecs, .entity = entity};
        lua_rawgetp(L, LUA_REGISTRYINDEX, referenceKey(info));
        lua_setmetatable(L, -2);
    }

    void push_component_value(lua_State* L, const ecs::ComponentInfo& info, const void* from) {
        if (!info.ops.copy) throw std::runtime_error(info.luaType + " can't be copied into Lua");
        auto* handle = static_cast<ComponentHandle*>(
            lua_newuserdatauv(L, sizeof(ComponentHandle) + info.ops.alignment + info.ops.size, 0));
        *handle = ComponentHandle{.info = &info};
        void* raw = handle + 1;
        std::size_t space = info.ops.alignment + info.ops.size;
        void* at = std::align(info.ops.alignment, info.ops.size, raw, space);
        info.ops.copy(at, from);
        handle->value = at;
        lua_rawgetp(L, LUA_REGISTRYINDEX, valueKey(info));
        lua_setmetatable(L, -2);
    }

    void lua_components_bind(sol::state& lua, sol::usertype<ecs::ECS>& ecsType) {
        sol::table types = lua.create_named_table("components");
        sol::table typesMeta = lua.create_table();
        typesMeta[sol::meta_function::index] = &missingComponent;
        types[sol::metatable_key] = typesMeta;
        ecsType[sol::meta_function::index] = &missingEcsKey;
        std::unordered_set<std::string> luaNames;
        std::unordered_set<std::string> luaTypes;
        for (const auto& info : ecs::ComponentRegistry::instance().components()) {
            if (!luaNames.insert(info->luaName).second || !luaTypes.insert(info->luaType).second) {
                throw std::logic_error("two components want the Lua name " + info->luaName + " / " + info->luaType +
                                       "; give one another with MS_COMPONENT_WITH(.lua_name = ..., .lua_type = ...)");
            }
            bindOne(lua, ecsType, types, *info);
        }
    }
}
