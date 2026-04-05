/*======================================================================
 * FILE: grab_real.c
 * Extends grab.c with:
 *   - real data bytes stored in each cache line
 *   - simulated main memory (1MB, pre-filled with real content)
 *   - write-through (policy 0) and write-back (policy 1) support
 *
 * Usage: grab_real b-bits s-bits lines write-policy(0/1) traceFile
 *
 * Differences from grab.c are marked with CHANGED / NEW comments.
 *----------------------------------------------------------------------
 */

#include "grab_real.h"

int main(int argc, char** argv) {
    if(argc != 6) {  // CHANGED: one extra arg for write policy
        fprintf(stderr,"Usage: grab_real b-bits s-bits lines write-policy(0=WT,1=WB) traceFile\n");
        return -1;
    }

    b = atoi(argv[1]);
    s = atoi(argv[2]);
    E = atoi(argv[3]);
    write_policy = atoi(argv[4]);  // NEW
    S = 1 << s;
    B = 1 << b;
    init_cache_memory();
    simulate_full_trace(argv[5]);  // CHANGED: argv index 5 instead of 4
    free_cache_memory();

    printf("hits: %i\n",       hit_counter);
    printf("misses: %i\n",     miss_counter);
    printf("evictions: %i\n",  eviction_counter);
    printf("writebacks: %i\n", writeback_counter);  // NEW
    printf("hit rate: %lf\n",  (double)hit_counter / (hit_counter + miss_counter));
}

void init_cache_memory() {
    cache = malloc(S * sizeof(cache_set_t));
    for(int i = 0; i < S; i++) {
        cache[i] = malloc(E * sizeof(cache_line_t));
        for(int j = 0; j < E; j++) {
            cache[i][j].valid          = 0;
            cache[i][j].dirty          = 0;  // NEW
            cache[i][j].tag            = 0;
            cache[i][j].access_counter = 0;
            cache[i][j].data           = malloc(B);       // NEW: allocate B bytes
            memset(cache[i][j].data, 0, B);               // NEW: zero-initialise
        }
    }
    // NEW: allocate and fill main memory with real content
    // pattern: byte at address i = low 8 bits of i, gives varied non-trivial data
    main_memory = malloc(MAIN_MEMORY_SIZE);
    for(int i = 0; i < MAIN_MEMORY_SIZE; i++)
        main_memory[i] = (uint8_t)(i & 0xFF);
}

void free_cache_memory() {
    for(int i = 0; i < S; i++) {
        for(int j = 0; j < E; j++)
            free(cache[i][j].data);  // NEW: free each line's data block
        free(cache[i]);
    }
    free(cache);
    free(main_memory);  // NEW
}

void simulate_full_trace(char* filename) {
    FILE* fin = fopen(filename,"r");
    if(!fin) {
        fprintf(stderr,"Error reading from file %s\n",filename);
        return;
    }

    const int MAX_LINE_WIDTH = 1024;
    char line[MAX_LINE_WIDTH];
    char command;
    address_t address;
    int size;

    while(fgets(line, MAX_LINE_WIDTH, fin) != NULL) {
        int read = sscanf(line," %c %" SCNx64 ",%i",&command,&address,&size);
        if((read != 3) || (command == 'I')) continue;

        // CHANGED: pass is_write flag based on command type
        // L = load (read), S = store (write), M = modify (read then write)
        if(command == 'S') {
            simulate_memory_access(address, size, 1);
        } else {
            simulate_memory_access(address, size, 0);       // L or first half of M
            if(command == 'M') simulate_memory_access(address, size, 1); // write half of M
        }
    }
    fclose(fin);
}

void simulate_memory_access(address_t address, int size, int is_write) {
    address_t offset = address & (B - 1);
    address_t sat    = (address >> b) & (S - 1);
    address_t tag    = address >> (b + s);

    int firstindex          = E;
    int lowestfrequencyindex = 0;  // CHANGED: start at 0 (not -1) to avoid UB

    for(int i = 0; i < E; i++) {
        // track LFU eviction candidate among valid lines
        if(cache[sat][i].valid == 1 &&
           cache[sat][i].access_counter < cache[sat][lowestfrequencyindex].access_counter) {
            lowestfrequencyindex = i;
        }
        // track first empty slot
        if(cache[sat][i].valid != 1 && i < firstindex) {
            firstindex = i;
        }
        // check hit
        if(cache[sat][i].valid == 1 && cache[sat][i].tag == tag) {
            hit_counter++;
            cache[sat][i].access_counter++;

            if(is_write) {
                // NEW: write the data byte into the cache line
                uint8_t new_byte = (uint8_t)(address & 0xFF);
                memset(cache[sat][i].data + offset, new_byte, size);

                if(write_policy == 0) {
                    // write-through: immediately update main memory as well
                    memcpy(main_memory + (address % MAIN_MEMORY_SIZE),
                           cache[sat][i].data + offset, size);
                } else {
                    // write-back: mark dirty, main memory update deferred to eviction
                    cache[sat][i].dirty = 1;
                }
            }
            return;
        }
    }

    // miss
    miss_counter++;

    int target;
    if(firstindex < E) {
        target = firstindex;
    } else {
        // eviction needed
        eviction_counter++;
        target = lowestfrequencyindex;

        // NEW: write-back policy — flush dirty line to main memory before replacing
        if(write_policy == 1 && cache[sat][target].dirty) {
            writeback_counter++;
            address_t evicted_block = (cache[sat][target].tag << (b + s)) | (sat << b);
            memcpy(main_memory + (evicted_block % MAIN_MEMORY_SIZE),
                   cache[sat][target].data, B);
        }
    }

    // NEW: load B bytes from main memory into the cache line (real data copy)
    address_t block_start = address - offset;
    memcpy(cache[sat][target].data,
           main_memory + (block_start % MAIN_MEMORY_SIZE), B);

    cache[sat][target].valid          = 1;
    cache[sat][target].dirty          = 0;
    cache[sat][target].tag            = tag;
    cache[sat][target].access_counter = 1;

    if(is_write) {
        // NEW: write new data into the freshly loaded cache line
        uint8_t new_byte = (uint8_t)(address & 0xFF);
        memset(cache[sat][target].data + offset, new_byte, size);

        if(write_policy == 0) {
            // write-through: also update main memory immediately
            memcpy(main_memory + (address % MAIN_MEMORY_SIZE),
                   cache[sat][target].data + offset, size);
        } else {
            // write-back: line is now dirty
            cache[sat][target].dirty = 1;
        }
    }

    // handle cross-block access (unchanged from original)
    if(offset + size > B) {
        int remaining_size = (offset + size) - B;
        address_t next_block_addr = (address - offset) + B;
        simulate_memory_access(next_block_addr, remaining_size, is_write);
    }
}
