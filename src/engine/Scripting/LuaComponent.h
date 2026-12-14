#ifndef METEORSHIP_LUACOMPONENT_H
#define METEORSHIP_LUACOMPONENT_H

// What a component's Lua helper gets (the mark's `.lua`, engine/ECS/ComponentMark.h): its
// Lua type while it is being made, to add what fields alone don't give. The component's
// own type comes from each function's first parameter.
//
//   void lua_hitbox_helpers(scripting::LuaComponent& type) {
//       type.method("clear", [](Hitbox& hitbox) { hitbox.rectangles.clear(); });  // hitbox:clear()
//       type.property("rectangle_count", [](const Hitbox& h) { return h.rectangles.size(); });
//       type.function("empty", [] { return Hitbox{}; });                          // Hitbox.empty()
//   }
//
// method and property work on references (ecs:get_hitbox(e)) and on values
// (Hitbox.new()) alike; reference_method only on references, for what must find the
// component again later (a PartRef, engine/Scripting/lua_component_refs.h). A result that
// is a reference comes back as a copy, and a marked component comes back as a value Lua
// owns. Helpers are sol code: define them in a *_bindings.cpp.

#include "engine/Scripting/sol_optional_compat.h"

#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <sol/sol.hpp>

#include "engine/ECS/ComponentInfo.h"
#include "engine/Scripting/LuaComponents.h"
#include "engine/Scripting/lua_component_refs.h"

namespace ms::engine::scripting {
    namespace detail {
        template<typename... Ts>
        struct Types {};

        template<typename F>
        struct Signature : Signature<decltype(&std::remove_cvref_t<F>::operator())> {};
        template<typename R, typename... Args>
        struct Signature<R (*)(Args...)> {
            using Result = R;
            using Arguments = Types<Args...>;
        };
        template<typename R, typename... Args>
        struct Signature<R(Args...)> : Signature<R (*)(Args...)> {};
        template<typename C, typename R, typename... Args>
        struct Signature<R (C::*)(Args...) const> : Signature<R (*)(Args...)> {};
        template<typename C, typename R, typename... Args>
        struct Signature<R (C::*)(Args...)> : Signature<R (*)(Args...)> {};

        template<typename Types_>
        struct FirstOf;
        template<typename First, typename... Others>
        struct FirstOf<Types<First, Others...>> {
            using Self = First;
            using Rest = Types<Others...>;
        };

        // what a helper's function gives back, as Lua should get it
        template<typename R, typename Call>
        decltype(auto) returned(lua_State* L, Call&& call) {
            using Plain = std::remove_cvref_t<R>;
            if constexpr (std::is_void_v<R>) {
                call();
            } else if constexpr (ecs::isMarkedComponent<Plain>()) {
                const Plain result = call();
                push_component_value(L, *ecs::componentInfo<Plain>(), &result);
                return sol::stack::pop<sol::object>(L);
            } else if constexpr (std::is_lvalue_reference_v<R>) {
                return Plain(call());
            } else {
                return call();
            }
        }

        template<typename Base, typename T>
        void pushBase(lua_State* L, void* object) {
            sol::stack::push<Base*>(L, static_cast<Base*>(static_cast<T*>(object)));
        }
    }

    class LuaComponent {
    public:
        using BasePusher = void (*)(lua_State* L, void* object);

        LuaComponent(sol::state& lua, const ecs::ComponentInfo& info, sol::table type, sol::table methods,
                     sol::table referenceMethods, sol::table getters)
            : lua_(lua), info_(info), type_(std::move(type)), methods_(std::move(methods)),
              referenceMethods_(std::move(referenceMethods)), getters_(std::move(getters)) {}

        [[nodiscard]] sol::state& lua() const { return lua_; }
        [[nodiscard]] const ecs::ComponentInfo& info() const { return info_; }
        // the global type table (Hitbox): put constants on it, type.type()["Kind"] = ...
        [[nodiscard]] sol::table& type() { return type_; }
        [[nodiscard]] BasePusher basePusher() const { return basePusher_; }

