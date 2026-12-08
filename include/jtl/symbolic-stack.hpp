#pragma once

#include <jtl/arena.hpp>

#include <cstddef>
#include <memory>
#include <new>
#include <utility>

namespace jtl {

// bump ptr allocator that can be rewinded (requires manual destruction of allocated elements)
struct SymbolicStack;

struct Checkpoint final {
  const jtl::SymbolicStack *_stack_ptr{nullptr};
  std::size_t _position{0};

  [[nodiscard]] inline bool getIsEmpty() const noexcept {
    return this->_stack_ptr == nullptr;
  }
};

struct SymbolicStack final {
  using Self = jtl::SymbolicStack;

  const std::size_t _capacity;
  jtl::Arena _arena;
  std::size_t _position{0};

  explicit SymbolicStack(std::size_t capacity = 2ULL * 1024 * 1024 *
                                                1024) noexcept
      : _capacity(capacity), _arena(capacity, alignof(std::max_align_t)) {}

  template <typename ItemParam, typename... ArgNParam>
  ItemParam &emplace(ArgNParam &&...arg_n) {
    std::byte *data_ptr = this->_arena.getData();
    if (!data_ptr)
      throw std::bad_alloc{};
    void *item_ptr = data_ptr + this->_position;
    std::size_t space = this->_capacity - this->_position;
    if (!std::align(alignof(ItemParam), sizeof(ItemParam), item_ptr, space))
      throw std::bad_alloc{};
    const std::size_t previous_position = this->_position;
    const std::size_t end_position =
        this->_capacity - space + sizeof(ItemParam);
    this->_position = end_position;
    try {
      return *std::construct_at(static_cast<ItemParam *>(item_ptr),
                                std::forward<ArgNParam>(arg_n)...);
    } catch (...) {
      if (this->_position == end_position)
        this->_position = previous_position;
      throw;
    }
  }

  [[nodiscard]] Checkpoint getCheckpoint() const noexcept {
    return {this, this->_position};
  }

  void rewind(Checkpoint checkpoint) noexcept {
    if (checkpoint._stack_ptr == this &&
        checkpoint._position <= this->_position)
      this->_position = checkpoint._position;
  }
};

} // namespace jtl
