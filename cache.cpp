// cache.cpp
// Defines the functions used to implement the cache.

#include "cache.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

////////////////////////////////////////////////////////////////////////////////
//                    EXTERNALLY DEFINED GLOBAL VARIABLES                    //
////////////////////////////////////////////////////////////////////////////////

/**
 * The current clock cycle number.
 * 
 * This can be used as a timestamp for implementing the LRU replacement policy.
 */
extern uint64_t current_cycle;

/**
 * For static way partitioning, the quota of ways in each set that can be
 * assigned to core 0.
 * 
 * The remaining number of ways is the quota for core 1.
 * 
 * This is used to implement extra credit part E.
 */
extern unsigned int SWP_CORE0_WAYS;

////////////////////////////////////////////////////////////////////////////////
//                           FUNCTION DEFINITIONS                            //
////////////////////////////////////////////////////////////////////////////////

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
                 ReplacementPolicy replacement_policy)
{
    Cache *c = (Cache *)malloc(sizeof(Cache));
    if (c == NULL)
    {
        fprintf(stderr, "Failed to allocate memory for Cache\n");
        exit(1);
    }

    c->num_ways = associativity;
    c->line_size = line_size;
    c->replacement_policy = replacement_policy;
    c->num_sets = size / (associativity * line_size);

    // Allocate memory for the sets
    c->sets = (CacheSet *)malloc(c->num_sets * sizeof(CacheSet));
    if (c->sets == NULL)
    {
        fprintf(stderr, "Failed to allocate memory for Cache sets\n");
        exit(1);
    }

    // Initialize cache sets and lines
    for (uint64_t i = 0; i < c->num_sets; i++)
    {
        for (uint64_t j = 0; j < c->num_ways; j++)
        {
            c->sets[i].lines[j].valid = false;
            c->sets[i].lines[j].dirty = false;
            c->sets[i].lines[j].tag = 0;
            c->sets[i].lines[j].core_id = 0;
            c->sets[i].lines[j].last_access_time = 0;
        }
    }

    // Initialize statistics
    c->stat_read_access = 0;
    c->stat_read_miss = 0;
    c->stat_write_access = 0;
    c->stat_write_miss = 0;
    c->stat_dirty_evicts = 0;

    // Initialize last evicted line
    c->last_evicted_line.valid = false;
    c->last_evicted_line.dirty = false;
    c->last_evicted_line.tag = 0;
    c->last_evicted_line.core_id = 0;
    c->last_evicted_line.last_access_time = 0;

    // Seed the random number generator for RANDOM replacement policy
    if (c->replacement_policy == RANDOM)
    {
        srand(0); // Use a fixed seed for reproducibility
    }

    return c;
}

/**
 * Access the cache at the given address.
 *
 * @param c The cache to access.
 * @param line_addr The address of the cache line to access (in units of the
 *                  cache line size, i.e., excluding the line offset bits).
 * @param is_write Whether this access is a write.
 * @param core_id The CPU core ID that requested this access.
 * @return Whether the cache access was a hit or a miss.
 */
CacheResult cache_access(Cache *c, uint64_t line_addr, bool is_write,
                         unsigned int core_id)
{
    uint64_t set_index = line_addr % c->num_sets;
    uint64_t tag = line_addr / c->num_sets;

    CacheSet *set = &(c->sets[set_index]);

    // Update access statistics
    if (is_write)
        c->stat_write_access++;
    else
        c->stat_read_access++;

    // Search the cache set for a matching line
    for (uint64_t way = 0; way < c->num_ways; way++)
    {
        CacheLine *line = &(set->lines[way]);
        if (line->valid && line->tag == tag)
        {
            // Cache hit
            line->last_access_time = current_cycle;
            if (is_write)
                line->dirty = true;
            return HIT;
        }
    }

    // Cache miss
    if (is_write)
        c->stat_write_miss++;
    else
        c->stat_read_miss++;

    return MISS;
}

/**
 * Install the cache line with the given address.
 *
 * @param c The cache to install the line into.
 * @param line_addr The address of the cache line to install (in units of the
 *                  cache line size, i.e., excluding the line offset bits).
 * @param is_write Whether this install is triggered by a write.
 * @param core_id The CPU core ID that requested this access.
 */
void cache_install(Cache *c, uint64_t line_addr, bool is_write,
                   unsigned int core_id)
{
    uint64_t set_index = line_addr % c->num_sets;
    uint64_t tag = line_addr / c->num_sets;

    CacheSet *set = &(c->sets[set_index]);

    unsigned int victim_way = cache_find_victim(c, set_index, core_id);

    CacheLine *victim_line = &(set->lines[victim_way]);

    // Copy victim line into last_evicted_line
    c->last_evicted_line = *victim_line;

    // Update dirty eviction count if necessary
    if (victim_line->valid && victim_line->dirty)
    {
        c->stat_dirty_evicts++;
    }

    // Install the new line into the victim way
    victim_line->valid = true;
    victim_line->dirty = is_write;
    victim_line->tag = tag;
    victim_line->last_access_time = current_cycle;
    victim_line->core_id = core_id;
}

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
                               unsigned int core_id)
{
    CacheSet *set = &(c->sets[set_index]);

    // First, look for an invalid (empty) line
    for (unsigned int way = 0; way < c->num_ways; way++)
    {
        if (!set->lines[way].valid)
        {
            return way; // Use the first available invalid line
        }
    }

    // All lines are valid; apply the replacement policy
    if (c->replacement_policy == LRU)
    {
        // Find the least recently used line
        uint64_t min_time = set->lines[0].last_access_time;
        unsigned int victim_way = 0;
        for (unsigned int way = 1; way < c->num_ways; way++)
        {
            if (set->lines[way].last_access_time < min_time)
            {
                min_time = set->lines[way].last_access_time;
                victim_way = way;
            }
        }
        return victim_way;
    }
    else if (c->replacement_policy == RANDOM)
    {
        // Select a random way to evict
        unsigned int victim_way = rand() % c->num_ways;
        return victim_way;
    }
    else
    {
        // Replacement policies for parts E and F are not implemented in Part A
        fprintf(stderr, "Error: Replacement policy not implemented\n");
        exit(1);
    }
}

/**
 * Print the statistics of the given cache.
 *
 * @param c The cache to print the statistics of.
 * @param header A label for the cache, which is used as a prefix for each
 *               statistic.
 */
void cache_print_stats(Cache *c, const char *header)
{
    double read_miss_percent = 0.0;
    double write_miss_percent = 0.0;

    if (c->stat_read_access)
    {
        read_miss_percent = 100.0 * (double)(c->stat_read_miss) /
                            (double)(c->stat_read_access);
    }

    if (c->stat_write_access)
    {
        write_miss_percent = 100.0 * (double)(c->stat_write_miss) /
                             (double)(c->stat_write_access);
    }

    printf("\n");
    printf("%s_READ_ACCESS     \t\t : %10llu\n", header, c->stat_read_access);
    printf("%s_WRITE_ACCESS    \t\t : %10llu\n", header, c->stat_write_access);
    printf("%s_READ_MISS       \t\t : %10llu\n", header, c->stat_read_miss);
    printf("%s_WRITE_MISS      \t\t : %10llu\n", header, c->stat_write_miss);
    printf("%s_READ_MISS_PERC  \t\t : %10.3f\n", header, read_miss_percent);
    printf("%s_WRITE_MISS_PERC \t\t : %10.3f\n", header, write_miss_percent);
    printf("%s_DIRTY_EVICTS    \t\t : %10llu\n", header, c->stat_dirty_evicts);
}
