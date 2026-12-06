// TEMP until ABI lands
#include "hefesto/plugin/registry/runtime.hpp"
namespace hefesto::plugin {
InstanceFactory Runtime::default_factory() const {
  return [](const LoadRequest&) -> diag::Outcome<std::unique_ptr<Instance>> {
    return diag::make("PLUGIN-LOAD-013", "temp");
  };
}
}  // namespace hefesto::plugin
