// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hf_value across the ABI (see values.hpp).
// Owner: CMD (openspec/changes/m13-plugins design D3, D5).

#include "hefesto/plugin/bridge/values.hpp"

#include <type_traits>
#include <utility>
#include <variant>

#include "hefesto/plugin/abi/struct_reader.hpp"
#include "hefesto/plugin/bridge/args.hpp"
#include "hefesto/plugin/bridge/result.hpp"

namespace hefesto::plugin::bridge {

namespace {

class Reader {
 public:
  explicit Reader(std::string_view command) : command_(command) {}

  hefesto::diag::Outcome<hefesto::cmd::Value> read(const hf_value* raw, std::size_t depth) {
    const auto value = abi::read_struct<hf_value>(raw);
    if (!value) {
      return result_too_large(command_);
    }
    switch (value->kind) {
      case HF_VALUE_NONE:
        return hefesto::cmd::Value{};
      case HF_VALUE_INT:
      case HF_VALUE_BOOL:
        return number(value->kind == HF_VALUE_BOOL ? std::int64_t{value->i != 0 ? 1 : 0} : value->i);
      case HF_VALUE_DOUBLE:
        return budget_.take_bytes(32) ? hefesto::diag::Outcome<hefesto::cmd::Value>{hefesto::cmd::Value{value->d}}
                                      : result_too_large(command_);
      case HF_VALUE_STRING:
        return string(value->s);
      case HF_VALUE_LIST:
        return list(*value, depth);
      default:
        return result_too_large(command_);  // an unknown kind is a malformed result
    }
  }

 private:
  hefesto::diag::Outcome<hefesto::cmd::Value> number(std::int64_t v) {
    if (!budget_.take_bytes(20)) {
      return result_too_large(command_);
    }
    return hefesto::cmd::Value{v};
  }

  hefesto::diag::Outcome<hefesto::cmd::Value> string(const hf_str& s) {
    const std::size_t length = s.len;  // LP64: no cast (GCC -Wuseless-cast)
    if (s.len > kMaxResultBytes || !budget_.take_bytes(length) ||
        (s.len > 0 && s.data == nullptr)) {
      return result_too_large(command_);
    }
    const std::string_view text{s.data, length};
    if (!valid_utf8_without_nul(text)) {
      return result_too_large(command_);
    }
    return hefesto::cmd::Value{std::string{text}};
  }

  // `depth`: the lists around this one (0 for the result itself); the
  // 33rd nested list fails the call (Q-PLUGIN-36).
  hefesto::diag::Outcome<hefesto::cmd::Value> list(const hf_value& value, std::size_t depth) {
    if (depth >= kMaxResultDepth) {
      return result_too_large(command_);
    }
    if (value.count > kMaxResultElements - budget_.elements() || (value.count > 0 && value.items == nullptr)) {
      return result_too_large(command_);
    }
    hefesto::cmd::Value::List items;
    if (value.count == 0) {
      return hefesto::cmd::Value{std::move(items)};
    }
    const std::uint32_t stride = abi::peek_struct_size(value.items);
    if (stride < offsetof(hf_value, kind) + sizeof(std::int32_t)) {
      return result_too_large(command_);
    }
    const std::size_t count = value.count;  // LP64: no cast (GCC -Wuseless-cast)
    items.reserve(count);
    const auto* bytes = reinterpret_cast<const unsigned char*>(value.items);  // NOLINT
    for (std::uint64_t k = 0; k < value.count; ++k) {
      if (!budget_.take_element(0)) {
        return result_too_large(command_);
      }
      const auto* element = reinterpret_cast<const hf_value*>(bytes + k * stride);  // NOLINT
      auto item = read(element, depth + 1);
      if (!item.ok()) {
        return item.error();
      }
      items.push_back(std::move(item).value());
    }
    return hefesto::cmd::Value{std::move(items)};
  }

  std::string_view command_;
  ResultBudget budget_;
};

hf_value string_value(std::string_view text) noexcept {
  hf_value v = make_value(HF_VALUE_STRING);
  v.s = hf_str{text.data(), text.size()};
  return v;
}

}  // namespace

hf_value make_value(std::int32_t kind) noexcept {
  hf_value v{};
  v.struct_size = sizeof(hf_value);
  v.kind = kind;
  return v;
}

std::vector<hf_value> to_plugin_args(const ArgList& args) {
  std::vector<hf_value> out;
  out.reserve(args.size());
  for (const auto& arg : args) {
    if (!arg) {
      out.push_back(make_value(HF_VALUE_NONE));
      continue;
    }
    out.push_back(std::visit(
        [](const auto& v) -> hf_value {
          using T = std::decay_t<decltype(v)>;
          if constexpr (std::is_same_v<T, std::int64_t>) {
            hf_value r = make_value(HF_VALUE_INT);
            r.i = v;
            return r;
          } else if constexpr (std::is_same_v<T, double>) {
            hf_value r = make_value(HF_VALUE_DOUBLE);
            r.d = v;
            return r;
          } else if constexpr (std::is_same_v<T, bool>) {
            hf_value r = make_value(HF_VALUE_BOOL);
            r.i = v ? 1 : 0;
            return r;
          } else {
            return string_value(v);
          }
        },
        arg->data));
  }
  return out;
}

hefesto::diag::Outcome<hefesto::cmd::Value> from_plugin_value(const hf_value* value, std::string_view command) {
  if (value == nullptr) {
    return hefesto::cmd::Value{};
  }
  Reader reader{command};
  return reader.read(value, 0);
}

ValueTree::ValueTree(const hefesto::cmd::Value& value) : root_(convert(value)) {}

hf_value ValueTree::convert(const hefesto::cmd::Value& value) {
  return std::visit(
      [this](const auto& v) -> hf_value {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, std::monostate>) {
          return make_value(HF_VALUE_NONE);
        } else if constexpr (std::is_same_v<T, std::int64_t>) {
          hf_value r = make_value(HF_VALUE_INT);
          r.i = v;
          return r;
        } else if constexpr (std::is_same_v<T, double>) {
          hf_value r = make_value(HF_VALUE_DOUBLE);
          r.d = v;
          return r;
        } else if constexpr (std::is_same_v<T, std::string>) {
          return string_value(strings_.emplace_back(v));
        } else {
          auto items = std::make_unique<hf_value[]>(v.size());  // NOLINT(cppcoreguidelines-avoid-c-arrays)
          for (std::size_t k = 0; k < v.size(); ++k) {
            items[k] = convert(v[k]);
          }
          hf_value r = make_value(HF_VALUE_LIST);
          r.items = items.get();
          r.count = v.size();
          lists_.push_back(std::move(items));
          return r;
        }
      },
      value.data());
}

}  // namespace hefesto::plugin::bridge
