#pragma once
#include "continuation.h"
#include "core/skip.h"

namespace bj::skip {
bool Stable(layout::Cells game, const Frame& frame);
Cut Presentation(layout::Cells game, const Frame& f, Leg leg);
} // namespace bj::skip
