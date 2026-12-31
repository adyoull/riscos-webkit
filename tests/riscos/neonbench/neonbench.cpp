/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
// neonbench: times the WTF string routines that 0.0.0.204 moved to 32-bit
// NEON, against the same source built with RISCOS_NO_ARMV7_NEON_PATHS (the
// code before: plain C, or simde's emulation of AArch64 instructions).
// build.sh makes NEONBench (new) and NEONBenchOld; run both on the same
// machine. Each test repeats for at least 2 s, because RISC OS's clock
// ticks in centiseconds. Output: one line per test, ns per call.
#include "config.h"
#include <wtf/text/StringCommon.h>
#include <wtf/text/ASCIIFastPath.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <vector>

using namespace WTF;

static double now()
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static volatile size_t sink;

template<typename F> static void bench(const char* name, size_t callsPerRound, F f)
{
    f(); // warm
    // The clock is read only every `batch` rounds (clock_gettime is a SWI
    // here, far slower than a short call), with batch doubled until one
    // batch takes at least 50 ms.
    size_t rounds = 0, batch = 1;
    double start = now(), elapsed;
    do {
        double batchStart = now();
        for (size_t i = 0; i < batch; i++)
            f();
        rounds += batch;
        double t = now();
        if (t - batchStart < 0.05)
            batch *= 2;
        elapsed = t - start;
    } while (elapsed < 2.0);
    printf("%-44s %10.1f ns/call  (%zu calls)\n", name, elapsed * 1e9 / (rounds * callsPerRound), rounds * callsPerRound);
    fflush(stdout);
}

