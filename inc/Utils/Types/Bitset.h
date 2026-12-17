//
// Created by Monika on 17.12.2026.
//

#ifndef SR_ENGINE_UTILS_TYPES_BITSET_H
#define SR_ENGINE_UTILS_TYPES_BITSET_H

#include <Utils/stdInclude.h>
#include <Utils/Common/AssertFwd.h>

namespace SR_UTILS_NS {
    template<uint32_t BitsCount> class Bitset {
        static_assert(BitsCount > 0);

        using Word = uint64_t;

        static constexpr uint32_t WORD_BITS = 64;
        static constexpr uint32_t WORDS_COUNT = (BitsCount + WORD_BITS - 1) / WORD_BITS;
        static constexpr Word LAST_WORD_MASK = BitsCount % WORD_BITS == 0 ? ~Word(0) : (Word(1) << (BitsCount % WORD_BITS)) - 1;

    public:
        void SetAll() noexcept {
            for (uint32_t i = 0; i + 1 < WORDS_COUNT; ++i) {
                m_words[i] = ~Word(0);
            }
            m_words[WORDS_COUNT - 1] = LAST_WORD_MASK;
        }

        void ResetAll() noexcept {
            for (uint32_t i = 0; i < WORDS_COUNT; ++i) {
                m_words[i] = 0;
            }
        }

        void Set(uint32_t index, bool value = true) noexcept {
            SRAssert2(index < BitsCount, "Index {} is out of bounds! Size is {}!", index, BitsCount);
            const Word mask = Word(1) << (index % WORD_BITS);
            if (value) {
                m_words[index / WORD_BITS] |= mask;
            }
            else {
                m_words[index / WORD_BITS] &= ~mask;
            }
        }

        void Reset(uint32_t index) noexcept {
            Set(index, false);
        }

        SR_NODISCARD bool Test(uint32_t index) const noexcept {
            SRAssert2(index < BitsCount, "Index {} is out of bounds! Size is {}!", index, BitsCount);
            return (m_words[index / WORD_BITS] >> (index % WORD_BITS)) & 1;
        }

        SR_NODISCARD bool Any() const noexcept {
            for (uint32_t i = 0; i < WORDS_COUNT; ++i) {
                if (m_words[i] != 0) {
                    return true;
                }
            }
            return false;
        }

        SR_NODISCARD static constexpr uint32_t Size() noexcept { return BitsCount; }

        SR_NODISCARD bool operator==(const Bitset& other) const noexcept = default;

    private:
        Word m_words[WORDS_COUNT] = { };

    };
}

#endif //SR_ENGINE_UTILS_TYPES_BITSET_H
