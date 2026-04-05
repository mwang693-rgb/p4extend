/*======================================================================
 * FILE: grab_real.h
 * Extends grab.h with real data in cache lines + write policies.
 *
 * Changes from grab.h:
 *   - cache_line_t: added dirty bit and data pointer (real B bytes)
 *   - new globals: main_memory, write_policy, writeback_counter
 *   - simulate_memory_access: added is_write parameter
 *----------------------------------------------------------------------
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <inttypes.h>
#include <unistd.h>
#include <string.h>

#ifndef _GRAB_REAL_H_
#define _GRAB_REAL_H_

// dimensions of simulated cache (initialized in main())
int b = 0;
int s = 0;
int t = 0;
int E = 0;
int S = 0;
int B = 0;
int C = 0;

#define MAIN_MEMORY_SIZE (1 << 20)  // 1MB simulated main memory

typedef uint64_t address_t;

// CHANGED: added dirty bit + data pointer to hold real cache line bytes
typedef struct cache_line {
    uint8_t   valid;
    uint8_t   dirty;           // write-back: line modified but not yet in main memory
    address_t tag;
    int       access_counter;
    uint8_t  *data;            // B bytes of real data copied from main memory
} cache_line_t;

typedef cache_line_t* cache_set_t;
typedef cache_set_t*  cache_t;

cache_t   cache       = NULL;
uint8_t  *main_memory = NULL;  // NEW: simulated main memory with real content
int write_policy      = 0;     // NEW: 0 = write-through, 1 = write-back

int hit_counter       = 0;
int miss_counter      = 0;
int eviction_counter  = 0;
int writeback_counter = 0;     // NEW: counts dirty lines written back to main memory

void init_cache_memory();
void free_cache_memory();
void simulate_memory_access(address_t address, int size, int is_write);
void simulate_full_trace(char* filename);

#endif // _GRAB_REAL_H_
