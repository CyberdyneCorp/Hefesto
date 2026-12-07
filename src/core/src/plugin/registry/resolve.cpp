// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Dependency resolution and load order (plugin/registry/resolve.hpp).
// Owner: LOADER (m13-plugins design D3, D8).

#include "hefesto/plugin/registry/resolve.hpp"

#include <algorithm>
#include <optional>
#include <queue>
#include <set>
#include <utility>

#include "hefesto/plugin/registry/codes.hpp"

namespace hefesto::plugin::registry {

namespace {

constexpr std::string_view kUser = "the enabled set";

struct Constraint {
  const manifest::Range* range = nullptr;
  std::string text;
  std::string requirer;
};

struct State {
  std::map<std::string, const Candidate*, std::less<>> assigned;
  std::map<std::string, std::vector<Constraint>, std::less<>> constraints;
};

enum class Verdict { solved, failed, aborted };

std::string describe(std::string_view id, const std::vector<Constraint>& constraints, bool installed) {
  std::string text = "cannot resolve the plugin set: " + std::string{id};
  if (!installed) {
    text += " is not installed; required";
  } else {
    text += " has no installed version satisfying every requirement;";
  }
  for (std::size_t i = 0; i < constraints.size(); ++i) {
    text += (i == 0 ? " as " : "; as ") + constraints[i].text + " by " + constraints[i].requirer;
  }
  return text;
}

class Solver {
 public:
  Solver(std::span<const Candidate> candidates, const ResolveLimits& limits) : limits_(limits) {
    for (const auto& c : candidates) {
      by_id_[c.id].push_back(&c);
    }
    for (auto& [id, list] : by_id_) {
      std::sort(list.begin(), list.end(), [](const Candidate* a, const Candidate* b) { return a->version > b->version; });
    }
  }

  Verdict solve(State& state) {
    const auto next = next_id(state);
    if (!next) {
      solution_ = state;
      return Verdict::solved;
    }
    const auto& constraints = state.constraints.at(*next);
    const auto found = by_id_.find(*next);
    if (found == by_id_.end()) {
      note_conflict(*next, constraints, false);
      return Verdict::failed;
    }
    for (const Candidate* candidate : found->second) {
      if (++steps_ > limits_.max_steps) {
        return Verdict::aborted;
      }
      if (const auto verdict = try_candidate(state, *candidate); verdict != Verdict::failed) {
        return verdict;
      }
    }
    note_conflict(*next, constraints, true);
    return Verdict::failed;
  }

  [[nodiscard]] std::size_t steps() const noexcept { return steps_; }
  [[nodiscard]] const State& solution() const noexcept { return solution_; }
  [[nodiscard]] const std::string& conflict() const noexcept { return conflict_; }

 private:
  // The smallest constrained id with no version yet.
  static std::optional<std::string> next_id(const State& state) {
    for (const auto& [id, list] : state.constraints) {
      if (!state.assigned.contains(id)) {
        return id;
      }
    }
    return std::nullopt;
  }

  static bool satisfies(const Candidate& c, const std::vector<Constraint>& constraints) {
    return std::all_of(constraints.begin(), constraints.end(),
                       [&c](const Constraint& k) { return k.range->contains(c.version); });
  }

  Verdict try_candidate(const State& state, const Candidate& candidate) {
    if (!satisfies(candidate, state.constraints.at(candidate.id))) {
      return Verdict::failed;
    }
    State next = state;
    next.assigned.emplace(candidate.id, &candidate);
    const std::string requirer = candidate.id + "@" + candidate.version.to_string();
    for (const auto& dep : candidate.dependencies) {
      next.constraints[dep.id].push_back({&dep.range, dep.range_text, requirer});
      const auto chosen = next.assigned.find(dep.id);
      if (chosen != next.assigned.end() && !dep.range.contains(chosen->second->version)) {
        note_conflict(dep.id, next.constraints[dep.id], true);
        return Verdict::failed;
      }
    }
    return solve(next);
  }

  void note_conflict(std::string_view id, const std::vector<Constraint>& constraints, bool installed) {
    if (conflict_.empty()) {
      conflict_ = describe(id, constraints, installed);
    }
  }

