#ifndef HW_MINER_S3_H
#define HW_MINER_S3_H

#include <sdkconfig.h>

#if defined(CONFIG_IDF_TARGET_ESP32S3)

#include <stdint.h>
#include <esp_attr.h>
#include <soc/hwcrypto_reg.h>

// Double SHA-256 of an 80-byte block header on the ESP32-S3 SHA engine.
//
// The next message block is written while the engine is still hashing the
// current one (ESP32-S3 TRM 18.4.2.1, note 1), and registers are accessed
// without the memory barrier the compiler adds to every volatile access.
// A barrier is only needed between starting the engine and polling it.

#define S3_SHA_OFF(reg) ((reg) - SHA_MODE_REG)
#define S3_SHA_W(off, v) __asm__ __volatile__("s32i %0, %1, %2" :: "r"((uint32_t)(v)), "r"(base), "I"(off))
#define S3_SHA_R(off, v) __asm__ __volatile__("l32i %0, %1, %2" : "=r"(v) : "r"(base), "I"(off))
#define S3_SHA_BARRIER() __asm__ __volatile__("memw" ::: "memory")
#define S3_SHA_H(i) (S3_SHA_OFF(SHA_H_BASE) + (i) * 4)
#define S3_SHA_M(i) (S3_SHA_OFF(SHA_TEXT_BASE) + (i) * 4)

// Hashes nonces from *nonce up to (not including) end. The caller owns the
// engine, already set to SHA-256. Returns true when a hash ends in 16 zero
// bits, with *nonce set to it. Returns false when the range is done.
static IRAM_ATTR __attribute__((noinline)) bool hwMineRangeS3(
    const uint32_t* midstate, const uint32_t* tail, uint32_t* nonce, uint32_t end, uint32_t* hash)
{
    const uint32_t base = SHA_MODE_REG;
    const uint32_t m0 = midstate[0], m1 = midstate[1], m2 = midstate[2], m3 = midstate[3];
    const uint32_t t0 = tail[0], t1 = tail[1], t2 = tail[2];
    const uint32_t padFirst = 0x00000080, lenFirst = 0x80020000, lenSecond = 0x00010000;
    uint32_t n = *nonce;
    uint32_t busy, a, b, c, d;

    S3_SHA_W(S3_SHA_M(0), t0);
    S3_SHA_W(S3_SHA_M(1), t1);
    S3_SHA_W(S3_SHA_M(2), t2);
    S3_SHA_W(S3_SHA_M(3), n);
    S3_SHA_W(S3_SHA_M(4), padFirst);
    for (int i = 5; i < 15; ++i)
        *(volatile uint32_t*)(SHA_TEXT_BASE + i * 4) = 0;
    S3_SHA_W(S3_SHA_M(15), lenFirst);

    while (n != end)
    {
        S3_SHA_W(S3_SHA_H(0), m0);
        S3_SHA_W(S3_SHA_H(1), m1);
        S3_SHA_W(S3_SHA_H(2), m2);
        S3_SHA_W(S3_SHA_H(3), m3);
        S3_SHA_W(S3_SHA_H(4), midstate[4]);
        S3_SHA_W(S3_SHA_H(5), midstate[5]);
        S3_SHA_W(S3_SHA_H(6), midstate[6]);
        S3_SHA_W(S3_SHA_H(7), midstate[7]);
        S3_SHA_W(S3_SHA_OFF(SHA_CONTINUE_REG), 1);

        // Padding of the second hash
        S3_SHA_W(S3_SHA_M(8), padFirst);
        S3_SHA_W(S3_SHA_M(15), lenSecond);
        S3_SHA_BARRIER();
        do { S3_SHA_R(S3_SHA_OFF(SHA_BUSY_REG), busy); } while (busy);

        S3_SHA_R(S3_SHA_H(0), a);
        S3_SHA_R(S3_SHA_H(1), b);
        S3_SHA_R(S3_SHA_H(2), c);
        S3_SHA_R(S3_SHA_H(3), d);
        S3_SHA_W(S3_SHA_M(0), a);
        S3_SHA_W(S3_SHA_M(1), b);
        S3_SHA_W(S3_SHA_M(2), c);
        S3_SHA_W(S3_SHA_M(3), d);
        S3_SHA_R(S3_SHA_H(4), a);
        S3_SHA_R(S3_SHA_H(5), b);
        S3_SHA_R(S3_SHA_H(6), c);
        S3_SHA_R(S3_SHA_H(7), d);
        S3_SHA_W(S3_SHA_M(4), a);
        S3_SHA_W(S3_SHA_M(5), b);
        S3_SHA_W(S3_SHA_M(6), c);
        S3_SHA_W(S3_SHA_M(7), d);
        S3_SHA_W(S3_SHA_OFF(SHA_START_REG), 1);

        // First block of the next nonce
        S3_SHA_W(S3_SHA_M(0), t0);
        S3_SHA_W(S3_SHA_M(1), t1);
        S3_SHA_W(S3_SHA_M(2), t2);
        S3_SHA_W(S3_SHA_M(3), n + 1);
        S3_SHA_W(S3_SHA_M(4), padFirst);
        S3_SHA_W(S3_SHA_M(5), 0);
        S3_SHA_W(S3_SHA_M(6), 0);
        S3_SHA_W(S3_SHA_M(7), 0);
        S3_SHA_W(S3_SHA_M(8), 0);
        S3_SHA_W(S3_SHA_M(15), lenFirst);
        S3_SHA_BARRIER();
        do { S3_SHA_R(S3_SHA_OFF(SHA_BUSY_REG), busy); } while (busy);

        S3_SHA_R(S3_SHA_H(7), d);
        if (__builtin_expect((d >> 16) == 0, 0))
        {
            hash[7] = d;
            S3_SHA_R(S3_SHA_H(0), hash[0]);
            S3_SHA_R(S3_SHA_H(1), hash[1]);
            S3_SHA_R(S3_SHA_H(2), hash[2]);
            S3_SHA_R(S3_SHA_H(3), hash[3]);
            S3_SHA_R(S3_SHA_H(4), hash[4]);
            S3_SHA_R(S3_SHA_H(5), hash[5]);
            S3_SHA_R(S3_SHA_H(6), hash[6]);
            *nonce = n;
            return true;
        }
        ++n;
    }
    *nonce = n;
    return false;
}

#endif // CONFIG_IDF_TARGET_ESP32S3
#endif // HW_MINER_S3_H
