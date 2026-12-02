/*
MIT License

Copyright (c) 2026 Vaclav Mach

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace badger
{

/**
 * @brief Fixed capacity text buffer for building short reports without printf.
 * @details Text that doesn't fit is cut off, the buffer never overflows.
 * @tparam kCapacity Maximum number of characters held.
 * @author Vaclav Mach
 * @date 2026-12-02
 */
template <size_t kCapacity>
class TextBuffer
{
public:
    /**
     * @brief Empties the buffer.
     */
    void Clear()
    {
        length_ = 0;
    }

    /**
     * @brief Appends a null-terminated string.
     */
    TextBuffer &Append(const char *text)
    {
        while (text != nullptr && *text != '\0')
        {
            Append(*text++);
        }
        return *this;
    }

    /**
     * @brief Appends a single character.
     */
    TextBuffer &Append(char character)
    {
        if (length_ < kCapacity)
        {
            data_[length_++] = character;
        }
        return *this;
    }

    /**
     * @brief Appends an unsigned number in decimal.
     */
    TextBuffer &Append(uint32_t value)
    {
        char digits[10];
        size_t count = 0;
        do
        {
            digits[count++] = static_cast<char>('0' + (value % 10U));
            value /= 10U;
        } while (value > 0U);

        while (count > 0)
        {
            Append(digits[--count]);
        }
        return *this;
    }

    /**
     * @brief Appends an unsigned number in decimal, right-aligned in a field of the given width.
     */
    TextBuffer &AppendPadded(uint32_t value, size_t width)
    {
        size_t digits = 1;
        for (uint32_t rest = value / 10U; rest > 0U; rest /= 10U)
        {
            ++digits;
        }
        PadBy(width > digits ? width - digits : 0);
        return Append(value);
    }

    /**
     * @brief Appends a string, left-aligned in a field of the given width.
     */
    TextBuffer &AppendPadded(const char *text, size_t width)
    {
        const size_t start = length_;
        Append(text);
        const size_t written = length_ - start;
        return PadBy(width > written ? width - written : 0);
    }

    /**
     * @brief Appends a line break (CRLF, so any terminal is happy).
     */
    TextBuffer &NewLine()
    {
        return Append("\r\n");
    }

    const char *Data() const
    {
        return data_.data();
    }

    size_t Size() const
    {
        return length_;
    }

private:
    TextBuffer &PadBy(size_t count)
    {
        while (count-- > 0)
        {
            Append(' ');
        }
        return *this;
    }

    std::array<char, kCapacity> data_{};
    size_t length_ = 0;
};

} // namespace badger
