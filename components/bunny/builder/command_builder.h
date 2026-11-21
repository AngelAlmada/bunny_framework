#pragma once
#include "../metadata/metadata.h"
#include "../types/bunny_types.h"
#include "../capabilities/command_capability.h"
#include "esp_log.h"
#include <type_traits>
#include <utility>

namespace bunny
{

    /**
     * CommandBuilder — fluent API for declaring a command capability.
     *
     * Usage:
     *   Bunny.command("setFanState")
     *        .description("Turn fan ON or OFF")
     *        .param("state", STRING, "ON or OFF")
     *        .affects("fanState")
     *        .execute([](const Params& p) {
     *            gpio_set_level(FAN_PIN, strcmp(p.get_string("state"), "ON") == 0 ? 1 : 0);
     *        });
     */
    class CommandBuilder
    {
    public:
        explicit CommandBuilder(const char *name) : _name(name) {}

        CommandBuilder &description(const char *desc)
        {
            _meta.description = desc;
            return *this;
        }

        CommandBuilder &param(const char *pname, Type type,
                              const char *desc = nullptr, bool required = true)
        {
            if (_meta.param_count < MAX_PARAMS)
            {
                _meta.params[_meta.param_count++] = {pname, type, desc, required};
            }
            else
            {
                ESP_LOGE("bunny_builder", "Command '%s': MAX_PARAMS (%zu) reached, discarding param '%s'",
                         _name ? _name : "unnamed", MAX_PARAMS, pname ? pname : "");
            }
            return *this;
        }

        CommandBuilder &tag(const char *t)
        {
            if (_meta.tag_count < MAX_TAGS)
            {
                _meta.tags[_meta.tag_count++] = t;
            }
            else
            {
                ESP_LOGE("bunny_builder", "Command '%s': MAX_TAGS (%zu) reached, discarding tag '%s'",
                         _name ? _name : "unnamed", MAX_TAGS, t ? t : "");
            }
            return *this;
        }

        CommandBuilder &affects(const char *cap)
        {
            if (_meta.affects_count < MAX_AFFECTS)
            {
                _meta.affects[_meta.affects_count++] = cap;
            }
            else
            {
                ESP_LOGE("bunny_builder", "Command '%s': MAX_AFFECTS (%zu) reached, discarding affects '%s'",
                         _name ? _name : "unnamed", MAX_AFFECTS, cap ? cap : "");
            }
            return *this;
        }

        CommandBuilder &returns(Type t)
        {
            _meta.returns_type = t;
            return *this;
        }

        CommandBuilder &example(const char *ex)
        {
            _meta.example = ex;
            return *this;
        }

        /**
         * Finalizes the capability with its execute hook and registers it.
         * Returns a pointer to the allocated capability (owned by the Registry).
         */
        CommandCapability *execute_impl(CommandExecuteFn exec_fn);

        CommandCapability *execute(CommandExecuteFn exec_fn);

        template <typename F>
        CommandCapability *execute(F fn)
        {
            if constexpr (std::is_invocable_v<F, const Params&>) {
                using Ret = std::invoke_result_t<F, const Params&>;
                if constexpr (std::is_same_v<Ret, bool>) {
                    return execute_impl(CommandExecuteFn(std::move(fn)));
                } else {
                    return execute_impl([fn = std::move(fn)](const Params& p) -> bool {
                        fn(p);
                        return true;
                    });
                }
            } else if constexpr (std::is_invocable_v<F>) {
                using Ret = std::invoke_result_t<F>;
                if constexpr (std::is_same_v<Ret, bool>) {
                    return execute_impl([fn = std::move(fn)](const Params&) -> bool {
                        return fn();
                    });
                } else {
                    return execute_impl([fn = std::move(fn)](const Params&) -> bool {
                        fn();
                        return true;
                    });
                }
            } else {
                static_assert(!sizeof(F), "Callable signature incompatible with CommandBuilder::execute");
            }
        }


    private:
        const char *_name{nullptr};
        Metadata _meta{};
    };

} // namespace bunny
