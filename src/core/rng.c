#include "life.h"

/* PCG-XSH-RR 64/32, arithmetic modulo 2^64. */
uint32_t life_rng_next(LifeRng *rng) {
    uint64_t old = rng->state;
    rng->state = old * UINT64_C(6364136223846793005) + rng->inc;
    uint32_t x = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    uint32_t rot = (uint32_t)(old >> 59u);
    return (x >> rot) | (x << ((0u - rot) & 31u));
}
void life_rng_seed(LifeRng *rng, uint64_t seed, uint64_t stream) {
    rng->state = 0;
    rng->inc = (stream << 1u) | 1u;
    (void)life_rng_next(rng);
    rng->state += seed;
    (void)life_rng_next(rng);
}
uint32_t life_rng_bounded(LifeRng *rng, uint32_t bound) {
    if (!bound) return 0;
    if ((bound & (bound-1u)) == 0) return life_rng_next(rng) & (bound-1u);
    uint32_t threshold = (0u - bound) % bound;
    for (;;) {
        uint32_t r = life_rng_next(rng);
        if (r >= threshold) return r % bound;
    }
}
