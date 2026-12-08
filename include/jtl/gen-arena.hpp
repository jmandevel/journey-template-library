#pragma once

#include <jtl/arena.hpp>
#include <jtl/manual-lifetime.hpp>

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>
#include <variant>

namespace jtl {

// arena of generational references that solves the ABA problem
// https://vale.dev/vision/safety-generational-references

template <typename GenerationParam, typename AlternativeAParam,
          typename... AlternativeNParam>
struct GenSlot;
template <typename GenerationParam, typename AlternativeAParam,
          typename... AlternativeNParam>
struct GenHandle;
template <typename GenerationParam, typename AlternativeAParam,
          typename... AlternativeNParam>
struct GenArena;

template <typename GenerationParam = std::uint64_t>
constexpr GenerationParam no_generation = 0;

template <typename GenerationParam, typename AlternativeAParam,
          typename... AlternativeNParam>
struct GenSlot final {
  using AlternativeA = AlternativeAParam;
  using Generation = GenerationParam;
  using Self = jtl::GenSlot<Generation, AlternativeA, AlternativeNParam...>;

  using Item =
      std::conditional_t<sizeof...(AlternativeNParam) == 0, AlternativeA,
                         std::variant<AlternativeA, AlternativeNParam...>>;
  jtl::ManualLifetime<Item, Self *> _item;
  Generation _generation{jtl::no_generation<Generation>};

  GenSlot() noexcept = default;

  [[nodiscard]] inline bool getIsEmpty() const noexcept {
    return this->_generation == jtl::no_generation<Generation>;
  }

  template <typename AlternativeParam = AlternativeA>
  AlternativeParam *getItemPtr() noexcept {
    if (this->getIsEmpty())
      return nullptr;
    if constexpr (sizeof...(AlternativeNParam) == 0) {
      static_assert(std::is_same_v<AlternativeParam, AlternativeA>);
      return std::addressof(this->_item.template get<AlternativeA>());
    } else {
      return std::get_if<AlternativeParam>(
          std::addressof(this->_item.template get<Item>()));
    }
  }

  template <typename AlternativeParam = AlternativeA>
  AlternativeParam &getItem() noexcept {
    AlternativeParam *item_ptr = this->template getItemPtr<AlternativeParam>();
    assert(item_ptr);
    return *item_ptr;
  }

  template <typename AlternativeParam = AlternativeA>
  const AlternativeParam &getItem() const noexcept {
    return const_cast<Self *>(this)->template getItem<AlternativeParam>();
  }

  template <typename AlternativeParam = AlternativeA, typename... ArgNParam>
  void constructItem(ArgNParam &&...arg_n) {
    if constexpr (sizeof...(AlternativeNParam) == 0) {
      static_assert(std::is_same_v<AlternativeParam, AlternativeA>);
      this->_item.template construct<AlternativeA>(
          std::forward<ArgNParam>(arg_n)...);
    } else {
      this->_item.template construct<Item>(std::in_place_type<AlternativeParam>,
                                           std::forward<ArgNParam>(arg_n)...);
    }
  }

  template <typename AlternativeParam = AlternativeA, typename... ArgNParam>
  void replaceItem(ArgNParam &&...arg_n) {
    assert(!this->getIsEmpty());
    if constexpr (sizeof...(AlternativeNParam) == 0) {
      this->_item.template destroy<AlternativeA>();
      const Generation generation =
          std::exchange(this->_generation, jtl::no_generation<Generation>);
      this->template constructItem<AlternativeParam>(
          std::forward<ArgNParam>(arg_n)...);
      this->_generation = generation;
    } else {
      this->_item.template get<Item>().template emplace<AlternativeParam>(
          std::forward<ArgNParam>(arg_n)...);
    }
  }
};

template <typename GenerationParam, typename AlternativeAParam,
          typename... AlternativeNParam>
struct GenHandle final {
  using AlternativeA = AlternativeAParam;
  using Generation = GenerationParam;
  using Self = jtl::GenHandle<Generation, AlternativeA, AlternativeNParam...>;
  using Slot = jtl::GenSlot<Generation, AlternativeA, AlternativeNParam...>;

  Slot *_slot_ptr{nullptr};
  Generation _generation{jtl::no_generation<Generation>};

  [[nodiscard]] constexpr inline bool getIsEmpty() const noexcept {
    if (this->_slot_ptr == nullptr) {
      return true;
    }
    Slot &slot = *this->_slot_ptr;
    if (slot.getIsEmpty() || slot._generation != this->_generation) {
      return true;
    }
    return false;
  }

