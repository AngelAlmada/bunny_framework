#include "sensor_builder.h"
#include "command_builder.h"
#include "event_builder.h"
#include "state_builder.h"
#include "../registry/registry.h"
#include "esp_log.h"
#include <utility>

namespace bunny {

// SensorBuilder
SensorCapability* SensorBuilder::build(SensorReadFn read_fn) {
    auto* cap = new SensorCapability(_name, _meta, std::move(read_fn));
    if (!Registry::instance().register_capability(cap)) {
        delete cap;
        return nullptr;
    }
    return cap;
}

// CommandBuilder
CommandCapability* CommandBuilder::execute_impl(CommandExecuteFn exec_fn) {
    auto* cap = new CommandCapability(_name, _meta, std::move(exec_fn));
    if (!Registry::instance().register_capability(cap)) {
        delete cap;
        return nullptr;
    }
    return cap;
}

CommandCapability* CommandBuilder::execute(CommandExecuteFn exec_fn) {
    return execute_impl(std::move(exec_fn));
}

// EventBuilder
EventCapability* EventBuilder::build(EventEmitFn on_emit) {
    auto* cap = new EventCapability(_name, _meta, std::move(on_emit));
    if (!Registry::instance().register_capability(cap)) {
        delete cap;
        return nullptr;
    }
    return cap;
}

// StateBuilder
StateCapability* StateBuilder::build(StateGetFn get_fn, StateSetFn set_fn) {
    auto* cap = new StateCapability(_name, _meta, _state_type,
                                    std::move(get_fn), std::move(set_fn));
    if (!Registry::instance().register_capability(cap)) {
        delete cap;
        return nullptr;
    }
    return cap;
}

} // namespace bunny
