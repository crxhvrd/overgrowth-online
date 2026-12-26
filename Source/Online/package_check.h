// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: is a package from another machine whole? Every size, count and text in it, at every depth, is its sender's word:
// all of them are followed here once, inside the bytes that came, before anything reads the package. (binn's own check looks at the
// outermost level alone: a small package could name a part of 512 MB further in, and reading that ended the game.)
#pragma once

#include <binn.h>

#include <cstddef>
#include <cstdint>

namespace PackageCheck {

const int kDeepest = 12;  // (the game's own go three deep)

// A size or a count: one byte, or four with the highest bit set
inline bool Number(const uint8_t*& p, const uint8_t* end, size_t* out) {
    if (p >= end) {
        return false;
    }
    if ((*p & 0x80) == 0) {
        *out = *p++;
        return true;
    }
    if (end - p < 4) {
        return false;
    }
    *out = ((size_t)(p[0] & 0x7F) << 24) | ((size_t)p[1] << 16) | ((size_t)p[2] << 8) | p[3];
    p += 4;
    return true;
}

inline bool Skip(const uint8_t*& p, const uint8_t* end, size_t many) {
    if ((size_t)(end - p) < many) {
        return false;
    }
    p += many;
    return true;
}

// A list or an object and all that is in it; it fills exactly the size it names
inline bool Part(const uint8_t*& p, const uint8_t* end, int depth) {
    const uint8_t* const begin = p;
    if (depth > kDeepest || p >= end || (*p != BINN_LIST && *p != BINN_OBJECT)) {
        return false;
    }
    const bool named = *p++ == BINN_OBJECT;
    size_t size = 0, count = 0;
    if (!Number(p, end, &size) || size > (size_t)(end - begin)) {
        return false;
    }
    end = begin + size;
    if (p > end || !Number(p, end, &count)) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        size_t many = 0;
        if (named && (p >= end || !Skip(p, end, (size_t)*p + 1))) {
            return false;
        }
        if (p >= end || (*p & BINN_STORAGE_HAS_MORE) != 0) {
            return false;  // (kinds the game doesn't send)
        }
        const int kind = *p & BINN_STORAGE_MASK;
        if (kind == BINN_STORAGE_CONTAINER) {
            if (!Part(p, end, depth + 1)) {
                return false;
            }
            continue;
        }
        ++p;
        if (kind == BINN_STORAGE_STRING || kind == BINN_STORAGE_BLOB) {
            if (!Number(p, end, &many) || !Skip(p, end, many)) {
                return false;
            }
            if (kind == BINN_STORAGE_STRING && (p >= end || *p++ != 0)) {
                return false;  // (a text ends with a zero: it is read up to that)
            }
        } else {
            many = kind == BINN_STORAGE_NOBYTES ? 0 : kind == BINN_STORAGE_BYTE ? 1 : kind == BINN_STORAGE_WORD ? 2 : kind == BINN_STORAGE_DWORD ? 4 : 8;
            if (!Skip(p, end, many)) {
                return false;
            }
        }
    }
    return p == end;
}

inline bool Whole(const void* data, size_t size) {
    const uint8_t* p = (const uint8_t*)data;
    const uint8_t* const end = p + size;
    return size > 0 && *p == BINN_LIST && Part(p, end, 0) && p == end;
}

}  // namespace PackageCheck