        // value:name(...) and ref:name(...): f(T& or const T&, ...)
        template<typename F>
        void method(const std::string_view name, F f) {
            methods_[std::string(name)] = wrapSelf(std::move(f));
        }

        // value.name and ref.name, read-only: f(const T&)
        template<typename F>
        void property(const std::string_view name, F f) {
            getters_[std::string(name)] = wrapSelf(std::move(f));
        }

        // ref:name(...) on references only: f(const ComponentRef<T>&, ...)
        template<typename F>
        void reference_method(const std::string_view name, F f) {
            using Signature = detail::Signature<F>;
            using First = detail::FirstOf<typename Signature::Arguments>;
            using T = std::remove_cvref_t<decltype(std::declval<typename First::Self>().get())>;
            requireOwn<T>();
            referenceMethods_[std::string(name)] = [&]<typename... Rest>(detail::Types<Rest...>) {
                return [f = std::move(f), info = &info_](sol::this_state state, sol::stack_object self, Rest... rest)
                           -> decltype(auto) {
                    auto* handle = component_handle(state, self.stack_index());
                    if (!handle || handle->info != info || !handle->isReference()) {
                        throw std::runtime_error("this needs a reference to an entity's " + info->luaName);
                    }
                    const ComponentRef<T> ref{handle->ecs, handle->entity};
                    return detail::returned<typename Signature::Result>(state, [&]() -> decltype(auto) {
                        return f(ref, std::forward<Rest>(rest)...);
                    });
                };
            }(typename First::Rest{});
        }

        // Type.name(...): a function on the type table
        template<typename F>
        void function(const std::string_view name, F f) {
            using Signature = detail::Signature<F>;
            type_.set_function(std::string(name), [&]<typename... Args>(detail::Types<Args...>) {
                return [f = std::move(f)](sol::this_state state, Args... args) -> decltype(auto) {
                    return detail::returned<typename Signature::Result>(state, [&]() -> decltype(auto) {
                        return f(std::forward<Args>(args)...);
                    });
                };
            }(typename Signature::Arguments{}));
        }

        // T derives from Base, whose Lua usertype is bound: what T's own Lua type doesn't
        // have is looked up on Base (a Transform's position, rotation, move...)
        template<typename T, typename Base>
            requires std::derived_from<T, Base>
        void base() {
            requireOwn<T>();
            basePusher_ = &detail::pushBase<Base, T>;
        }

    private:
        sol::state& lua_;
        const ecs::ComponentInfo& info_;
        sol::table type_;
        sol::table methods_;
        sol::table referenceMethods_;
        sol::table getters_;
        BasePusher basePusher_ = nullptr;

        template<typename T>
        void requireOwn() const {
            if (ecs::componentInfo<T>() != &info_) {
                throw std::logic_error("a Lua helper of " + std::string(info_.name) + " was given a function for " +
                                       std::string(ecs::componentTypeName<T>()));
            }
        }

        template<typename F>
        auto wrapSelf(F f) {
            using Signature = detail::Signature<F>;
            using First = detail::FirstOf<typename Signature::Arguments>;
            using T = std::remove_cvref_t<typename First::Self>;
            requireOwn<T>();
            return [&]<typename... Rest>(detail::Types<Rest...>) {
                return [f = std::move(f), info = &info_](sol::this_state state, sol::stack_object self, Rest... rest)
                           -> decltype(auto) {
                    T& object = *static_cast<T*>(component_object(state, self.stack_index(), *info));
                    return detail::returned<typename Signature::Result>(state, [&]() -> decltype(auto) {
                        return f(object, std::forward<Rest>(rest)...);
                    });
                };
            }(typename First::Rest{});
        }
    };
}

#endif // METEORSHIP_LUACOMPONENT_H
