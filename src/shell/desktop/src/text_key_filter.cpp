// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "hefesto/shell/text_key_filter.hpp"

namespace hefesto::shell {

void TextKeyFilter::key_down(int key, bool repeat) noexcept {
  if (!repeat) {
    held_key_ = key;  // a new press ends a consumed one
    consumed_ = false;
    return;
  }
  if (key != held_key_) consumed_ = false;  // an older key's repeat is not the consumed press
}

void TextKeyFilter::key_up(int key) noexcept {
  if (key != held_key_) return;
  held_key_ = 0;
  consumed_ = false;
}

}  // namespace hefesto::shell