  template <typename AlternativeParam = AlternativeA>
  [[nodiscard]] constexpr inline AlternativeParam &get() noexcept {
    assert(!this->getIsEmpty());
    return this->_slot_ptr->template getItem<AlternativeParam>();
  }

  template <typename AlternativeParam = AlternativeA>
  [[nodiscard]] constexpr inline const AlternativeParam &get() const noexcept {
    assert(!this->getIsEmpty());
    return this->_slot_ptr->template getItem<AlternativeParam>();
  }

  template <typename AlternativeParam = AlternativeA>
  [[nodiscard]] constexpr inline AlternativeParam *getPtr() noexcept {
    if (this->getIsEmpty()) {
      return nullptr;
    }
    return this->_slot_ptr->template getItemPtr<AlternativeParam>();
  }

  template <typename AlternativeParam = AlternativeA>
  [[nodiscard]] constexpr inline const AlternativeParam *
  getPtr() const noexcept {
    if (this->getIsEmpty()) {
      return nullptr;
    }
    return this->_slot_ptr->template getItemPtr<AlternativeParam>();
  }
};

template <typename GenerationParam, typename AlternativeAParam,
          typename... AlternativeNParam>
struct GenArena final {
  using AlternativeA = AlternativeAParam;
  using Generation = GenerationParam;
  using Self = jtl::GenArena<Generation, AlternativeA, AlternativeNParam...>;
  using Slot = jtl::GenSlot<Generation, AlternativeA, AlternativeNParam...>;
  using Handle = jtl::GenHandle<Generation, AlternativeA, AlternativeNParam...>;

  const std::size_t _capacity;
  jtl::Arena _arena;
  Generation _generation{jtl::no_generation<Generation>};
  Slot *_free_list_ptr{nullptr};
  std::size_t _max_index{0};

  explicit GenArena(std::size_t capacity =
                        (2ULL * 1024 * 1024 * 1024) /
                        (std::max)({sizeof(AlternativeA),
                                    sizeof(AlternativeNParam)...})) noexcept
      : _capacity(capacity),
        _arena(capacity <=
                       (std::numeric_limits<std::size_t>::max)() / sizeof(Slot)
                   ? capacity * sizeof(Slot)
                   : 0,
               alignof(Slot)) {}

  GenArena(const Self &) = delete;
  Self &operator=(const Self &) = delete;

  Slot *slotAt(std::size_t index) noexcept {
    return reinterpret_cast<Slot *>(this->_arena.getData() +
                                    index * sizeof(Slot));
  }

  ~GenArena() noexcept {
    if (!this->_arena.getData())
      return;
    for (std::size_t i = 0; i < this->_max_index; ++i) {
      Slot *slot = std::launder(this->slotAt(i));
      if (!slot->getIsEmpty())
        slot->_item.template destroy<typename Slot::Item>();
      std::destroy_at(slot);
    }
  }

  template <typename AlternativeParam = AlternativeA, typename... ArgNParam>
  inline Handle emplace(ArgNParam &&...arg_n) {
    if (!this->_arena.getData()) {
      return {};
    }
    if (this->_generation == (std::numeric_limits<Generation>::max)())
      return {};
    Slot *slot = this->_free_list_ptr;
    if (slot) {
      this->_free_list_ptr = slot->_item.template get<Slot *>();
    } else {
      if (this->_max_index == this->_capacity)
        return {};
      slot = std::construct_at(this->slotAt(this->_max_index++));
    }
    try {
      slot->template constructItem<AlternativeParam>(
          std::forward<ArgNParam>(arg_n)...);
    } catch (...) {
      slot->_item.template construct<Slot *>(this->_free_list_ptr);
      this->_free_list_ptr = slot;
      throw;
    }
    slot->_generation = ++this->_generation;
    return {slot, slot->_generation};
  }

  void remove(Handle handle) {
    const std::uintptr_t address =
        reinterpret_cast<std::uintptr_t>(handle._slot_ptr);
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(this->_arena.getData());
    if (address < base || address - base >= this->_max_index * sizeof(Slot) ||
        (address - base) % sizeof(Slot) != 0 || handle.getIsEmpty()) {
      return;
    }
    Slot &slot = *handle._slot_ptr;
    slot._generation = jtl::no_generation<Generation>;
    slot._item.template destroy<typename Slot::Item>();
    slot._item.template construct<Slot *>(this->_free_list_ptr);
    this->_free_list_ptr = std::addressof(slot);
  }
};

} // namespace jtl