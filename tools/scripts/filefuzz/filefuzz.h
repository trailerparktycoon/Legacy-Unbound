/* What a filefuzz target provides (tools/scripts/filefuzz/filefuzz.sh). */
#ifndef FILEFUZZ_H
#define FILEFUZZ_H

#include <stddef.h>
#include <stdint.h>

#define FILEFUZZ_MAX (1u << 20)

#ifdef __cplusplus
extern "C" {
#endif
/* One input: a whole file's bytes, or what the target says. */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
/* Seed i into out (max bytes): its length, 0 when there are no more. Made
 * by the target itself, never from a game file. */
size_t fuzz_seed(unsigned i, uint8_t *out, size_t max);
#ifdef __cplusplus
}
#endif
#endif
