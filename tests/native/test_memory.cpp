#include "test.h"

#include <cstdint>
#include <cstring>

#include "zodiac/memory.h"
#include "zodiac/types.h"

REGISTER_TEST(checked_address_add_normal) {
    ptr result = 0;
    TEST_ASSERT(CheckedAddressAdd(0x1000, 0x100, &result));
    TEST_ASSERT_EQ(result, 0x1100u);
    return true;
}

REGISTER_TEST(checked_address_add_overflow) {
    ptr result = 0xdeadbeef;
    // UINTPTR_MAX - small offset must not overflow.
    TEST_ASSERT(!CheckedAddressAdd(UINTPTR_MAX, 1, &result));
    TEST_ASSERT_EQ(result, 0xdeadbeefu); // untouched on failure
    // Exactly at the limit is fine.
    TEST_ASSERT(CheckedAddressAdd(UINTPTR_MAX, 0, &result));
    TEST_ASSERT_EQ(result, UINTPTR_MAX);
    return true;
}

REGISTER_TEST(checked_address_add_null_result) {
    TEST_ASSERT(!CheckedAddressAdd(0x1000, 0x100, nullptr));
    return true;
}

REGISTER_TEST(is_aligned) {
    TEST_ASSERT(IsAligned<int>(0x1000));
    TEST_ASSERT(!IsAligned<int>(0x1003));
    TEST_ASSERT(!IsAligned<int>(0));
    TEST_ASSERT(IsAligned<double>(0x1000));
    TEST_ASSERT(!IsAligned<double>(0x1005));
    return true;
}

REGISTER_TEST(read_bounded_rejects_bad_args) {
    ptr out = 0;
    TEST_ASSERT(!ReadBounded(0, 4, &out, 8, nullptr));
    TEST_ASSERT(!ReadBounded(0x1000, 0, &out, 8, nullptr));
    TEST_ASSERT(!ReadBounded(0x1000, 16, &out, 8, nullptr));
    TEST_ASSERT(!ReadBounded(UINTPTR_MAX, 2, &out, 8, nullptr));
    return true;
}

REGISTER_TEST(read_bounded_reads_local_object) {
    // Use a stack-allocated probe value: stack memory is always mapped and
    // readable, making this test reliable across CI runners with different
    // ASLR / memory layouts.
    int probe_value = 4242;
    ptr out = 0;
    size_t length = 0;
    TEST_ASSERT(ReadBounded(reinterpret_cast<ptr>(&probe_value),
                            sizeof(probe_value), &out, sizeof(probe_value),
                            &length));
    TEST_ASSERT_EQ(out, 4242);
    TEST_ASSERT_EQ(length, sizeof(probe_value));
    return true;
}

REGISTER_TEST(is_mapped_range_stack) {
    int probe_value = 0;
    TEST_ASSERT(is_mapped_range(
        reinterpret_cast<ptr>(&probe_value), sizeof(probe_value),
        PROT_READ));
    return true;
}

REGISTER_TEST(is_mapped_range_rejects_invalid) {
    TEST_ASSERT(!is_mapped_range(0, 4, PROT_READ));
    TEST_ASSERT(!is_mapped_range(UINTPTR_MAX, 4, PROT_READ));
    TEST_ASSERT(!is_mapped_range(0x1, 4, PROT_READ | PROT_WRITE | PROT_EXEC));
    return true;
}

REGISTER_TEST(mem_read_checked_fallback) {
    int probe_value = 4242;
    int value = mem_read_checked<int>(
        reinterpret_cast<ptr>(&probe_value), -1);
    TEST_ASSERT_EQ(value, 4242);
    int bad = mem_read_checked<int>(0x1, -7);
    TEST_ASSERT_EQ(bad, -7);
    return true;
}
