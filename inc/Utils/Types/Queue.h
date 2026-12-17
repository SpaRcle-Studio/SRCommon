//
// Created by Monika on 17.12.2026.
//

#ifndef SR_ENGINE_UTILS_TYPES_QUEUE_H
#define SR_ENGINE_UTILS_TYPES_QUEUE_H

#include <Utils/stdInclude.h>
#include <Utils/Common/AssertFwd.h>
#include <Utils/Types/Vector.h>

namespace SR_UTILS_NS {
    /// FIFO queue over a contiguous buffer. Any modification invalidates iterators and references.
    template<typename T> class Queue {
    public:
        using SizeType = typename Vector<T>::SizeType;
        using Iterator = typename Vector<T>::Iterator;
        using ConstIterator = typename Vector<T>::ConstIterator;

    public:
        Queue() = default;
        ~Queue() = default;

        Queue(const Queue& other) = default;

        Queue(Queue&& other) noexcept
            : m_data(std::move(other.m_data))
            , m_head(std::exchange(other.m_head, 0))
        { }

        Queue& operator=(const Queue& other) = default;

        Queue& operator=(Queue&& other) noexcept {
            if (this != &other) {
                m_data = std::move(other.m_data);
                m_head = std::exchange(other.m_head, 0);
            }
            return *this;
        }

    public:
        void push_back(const T& value) {
            m_data.push_back(value);
        }

        void push_back(T&& value) {
            m_data.push_back(std::move(value));
        }

        template<typename... Args> T& emplace_back(Args&&... args) {
            return m_data.emplace_back(std::forward<Args>(args)...);
        }

        void pop_front() {
            if (empty()) {
                SRHalt("Queue::pop_front() : queue is empty!");
                return;
            }

            /// The destructor of the element may modify the queue, so it must run last
            const T released(std::move(m_data[m_head]));
            ++m_head;
            Compact();
        }

        Iterator erase(ConstIterator position) {
            if (position == begin()) {
                pop_front();
                return begin();
            }
            return m_data.erase(position);
        }

        void clear() noexcept {
            m_head = 0;
            m_data.clear();
        }

        SR_NODISCARD T& front() noexcept {
            SRAssert2(!empty(), "Queue::front() : queue is empty!");
            return m_data[m_head];
        }

        SR_NODISCARD const T& front() const noexcept {
            SRAssert2(!empty(), "Queue::front() : queue is empty!");
            return m_data[m_head];
        }

        SR_NODISCARD T& operator[](SizeType index) noexcept { return m_data[m_head + index]; }
        SR_NODISCARD const T& operator[](SizeType index) const noexcept { return m_data[m_head + index]; }

        SR_NODISCARD SizeType size() const noexcept { return m_data.size() - m_head; }
        SR_NODISCARD bool empty() const noexcept { return size() == 0; }

        SR_NODISCARD Iterator begin() noexcept { return m_data.begin() + m_head; }
        SR_NODISCARD Iterator end() noexcept { return m_data.end(); }
        SR_NODISCARD ConstIterator begin() const noexcept { return m_data.begin() + m_head; }
        SR_NODISCARD ConstIterator end() const noexcept { return m_data.end(); }

    private:
        /// Moves the elements only when the released part is not smaller than the rest: pop_front is O(1) amortized
        void Compact() {
            if (m_head * 2 < m_data.size()) {
                return;
            }
            m_data.erase(m_data.begin(), m_data.begin() + m_head);
            m_head = 0;
        }

    private:
        Vector<T> m_data;
        SizeType m_head = 0;

    };
}

#endif //SR_ENGINE_UTILS_TYPES_QUEUE_H