  const ResolveLimits& limits_;
  std::map<std::string, std::vector<const Candidate*>, std::less<>> by_id_;
  std::size_t steps_ = 0;
  State solution_;
  std::string conflict_;
};

using Graph = std::map<std::string, std::vector<std::string>, std::less<>>;

Graph chosen_graph(const State& state) {
  Graph graph;
  for (const auto& [id, candidate] : state.assigned) {
    auto& edges = graph[id];
    for (const auto& dep : candidate->dependencies) {
      edges.push_back(dep.id);
    }
    std::sort(edges.begin(), edges.end());
  }
  return graph;
}

// A cycle as `a -> b -> ... -> a`, rotated to start at its smallest id;
// nullopt when the graph is acyclic.
class CycleFinder {
 public:
  explicit CycleFinder(const Graph& graph) : graph_(graph) {}

  std::optional<std::string> find() {
    for (const auto& [id, edges] : graph_) {
      if (color_[id] == 0 && dfs(id)) {
        return render();
      }
    }
    return std::nullopt;
  }

 private:
  bool dfs(const std::string& id) {
    color_[id] = 1;
    path_.push_back(id);
    for (const auto& next : graph_.at(id)) {
      if (color_[next] == 1) {
        cycle_.assign(std::find(path_.begin(), path_.end(), next), path_.end());
        return true;
      }
      if (color_[next] == 0 && dfs(next)) {
        return true;
      }
    }
    path_.pop_back();
    color_[id] = 2;
    return false;
  }

  std::string render() {
    std::rotate(cycle_.begin(), std::min_element(cycle_.begin(), cycle_.end()), cycle_.end());
    std::string text;
    for (const auto& id : cycle_) {
      text += id + " -> ";
    }
    return text + cycle_.front();
  }

  const Graph& graph_;
  std::map<std::string, int, std::less<>> color_;
  std::vector<std::string> path_;
  std::vector<std::string> cycle_;
};

// Kahn's algorithm with the ready set ordered by id (rule 5).
std::vector<std::string> load_order(const Graph& graph) {
  std::map<std::string, std::size_t, std::less<>> pending;  // unmet dependencies
  std::map<std::string, std::vector<std::string>, std::less<>> dependents;
  for (const auto& [id, deps] : graph) {
    pending[id] = deps.size();
    for (const auto& dep : deps) {
      dependents[dep].push_back(id);
    }
  }
  std::priority_queue<std::string, std::vector<std::string>, std::greater<>> ready;
  for (const auto& [id, count] : pending) {
    if (count == 0) {
      ready.push(id);
    }
  }
  std::vector<std::string> order;
  while (!ready.empty()) {
    order.push_back(ready.top());
    ready.pop();
    for (const auto& dependent : dependents[order.back()]) {
      if (--pending[dependent] == 0) {
        ready.push(dependent);
      }
    }
  }
  return order;
}

}  // namespace

hefesto::diag::Outcome<Plan> resolve(std::span<const Candidate> candidates, std::span<const Request> requests,
                            const ResolveLimits& limits) {
  State root;
  for (const auto& r : requests) {
    root.constraints[r.id].push_back({&r.range, r.range_text, std::string{kUser}});
  }
  Solver solver(candidates, limits);
  const Verdict verdict = solver.solve(root);
  if (verdict == Verdict::aborted) {
    return hefesto::diag::make(codes::kDepSearchCap, "dependency resolution stopped after " + std::to_string(limits.max_steps) +
                                                " steps; the plugin set was not changed");
  }
  if (verdict == Verdict::failed) {
    return hefesto::diag::make(codes::kDepConflict, solver.conflict() + "; the plugin set was not changed");
  }
  const Graph graph = chosen_graph(solver.solution());
  if (const auto cycle = CycleFinder(graph).find()) {
    return hefesto::diag::make(codes::kDepCycle, "dependency cycle: " + *cycle);
  }
  Plan plan;
  for (const auto& [id, candidate] : solver.solution().assigned) {
    plan.chosen.emplace(id, candidate->version);
  }
  plan.order = load_order(graph);
  plan.steps = solver.steps();
  return plan;
}

}  // namespace hefesto::plugin::registry
