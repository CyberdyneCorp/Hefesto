// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `iroute contacts` and `iroute layers` (capability router-maze-iroute
// "Layer and contact parameter tables"; design D12). The four argument
// forms of Magic's irContactsCmd and irLayersCmd, their table formats and
// messages, the values consumed in table order and wrapping around
// (Magic's NEXTVALUE, Q-LEGACY-46 (1), replicate), the contact wording for
// a type that is not a route layer and the "route layer or contact" text
// (Q-LEGACY-46 (3), replicate), and `-list` honoured by the all-types form
// only (Q-LEGACY-46 (7), replicate): nested lists {name value ...}, booleans
// as 1/0, values consumed but not applied, as Magic's Tcl build.
//
// Ported from Magic VLSI 8.3.694 irouter/irCommand.c (irContactsCmd,
// irLayersCmd, irLSet*, irCSet*), Copyright (C) 1987, 1990 Michael H.
// Arnold, Walter S. Scott and the Regents of the University of California
// (see THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#include <array>
#include <span>
#include <string>
#include <vector>

#include "hefesto/cmd/value.hpp"
#include "route/iroute/internal.hpp"

namespace hefesto::route::iroute_detail {

namespace {

/// One column of a parameter table: a boolean or an integer field of `T`.
template <class T>
struct Param {
  std::string_view name;
  bool* (*flag)(T&) = nullptr;
  int* (*number)(T&) = nullptr;
};

constexpr std::array<Param<RouteLayer>, 8> kLayerParams = {{
    {"active", [](RouteLayer& l) { return &l.route.active; }, nullptr},
    {"width", nullptr, [](RouteLayer& l) { return &l.route.width; }},
    {"length", nullptr, [](RouteLayer& l) { return &l.route.length; }},
    {"hCost", nullptr, [](RouteLayer& l) { return &l.h_cost; }},
    {"vCost", nullptr, [](RouteLayer& l) { return &l.v_cost; }},
    {"jogCost", nullptr, [](RouteLayer& l) { return &l.jog_cost; }},
    {"hintCost", nullptr, [](RouteLayer& l) { return &l.hint_cost; }},
    {"overCost", nullptr, [](RouteLayer& l) { return &l.over_cost; }},
}};

constexpr std::array<Param<RouteContact>, 4> kContactParams = {{
    {"active", [](RouteContact& c) { return &c.route.active; }, nullptr},
    {"width", nullptr, [](RouteContact& c) { return &c.route.width; }},
    {"length", nullptr, [](RouteContact& c) { return &c.route.length; }},
    {"cost", nullptr, [](RouteContact& c) { return &c.cost; }},
}};

constexpr std::array<std::string_view, 8> kLayerNames = {"active",  "width",   "length",   "hCost",
                                                         "vCost",   "jogCost", "hintCost", "overCost"};
constexpr std::array<std::string_view, 4> kContactNames = {"active", "width", "length", "cost"};

/// The texts that differ between the two commands.
struct Texts {
  std::string_view heading;        // "layer" / "contact"
  std::string_view bad_item;       // the `T` and `T *` forms
  std::string_view bad_item_parm;  // the `T P` form
  std::string_view valid_column;   // "Valid ... parameters are:  " of `* P`
  std::string_view valid_item;     // of `T P`
};

constexpr Texts kLayerTexts = {"layer", "Unrecognized route layer or contact: ", "Unrecognized layer: ",
                               "Valid layer parameters are:  ", "Valid route layer parameters are:  "};
constexpr Texts kContactTexts = {"contact", "Unrecognized route-contact: ", "Unrecognized route-contact: ",
                                 "Valid contact parameters are:  ", "Valid contact parameters are:  "};

/// Magic's NEXTVALUE over argv[4..argc-1], wrapping around.
class Values {
 public:
  Values(const Request& q, int argc) : q_(q), argc_(argc), index_(argc - 1) {}

  std::optional<std::string_view> next() {
    if (argc_ <= 4) {
      return std::nullopt;
    }
    index_ = index_ >= argc_ - 1 ? 4 : index_ + 1;
    return q_.argv(index_);
  }
  [[nodiscard]] bool uneven() const noexcept { return index_ != argc_ - 1; }

 private:
  const Request& q_;
  int argc_;
  int index_;
};

std::string repeat(std::size_t n, char c) {
  return std::string(n, c);
}

std::string pad12(std::string_view text) {
  std::string out = first20(text).substr(0, 12);
  out.resize(12, ' ');
  return out + " ";
}

std::string pad8(std::string_view text) {
  std::string out{text.substr(0, 8)};
  out.insert(0, 8 - out.size(), ' ');
  return out + " ";
}

template <class T>
class Table {
 public:
  Table(Request& q, std::vector<T>& items, std::span<const Param<T>> params, std::span<const std::string_view> names,
        const Texts& texts)
      : q_(q), items_(items), params_(params), names_(names), texts_(texts) {}

  cmd::CommandResult run() {
    int argc = q_.argc();
    bool list = false;
    if (q_.argv(argc - 1).starts_with("-list")) {
      list = true;
      --argc;
    }
    Values values(q_, argc);
    cmd::Value result;
    if (!dispatch(argc, list, values, result)) {
      return cmd::CommandResult::success();  // an error was reported; no count warning
    }
    if (values.uneven()) {
      q_.out.warn(kValueCount, "Warning:  Number of parameter values didn't match number of parameters.");
    }
    return cmd::CommandResult::success(std::move(result));
  }

 private:
  [[nodiscard]] bool star(int i) const { return q_.argv(i) == "*"; }