int main()
{
#if WTF_SIMD_ARMV7_NEON
    puts("neonbench: NEON paths (Strada 0.0.0.204 and later)");
#else
    puts("neonbench: without the ARMv7 NEON paths (as before 0.0.0.204)");
#endif
    const size_t big = 65536;
    std::vector<Latin1Character> l8(big + 64), l8b(big + 64);
    std::vector<char16_t> u16(big + 64), u16b(big + 64);
    for (size_t i = 0; i < l8.size(); i++) {
        l8[i] = l8b[i] = 32 + (i * 7) % 90;
        u16[i] = u16b[i] = 32 + (i * 13) % 90;
    }

    // Correctness first: equal() against a plain loop, every length 0-100,
    // misaligned starts, with and without a difference at each position.
    {
        unsigned bad = 0, checks = 0;
        std::vector<Latin1Character> x8(300), y8(300);
        std::vector<char16_t> x16(300), y16(300);
        for (unsigned i = 0; i < 300; i++) {
            x8[i] = y8[i] = 'a' + i % 26;
            x16[i] = y16[i] = (i % 3) ? char16_t('a' + i % 26) : char16_t(0x100 + i);
        }
        for (unsigned len = 0; len <= 100; len++) {
            for (unsigned oa = 0; oa < 4; oa++) {
                for (int diff = -1; diff < (int)len; diff++) {
                    unsigned ob = (oa + diff + 7) % 5; // a different misalignment
                    std::vector<Latin1Character> b8(x8.begin() + oa, x8.begin() + oa + len);
                    std::vector<char16_t> b16(x16.begin() + oa, x16.begin() + oa + len);
                    std::vector<Latin1Character> c8(len + 8); std::vector<char16_t> c16(len + 8);
                    for (unsigned i = 0; i < len; i++) { c8[ob + i] = b8[i]; c16[ob + i] = b16[i]; }
                    if (diff >= 0) { c8[ob + diff] ^= 1; c16[ob + diff] ^= 1; }
                    bool expect = diff < 0;
                    checks += 3;
                    bad += equal(x8.data() + oa, std::span<const Latin1Character> { c8.data() + ob, len }) != expect;
                    bad += equal(x16.data() + oa, std::span<const char16_t> { c16.data() + ob, len }) != expect;
                    // mixed: Latin-1 against UTF-16 holding the same Latin-1 text
                    std::vector<char16_t> w16(len + 8);
                    for (unsigned i = 0; i < len; i++) w16[ob + i] = c8[ob + i];
                    bad += equal(x8.data() + oa, std::span<const char16_t> { w16.data() + ob, len }) != expect;
                }
            }
        }
        printf("equal() check: %u of %u wrong\n", bad, checks);
        fflush(stdout);
    }

    // Short equal() compares, lengths 1..64, equal strings (the full length is read).
    for (unsigned len : { 4u, 12u, 24u, 48u, 64u }) {
        char name[64];
        snprintf(name, sizeof name, "equal 8-bit, %u chars", len);
        bench(name, 1000, [&] { size_t n = 0; for (unsigned k = 0; k < 1000; k++) { unsigned o = k & 31; n += equal(l8.data() + o, std::span<const Latin1Character> { l8b.data() + o, len }); } sink = n; });
        snprintf(name, sizeof name, "equal 16-bit, %u chars", len);
        bench(name, 1000, [&] { size_t n = 0; for (unsigned k = 0; k < 1000; k++) { unsigned o = k & 31; n += equal(u16.data() + o, std::span<const char16_t> { u16b.data() + o, len }); } sink = n; });
    }

    // find a character: in short strings (40) and long ones (64 KB, at the end).
    l8[big - 1] = 0xFE; u16[big - 1] = 0x100;
    bench("find 8-bit char, 40 chars", 1000, [&] { size_t n = 0; for (unsigned k = 0; k < 1000; k++) n += find(std::span<const Latin1Character> { l8.data() + (k & 31), 40 }, (Latin1Character)'~'); sink = n; });
    bench("find 8-bit char, 64 KB", 1, [&] { sink = find(std::span<const Latin1Character> { l8.data(), big }, (Latin1Character)0xFE); });
    bench("find 16-bit char, 40 chars", 1000, [&] { size_t n = 0; for (unsigned k = 0; k < 1000; k++) n += find(std::span<const char16_t> { u16.data() + (k & 31), 40 }, (char16_t)'~'); sink = n; });
    bench("find 16-bit char, 64 KB", 1, [&] { sink = find(std::span<const char16_t> { u16.data(), big }, (char16_t)0x100); });
    l8[big - 1] = l8b[big - 1]; u16[big - 1] = u16b[big - 1];

    // Scans used by UTF-8 conversion and string creation.
#if WTF_SIMD_ARMV7_NEON // (not there before: the callers used a plain loop)
    bench("find8NonASCII, 64 KB ASCII", 1, [&] { sink = (size_t)find8NonASCII(std::span<const Latin1Character> { l8.data(), big }); });
    bench("find16NonASCII, 64 KB ASCII", 1, [&] { sink = (size_t)find16NonASCII(std::span<const char16_t> { u16.data(), big }); });
#endif
    bench("charactersAreAllLatin1, 64 KB", 1, [&] { sink = charactersAreAllLatin1(std::span<const char16_t> { u16.data(), big }); });
    bench("charactersAreAllASCII 8-bit, 64 KB", 1, [&] { sink = charactersAreAllASCII(std::span<const Latin1Character> { l8.data(), big }); });

    // Widening copy (8-bit to 16-bit), as when a Latin-1 string meets a UTF-16 one.
    bench("copyElements 8->16, 64 KB", 1, [&] { copyElements(std::span<uint16_t> { reinterpret_cast<uint16_t*>(u16b.data()), big }, std::span<const uint8_t> { l8.data(), big }); sink = u16b[100]; });
    bench("copyElements 8->16, 24 chars", 1000, [&] { for (unsigned k = 0; k < 1000; k++) copyElements(std::span<uint16_t> { reinterpret_cast<uint16_t*>(u16b.data()) + (k & 31), 24 }, std::span<const uint8_t> { l8.data() + (k & 15), 24 }); sink = u16b[10]; });
    return 0;
}
