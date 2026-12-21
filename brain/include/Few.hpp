#pragma once

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <string>

/// @file Few.hpp
/// @brief A vector, a pair and a short text that hold all they have inside them: what a sequencer
///        is made of, so that all of it can be copied into a cell's memory and back as bytes.

/// @brief Up to @p N of @p T, with std::vector's calls; what does not fit is left out.
template <class T, int N> struct Few {
    T item[static_cast<std::size_t>(N)]{};
    int count = 0;

    Few() = default;
    Few(std::initializer_list<T> list) { for (const T& t : list) push_back(t); }
    bool push_back(const T& t)
    {
        if (count >= N) return false;
        item[count++] = t;
        return true;
    }
    std::size_t size() const { return static_cast<std::size_t>(count); }
    bool empty() const { return count == 0; }
    void clear() { count = 0; }
    T* begin() { return item; }
    T* end() { return item + count; }
    const T* begin() const { return item; }
    const T* end() const { return item + count; }
    T& operator[](std::size_t i) { return item[i]; }
    const T& operator[](std::size_t i) const { return item[i]; }
    T& back() { return item[count - 1]; }
    void resize(std::size_t n)
    {
        const int to = std::min(static_cast<int>(n), N);
        for (int k = count; k < to; ++k) item[k] = T{};
        count = to;
    }
    /// @brief @p n times @p t before @p at.
    void insert(T* at, std::size_t n, const T& t)
    {
        const int from = static_cast<int>(at - item), room = std::min(static_cast<int>(n), N - count);
        for (int k = count - 1; k >= from; --k) item[k + room] = item[k];
        for (int k = 0; k < room; ++k) item[from + k] = t;
        count += room;
    }
    void erase(T* from, T* to) { count = static_cast<int>(std::copy(to, end(), from) - item); }
    void erase(T* at) { erase(at, at + 1); }
};

/// @brief std::pair, copyable as bytes.
template <class A, class B> struct Two {
    A first{};
    B second{};
    bool operator==(const Two& o) const { return first == o.first && second == o.second; }
};

/// @brief A word of up to 15 characters.
struct Word {
    char text[16] = {};
    Word& operator=(const char* s)
    {
        std::size_t k = 0;
        for (; s[k] && k + 1 < sizeof text; ++k) text[k] = s[k];
        text[k] = 0;
        return *this;
    }
    bool empty() const { return text[0] == 0; }
    void clear() { text[0] = 0; }
    operator std::string() const { return text; }
};