  bool dispatch(int argc, bool list, Values& values, cmd::Value& result) {
    if (argc == 2 || (argc == 3 && star(2)) || (argc >= 4 && star(2) && star(3))) {
      if (list) {
        result = all_as_list(values);
      } else {
        all_rows(values);
      }
      return true;
    }
    if (argc == 3 || (argc >= 4 && star(3))) {
      return one_row(values);
    }
    if (star(2)) {
      return one_column(values);
    }
    return one_value(values);
  }

  T* find_item(tech::TileType type) {
    for (T& item : items_) {
      if (item.route.type == type) {
        return &item;
      }
    }
    return nullptr;
  }

  std::string cell(T& item, const Param<T>& p, std::optional<std::string_view> value) {
    return p.flag != nullptr ? noisy_bool(q_.out, *p.flag(item), value) : noisy_int(q_.out, *p.number(item), value);
  }

  void heading(std::span<const Param<T>> columns) {
    std::string first = pad12(texts_.heading);
    std::string second = pad12(repeat(texts_.heading.size(), '-'));
    for (const Param<T>& p : columns) {
      first += pad8(p.name);
      second += pad8(repeat(p.name.size(), '-'));
    }
    q_.out.print(first + "\n" + second + "\n");
  }

  void row(T& item, std::span<const Param<T>> columns, Values& values) {
    q_.out.print(pad12(long_name(q_.tech, item.route.type)));
    for (const Param<T>& p : columns) {
      q_.out.print(cell(item, p, values.next()));
    }
    q_.out.print("\n");
  }

  void all_rows(Values& values) {
    heading(params_);
    for (T& item : items_) {
      row(item, params_, values);
    }
  }

  cmd::Value all_as_list(Values& values) {
    cmd::Value::List all;
    for (T& item : items_) {
      cmd::Value::List entry{cmd::Value{long_name(q_.tech, item.route.type)}};
      for (const Param<T>& p : params_) {
        (void)values.next();  // consumed, not applied (Magic's (FILE *)1 mode)
        entry.emplace_back(p.flag != nullptr ? std::int64_t{*p.flag(item) ? 1 : 0}
                                             : static_cast<std::int64_t>(*p.number(item)));
      }
      all.emplace_back(std::move(entry));
    }
    return cmd::Value{std::move(all)};
  }

  T* named_item(std::string_view bad_text) {
    const int type = name_type(q_.tech, q_.argv(2));
    if (type < 0) {
      q_.out.error(kUnknownName, "Unrecognized layer (type): \"" + first20(q_.argv(2)) + "\"");
      return nullptr;
    }
    T* item = find_item(static_cast<tech::TileType>(type));
    if (item == nullptr) {
      q_.out.error(kUnknownName, std::string{bad_text} + "\"" + first20(q_.argv(2)) + "\"");
    }
    return item;
  }

  bool one_row(Values& values) {
    T* item = named_item(texts_.bad_item);
    if (item == nullptr) {
      return false;
    }
    heading(params_);
    row(*item, params_, values);
    return true;
  }

  std::optional<std::size_t> parameter(std::string_view valid) {
    const int which = lookup(q_.argv(3), names_);
    if (which >= 0) {
      return static_cast<std::size_t>(which);
    }
    if (which == -1) {
      q_.out.error(kUnknownName, "Ambiguous parameter: \"" + std::string{q_.argv(3)} + "\"");
      return std::nullopt;
    }
    std::string list{valid};
    for (const std::string_view name : names_) {
      list += " ";
      list += name;
    }
    q_.out.error(kUnknownName, "Unrecognized parameter: " + std::string{q_.argv(3)});
    q_.out.error(kUnknownName, std::move(list));
    return std::nullopt;
  }

  bool one_column(Values& values) {
    const std::optional<std::size_t> which = parameter(texts_.valid_column);
    if (!which) {
      return false;
    }
    const std::span<const Param<T>> column = params_.subspan(*which, 1);
    heading(column);
    for (T& item : items_) {
      row(item, column, values);
    }
    return true;
  }

  bool one_value(Values& values) {
    T* item = named_item(texts_.bad_item_parm);
    if (item == nullptr) {
      return false;
    }
    const std::optional<std::size_t> which = parameter(texts_.valid_item);
    if (!which) {
      return false;
    }
    q_.out.print(cell(*item, params_[*which], values.next()) + "\n");
    return true;
  }

  Request& q_;
  std::vector<T>& items_;
  std::span<const Param<T>> params_;
  std::span<const std::string_view> names_;
  const Texts& texts_;
};

}  // namespace

cmd::CommandResult contacts_cmd(Request& q) {
  return Table<RouteContact>(q, q.style.contacts, kContactParams, kContactNames, kContactTexts).run();
}

cmd::CommandResult layers_cmd(Request& q) {
  return Table<RouteLayer>(q, q.style.layers, kLayerParams, kLayerNames, kLayerTexts).run();
}

/// The text saveParameters writes for one contact or layer (the values
/// after ":iroute contact|layer <name> * ").
std::string contact_values(RouteContact& contact, Console& out) {
  std::string text;
  for (const Param<RouteContact>& p : kContactParams) {
    text += p.flag != nullptr ? noisy_bool(out, *p.flag(contact), std::nullopt)
                              : noisy_int(out, *p.number(contact), std::nullopt);
  }
  return text;
}

std::string layer_values(RouteLayer& layer, Console& out) {
  std::string text;
  for (const Param<RouteLayer>& p : kLayerParams) {
    text += p.flag != nullptr ? noisy_bool(out, *p.flag(layer), std::nullopt)
                              : noisy_int(out, *p.number(layer), std::nullopt);
  }
  return text;
}

}  // namespace hefesto::route::iroute_detail
