#pragma once

#include <cstdint>
#include "Types.h"

template<class T>
struct NSArray {
    NSArray() : Data(nullptr), Count(0), Max(0) {}

    T& operator[](int i) {
        thread_local T fallback{};
        const long long index = i >= 0 ? i : static_cast<long long>(Count) + i;
        if (!Data || index < 0 || static_cast<unsigned long long>(index) >= Count) return fallback;
        return Data[index];
    }
    const T& operator[](int i) const {
        thread_local T fallback{};
        const long long index = i >= 0 ? i : static_cast<long long>(Count) + i;
        if (!Data || index < 0 || static_cast<unsigned long long>(index) >= Count) return fallback;
        return Data[index];
    }

    T* begin() { return Data; }
    const T* begin() const { return Data; }
    T* end() { return Data ? Data + Count : nullptr; }
    const T* end() const { return Data ? Data + Count : nullptr; }
    operator bool() const { return Count > 0 && Data; }

    uintptr_t Class;
    uintptr_t Count;
    uintptr_t Max;
    T* Data;
};

template<class T>
struct PNSArray {
    PNSArray() : Data(nullptr), Count(0), Max(0) {}

    T operator[](int i) {
        const long long index = i >= 0 ? i : static_cast<long long>(Count) + i;
        if (!Data || index < 0 || static_cast<unsigned long long>(index) >= Count) return T{};
        return Data[index];
    }
    const T operator[](int i) const {
        const long long index = i >= 0 ? i : static_cast<long long>(Count) + i;
        if (!Data || index < 0 || static_cast<unsigned long long>(index) >= Count) return T{};
        return Data[index];
    }

    uintptr_t* begin() { return Data; }
    const uintptr_t* begin() const { return Data; }
    uintptr_t* end() { return Data ? Data + Count : nullptr; }
    const uintptr_t* end() const { return Data ? Data + Count : nullptr; }
    operator bool() const { return Count > 0 && Data; }

    uintptr_t Class;
    uintptr_t Count;
    uintptr_t Max;
    uintptr_t* Data;
};

template<class T, size_t Count>
struct Array {
    Array() : Data(nullptr) {}

    T operator[](int i) {
        if (!Data || i < 0 || static_cast<size_t>(i) >= Count) return T{};
        return Data[i];
    }
    const T operator[](int i) const {
        if (!Data || i < 0 || static_cast<size_t>(i) >= Count) return T{};
        return Data[i];
    }

    uintptr_t* begin() { return Data; }
    const uintptr_t* begin() const { return Data; }
    uintptr_t* end() { return Data ? Data + Count : nullptr; }
    const uintptr_t* end() const { return Data ? Data + Count : nullptr; }

    uintptr_t* Data;
};
