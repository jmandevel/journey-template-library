#pragma once

namespace jtl {

// base for types that should not be movable or copyable (make it private)
struct Pinned {
  using Self = jtl::Pinned;

  Pinned() noexcept = default;
  Pinned(const Self &that) = delete;
  Pinned(Self &&that) = delete;

protected:
  ~Pinned() noexcept = default;

public:
  bool operator=(const Self &rhs) = delete;
};

} // namespace jtl