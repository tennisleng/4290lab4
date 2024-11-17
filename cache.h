#ifndef __CACHE_H__
#define __CACHE_H__

#include "types.h"
#include <stdbool.h>
#include <stdint.h>

// Maximum number of ways per cache set
#define MAX_WAYS_PER_CACHE_SET 16

// Data Structures as per Appendix A

/** Possible replacement policies for the cache. */
typedef enum ReplacementPolicyEnum
{
    LRU = 0,    // Evict the least recently used line.
    RANDOM = 1, // Evict a random line.
    SWP = 2,    // Static Way Partitioning (Part E)
    DWP = 3,    // Dynamic Way Partitioning (Part F)
} ReplacementPolicy;

/** Whether a cache access is a hit or a miss. */
typedef enum CacheResultEnum
{
    HIT = 1,  // The access hit the cache.
    MISS = 0, // The access missed the cache.
} CacheResult;

/** A single cache line. */
typedef struct CacheLine
{
    bool valid;                // Valid bit
    bool dirty;                // Dirty bit
    uint64_t tag;              // Tag of the cache line
    unsigned int core_id;      // Core ID owning the line (for multi-core)
    uint64_t last_access_time; // For LRU replacement policy
    unsigned int set_index;    // For SWP and DWP
} CacheLine;

/** A single cache set. */
typedef struct CacheSet
{
    CacheLine lines[MAX_WAYS_PER_CACHE_SET]; // Array of cache lines
} CacheSet;

/** A single cache module. */
typedef struct Cache
{
    CacheSet *sets;                    // Array of cache sets
    uint64_t num_sets;                 // Number of sets in the cache
    uint64_t num_ways;                 // Associativity (number of ways)
    uint64_t line_size;                // Size of a cache line in bytes
    ReplacementPolicy replacement_policy; // Replacement policy (LRU, Random, etc.)
    CacheLine last_evicted_line;       // For passing evicted line to higher level

    // Statistics
    unsigned long long stat_read_access;   // Total read accesses
    unsigned long long stat_read_miss;     // Total read misses
    unsigned long long stat_write_access;  // Total write accesses
    unsigned long long stat_write_miss;    // Total write misses
    unsigned long long stat_dirty_evicts;  // Total dirty evictions
} Cache;

// Function Prototypes

/**
 * Allocate and initialize a cache.
 * 
 * @param size The size of the cache in bytes.
 * @param associativity The associativity of the cache.
 * @param line_size The size of a cache line in bytes.
 * @param replacement_policy The replacement policy of the cache.
 * @return A pointer to the cache.
 */
Cache *cache_new(uint64_t size, uint64_t associativity, uint64_t line_size,
                 ReplacementPolicy replacement_policy);

/**
 * Access the cache at the given address.
 * 
 * Also update the cache statistics accordingly.
 * 
 * @param c The cache to access.
 * @param line_addr The address of the cache line to access.
 * @param is_write Whether this access is a write.
 * @param core_id The CPU core ID that requested this access.
 * @return Whether the cache access was a hit or a miss.
 */
CacheResult cache_access(Cache *c, uint64_t line_addr, bool is_write,
                         unsigned int core_id);

/**
 * Install the cache line with the given address.
 * 
 * Also update the cache statistics accordingly.
 * 
 * @param c The cache to install the line into.
 * @param line_addr The address of the cache line to install.
 * @param is_write Whether this install is triggered by a write.
 * @param core_id The CPU core ID that requested this access.
 */
void cache_install(Cache *c, uint64_t line_addr, bool is_write,
                   unsigned int core_id);

/**
 * Find which way in a given cache set to replace when a new cache line needs
 * to be installed.
 * 
 * @param c The cache to search.
 * @param set_index The index of the cache set to search.
 * @param core_id The CPU core ID that requested this access.
 * @return The index of the victim way.
 */
unsigned int cache_find_victim(Cache *c, unsigned int set_index,
                               unsigned int core_id);

/**
 * Print the statistics of the given cache.
 * 
 * @param c The cache to print the statistics of.
 * @param label A label for the cache, which is used as a prefix for each
 *              statistic.
 */
void cache_print_stats(Cache *c, const char *label);

#endif // __CACHE_H__
