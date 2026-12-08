// .D82 Ghostline – minimális protobuf olvasó/író (csak amit a Meshtastic kliens API-hoz kell)
// © 2026 Dudik László · .D82lab
#pragma once
#include <stdint.h>
#include <string.h>
#include <string>

struct PbReader {
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;

    PbReader(const uint8_t* d, size_t n) : p(d), end(d + n) {}

    bool next(uint32_t& field, uint8_t& wt) {
        if (!ok || p >= end) return false;
        uint64_t key;
        if (!varint(key)) return false;
        field = (uint32_t)(key >> 3);
        wt    = (uint8_t)(key & 7);
        return field != 0;
    }
    bool varint(uint64_t& v) {
        v = 0;
        int s = 0;
        while (p < end && s < 64) {
            uint8_t b = *p++;
            v |= (uint64_t)(b & 0x7f) << s;
            if (!(b & 0x80)) return true;
            s += 7;
        }
        ok = false;
        return false;
    }
    uint32_t u32() { uint64_t v = 0; varint(v); return (uint32_t)v; }
    bool fixed32(uint32_t& v) {
        if (end - p < 4) { ok = false; return false; }
        v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        p += 4;
        return true;
    }
    uint32_t f32() { uint32_t v = 0; fixed32(v); return v; }
    float flt() { uint32_t v = f32(); float f; memcpy(&f, &v, 4); return f; }
    bool bytes(const uint8_t*& d, size_t& n) {
        uint64_t l;
        if (!varint(l)) return false;
        if ((uint64_t)(end - p) < l) { ok = false; return false; }
        d = p; n = (size_t)l; p += l;
        return true;
    }
    PbReader sub() {
        const uint8_t* d = nullptr; size_t n = 0;
        if (!bytes(d, n)) return PbReader(nullptr, 0);
        return PbReader(d, n);
    }
    std::string str() {
        const uint8_t* d = nullptr; size_t n = 0;
        if (!bytes(d, n)) return std::string();
        return std::string((const char*)d, n);
    }
    bool skip(uint8_t wt) {
        switch (wt) {
            case 0: { uint64_t v; return varint(v); }
            case 1: if (end - p < 8) { ok = false; return false; } p += 8; return true;
            case 2: { const uint8_t* d; size_t n; return bytes(d, n); }
            case 5: if (end - p < 4) { ok = false; return false; } p += 4; return true;
            default: ok = false; return false;
        }
    }
};

struct PbWriter {
    std::string b;
    void varint(uint64_t v) {
        while (v >= 0x80) { b += (char)((v & 0x7f) | 0x80); v >>= 7; }
        b += (char)v;
    }
    void key(uint32_t f, uint8_t wt) { varint(((uint64_t)f << 3) | wt); }
    void u32(uint32_t f, uint64_t v) { key(f, 0); varint(v); }
    void boolean(uint32_t f, bool v) { u32(f, v ? 1 : 0); }
    void fixed32(uint32_t f, uint32_t v) {
        key(f, 5);
        for (int i = 0; i < 4; i++) b += (char)((v >> (8 * i)) & 0xff);
    }
    void bytes(uint32_t f, const void* d, size_t n) {
        key(f, 2); varint(n);
        b.append((const char*)d, n);
    }
    void msg(uint32_t f, const PbWriter& m) { bytes(f, m.b.data(), m.b.size()); }
};
