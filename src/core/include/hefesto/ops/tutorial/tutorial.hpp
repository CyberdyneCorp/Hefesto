// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Interactive tutorials (capability hefesto-onboarding-and-help
// "Interactive tutorials", "Tutorial format"; openspec/changes/
// m13-operations design D14, Q-TAPEOUT-151). Area contract only in round
// 1: the TUTORIAL workstream implements it in round 3.
//
// Owner: TUTORIAL (skeleton by SCAFFOLD).

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::ops::tutorial {

/// Limits of a tutorial file (Q-TAPEOUT-151).
struct TutorialLimits {
  std::size_t max_bytes = 256 * 1024;
  std::size_t max_depth = 16;
  std::size_t max_steps = 200;
};

struct Step {
  std::string id;
  std::string text;
  std::string hint;
};

struct Tutorial {
  std::string id;
  std::string title;
  std::vector<Step> steps;
};

/// Why a step's check failed.
struct Difference {
  std::string expected;
  std::string actual;
  std::string hint;
};

struct StepResult {
  bool passed = false;
  std::optional<Difference> difference;
};

[[nodiscard]] diag::Outcome<Tutorial> read_tutorial(std::string_view text, const TutorialLimits& limits = {});

}  // namespace hefesto::ops::tutorial
