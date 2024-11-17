// memsys.cpp
// Defines the functions for the memory system.

#include "memsys.h"
#include "cache.h"
#include "dram.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>

// Constants
#define PAGE_SIZE 4096
#define DCACHE_HIT_LATENCY 1
#define ICACHE_HIT_LATENCY 1
#define L2CACHE_HIT_LATENCY 10

// Externally defined global variables
extern Mode SIM_MODE;
extern uint64_t CACHE_LINESIZE;
extern ReplacementPolicy REPL_POLICY;       // Replacement policy for L1 caches
extern uint64_t DCACHE_SIZE;
extern uint64_t DCACHE_ASSOC;
extern uint64_t ICACHE_SIZE;
extern uint64_t ICACHE_ASSOC;
extern uint64_t L2CACHE_SIZE;
extern uint64_t L2CACHE_ASSOC;
extern ReplacementPolicy L2CACHE_REPL;      // Replacement policy for L2 cache
extern unsigned int NUM_CORES;
extern uint64_t current_cycle;

/**
 * Allocate and initialize the memory system.
 *
 * @return A pointer to the memory system.
 */
MemorySystem *memsys_new()
{
    MemorySystem *sys = (MemorySystem *)calloc(1, sizeof(MemorySystem));

    if (SIM_MODE == SIM_MODE_A)
    {
        // Only data cache
        sys->dcache = cache_new(DCACHE_SIZE, DCACHE_ASSOC, CACHE_LINESIZE, REPL_POLICY);
    }
    else if (SIM_MODE == SIM_MODE_B || SIM_MODE == SIM_MODE_C)
    {
        // Single-core with L1 instruction and data caches, shared L2 cache
        sys->dcache = cache_new(DCACHE_SIZE, DCACHE_ASSOC, CACHE_LINESIZE, REPL_POLICY);
        sys->icache = cache_new(ICACHE_SIZE, ICACHE_ASSOC, CACHE_LINESIZE, REPL_POLICY);
        sys->l2cache = cache_new(L2CACHE_SIZE, L2CACHE_ASSOC, CACHE_LINESIZE, L2CACHE_REPL);
        sys->dram = dram_new();
    }
    else if (SIM_MODE == SIM_MODE_DEF)
    {
        // Multicore system with per-core L1 caches and shared L2 and DRAM
        for (unsigned int i = 0; i < NUM_CORES; i++)
        {
            sys->dcache_coreid[i] = cache_new(DCACHE_SIZE, DCACHE_ASSOC, CACHE_LINESIZE, REPL_POLICY);
            sys->icache_coreid[i] = cache_new(ICACHE_SIZE, ICACHE_ASSOC, CACHE_LINESIZE, REPL_POLICY);
        }
        sys->l2cache = cache_new(L2CACHE_SIZE, L2CACHE_ASSOC, CACHE_LINESIZE, L2CACHE_REPL);
        sys->dram = dram_new();

        // Initialize page tables for each core (simplified for simulation)
        sys->page_tables = (uint64_t **)calloc(NUM_CORES, sizeof(uint64_t *));
        for (unsigned int i = 0; i < NUM_CORES; i++)
        {
            sys->page_tables[i] = (uint64_t *)calloc(1 << 20, sizeof(uint64_t)); // Assuming up to 1M pages per core
        }
    }

    // Initialize statistics
    sys->stat_ifetch_access = 0;
    sys->stat_load_access = 0;
    sys->stat_store_access = 0;
    sys->stat_ifetch_delay = 0;
    sys->stat_load_delay = 0;
    sys->stat_store_delay = 0;

    return sys;
}

/**
 * Access the given memory address from an instruction fetch or load/store.
 *
 * Return the delay in cycles incurred by this memory access. Also update the
 * statistics accordingly.
 *
 * @param sys The memory system to use for the access.
 * @param addr The address to access (in bytes).
 * @param type The type of memory access.
 * @param core_id The CPU core ID that requested this access.
 * @return The delay in cycles incurred by this memory access.
 */
uint64_t memsys_access(MemorySystem *sys, uint64_t addr, AccessType type, unsigned int core_id)
{
    uint64_t delay = 0;

    // All cache transactions happen at line granularity, so we convert the
    // byte address to a cache line address.
    uint64_t line_addr = addr / CACHE_LINESIZE;

    if (SIM_MODE == SIM_MODE_A)
    {
        delay = memsys_access_modeA(sys, line_addr, type, core_id);
    }
    else if (SIM_MODE == SIM_MODE_B || SIM_MODE == SIM_MODE_C)
    {
        delay = memsys_access_modeBC(sys, line_addr, type, core_id);
    }
    else if (SIM_MODE == SIM_MODE_DEF)
    {
        delay = memsys_access_modeDEF(sys, addr, type, core_id);
    }

    // Update the statistics.
    if (type == ACCESS_TYPE_IFETCH)
    {
        sys->stat_ifetch_access++;
        sys->stat_ifetch_delay += delay;
    }
    else if (type == ACCESS_TYPE_LOAD)
    {
        sys->stat_load_access++;
        sys->stat_load_delay += delay;
    }
    else if (type == ACCESS_TYPE_STORE)
    {
        sys->stat_store_access++;
        sys->stat_store_delay += delay;
    }

    return delay;
}

/**
 * In mode A, access the given memory address from a load or store.
 *
 * Return the simulated delay in cycles for this memory access, which is 0
 * because timing is not simulated in this mode.
 *
 * @param sys The memory system to use for the access.
 * @param line_addr The address of the cache line to access (in units of the
 *                  cache line size).
 * @param type The type of memory access.
 * @param core_id The CPU core ID that requested this access.
 * @return Always 0 in this mode.
 */
uint64_t memsys_access_modeA(MemorySystem *sys, uint64_t line_addr, AccessType type, unsigned int core_id)
{
    bool needs_dcache_access = false;
    bool is_write = false;

    if (type == ACCESS_TYPE_LOAD)
    {
        needs_dcache_access = true;
        is_write = false;
    }
    else if (type == ACCESS_TYPE_STORE)
    {
        needs_dcache_access = true;
        is_write = true;
    }

    if (needs_dcache_access)
    {
        Cache *dcache = sys->dcache; // Only one core in mode A
        CacheResult outcome = cache_access(dcache, line_addr, is_write, core_id);
        if (outcome == MISS)
        {
            cache_install(dcache, line_addr, is_write, core_id);
        }
    }

    // Timing is not simulated in Part A.
    return 0;
}

/**
 * In mode B or C, access the given memory address from an instruction fetch or
 * load/store.
 *
 * Return the delay in cycles incurred by this memory access.
 *
 * @param sys The memory system to use for the access.
 * @param line_addr The address of the cache line to access (in units of the
 *                  cache line size).
 * @param type The type of memory access.
 * @param core_id The CPU core ID that requested this access.
 * @return The delay in cycles incurred by this memory access.
 */
uint64_t memsys_access_modeBC(MemorySystem *sys, uint64_t line_addr, AccessType type, unsigned int core_id)
{
    uint64_t delay = 0;
    bool is_write = (type == ACCESS_TYPE_STORE);
    CacheResult outcome;

    if (type == ACCESS_TYPE_IFETCH)
    {
        // Instruction fetch
        delay += ICACHE_HIT_LATENCY;
        Cache *icache = sys->icache;
        outcome = cache_access(icache, line_addr, false, core_id);
        if (outcome == MISS)
        {
            cache_install(icache, line_addr, false, core_id);

            // Access L2 cache
            uint64_t l2_delay = memsys_l2_access(sys, line_addr, false, core_id);
            delay += l2_delay;
        }
    }
    else if (type == ACCESS_TYPE_LOAD || type == ACCESS_TYPE_STORE)
    {
        // Data load or store
        delay += DCACHE_HIT_LATENCY;
        Cache *dcache = sys->dcache;
        outcome = cache_access(dcache, line_addr, is_write, core_id);
        if (outcome == MISS)
        {
            cache_install(dcache, line_addr, is_write, core_id);

            // Access L2 cache
            uint64_t l2_delay = memsys_l2_access(sys, line_addr, false, core_id);
            delay += l2_delay;

            // Handle write-back from L1
            if (dcache->last_evicted_line.valid && dcache->last_evicted_line.dirty)
            {
                uint64_t wb_line_addr = (dcache->last_evicted_line.tag * dcache->num_sets) + (line_addr % dcache->num_sets);
                memsys_l2_access(sys, wb_line_addr, true, core_id);
            }
        }
    }

    return delay;
}

/**
 * In mode D, E, or F, access the given virtual address from an instruction
 * fetch or load/store.
 *
 * Return the delay in cycles incurred by this memory access.
 *
 * @param sys The memory system to use for the access.
 * @param v_addr The virtual address to access (in bytes).
 * @param type The type of memory access.
 * @param core_id The CPU core ID that requested this access.
 * @return The delay in cycles incurred by this memory access.
 */
uint64_t memsys_access_modeDEF(MemorySystem *sys, uint64_t v_addr, AccessType type, unsigned int core_id)
{
    uint64_t delay = 0;
    uint64_t v_line_addr = v_addr / CACHE_LINESIZE;

    // Use v_line_addr in place of v_addr
    // Extract VPN and offset using v_line_addr
    uint64_t vpn = v_line_addr / (PAGE_SIZE / CACHE_LINESIZE);
    uint64_t offset = v_line_addr % (PAGE_SIZE / CACHE_LINESIZE);

    // Convert VPN to PFN
    uint64_t pfn = memsys_convert_vpn_to_pfn(sys, vpn, core_id);

    // Compute physical line address
    uint64_t p_line_addr = (pfn * (PAGE_SIZE / CACHE_LINESIZE)) + offset;

    bool is_write = (type == ACCESS_TYPE_STORE);
    CacheResult outcome;

    if (type == ACCESS_TYPE_IFETCH)
    {
        // Instruction fetch
        delay += ICACHE_HIT_LATENCY;
        Cache *icache = sys->icache_coreid[core_id];
        outcome = cache_access(icache, p_line_addr, false, core_id);
        if (outcome == MISS)
        {
            cache_install(icache, p_line_addr, false, core_id);

            // Access L2 cache
            uint64_t l2_delay = memsys_l2_access(sys, p_line_addr, false, core_id);
            delay += l2_delay;
        }
    }
    else if (type == ACCESS_TYPE_LOAD || type == ACCESS_TYPE_STORE)
    {
        // Data load or store
        delay += DCACHE_HIT_LATENCY;
        Cache *dcache = sys->dcache_coreid[core_id];
        outcome = cache_access(dcache, p_line_addr, is_write, core_id);
        if (outcome == MISS)
        {
            cache_install(dcache, p_line_addr, is_write, core_id);

            // Access L2 cache
            uint64_t l2_delay = memsys_l2_access(sys, p_line_addr, false, core_id);
            delay += l2_delay;

            // Handle write-back from L1
            if (dcache->last_evicted_line.valid && dcache->last_evicted_line.dirty)
            {
                uint64_t wb_line_addr = (dcache->last_evicted_line.tag * dcache->num_sets) + (p_line_addr % dcache->num_sets);
                memsys_l2_access(sys, wb_line_addr, true, core_id);
            }
        }
    }

    return delay;
}

/**
 * Access the given address through the shared L2 cache.
 *
 * Return the delay in cycles incurred by the L2 (and possibly DRAM) access.
 *
 * @param sys The memory system to use for the access.
 * @param line_addr The physical address of the cache line to access (in units
 *                  of the cache line size).
 * @param is_writeback Whether this access is a writeback from an L1 cache.
 * @param core_id The CPU core ID that requested this access.
 * @return The delay in cycles incurred by this access.
 */
uint64_t memsys_l2_access(MemorySystem *sys, uint64_t line_addr, bool is_writeback, unsigned int core_id)
{
    uint64_t delay = L2CACHE_HIT_LATENCY;
    CacheResult outcome;

    outcome = cache_access(sys->l2cache, line_addr, is_writeback, core_id);
    if (outcome == MISS)
    {
        if (!is_writeback)
        {
            cache_install(sys->l2cache, line_addr, false, core_id);

            // Access DRAM
            uint64_t dram_delay = dram_access(sys->dram, line_addr, false);
            delay += dram_delay;
        }
        else
        {
            // For writebacks, install the line in L2 and mark it dirty
            cache_install(sys->l2cache, line_addr, true, core_id);
        }

        // Handle write-back from L2
        if (sys->l2cache->last_evicted_line.valid && sys->l2cache->last_evicted_line.dirty)
        {
            uint64_t wb_line_addr = (sys->l2cache->last_evicted_line.tag * sys->l2cache->num_sets) + sys->l2cache->last_evicted_line.set_index;
            dram_access(sys->dram, wb_line_addr, true);
        }
    }
    else
    {
        // L2 Hit
        // For writebacks, the line would already be marked dirty by cache_access
    }

    return delay;
}

/**
 * Convert the given virtual page number (VPN) to its corresponding physical
 * frame number (PFN).
 *
 * @param sys The memory system being used.
 * @param vpn The virtual page number to convert.
 * @param core_id The CPU core ID that requested this access.
 * @return The physical frame number corresponding to the given VPN.
 */
uint64_t memsys_convert_vpn_to_pfn(MemorySystem *sys, uint64_t vpn, unsigned int core_id)
{
    uint64_t pfn = sys->page_tables[core_id][vpn];

    if (pfn == 0)
    {
        // Page fault, assign a new PFN
        pfn = vpn + (core_id * (1 << 20)); // Simple mapping for simulation
        sys->page_tables[core_id][vpn] = pfn;
    }

    return pfn;
}

/**
 * Print the statistics of the memory system.
 * 
 * This is implemented for you. You must not modify its output format.
 * 
 * @param dram The memory system to print the statistics of.
 */
void memsys_print_stats(MemorySystem *sys)
{
    double ifetch_delay_avg = 0;
    double load_delay_avg = 0;
    double store_delay_avg = 0;

    if (sys->stat_ifetch_access)
    {
        ifetch_delay_avg = (double)(sys->stat_ifetch_delay) / (double)(sys->stat_ifetch_access);
    }

    if (sys->stat_load_access)
    {
        load_delay_avg = (double)(sys->stat_load_delay) / (double)(sys->stat_load_access);
    }

    if (sys->stat_store_access)
    {
        store_delay_avg = (double)(sys->stat_store_delay) / (double)(sys->stat_store_access);
    }

    printf("\n");
    printf("MEMSYS_IFETCH_ACCESS   \t\t : %10llu\n", sys->stat_ifetch_access);
    printf("MEMSYS_LOAD_ACCESS     \t\t : %10llu\n", sys->stat_load_access);
    printf("MEMSYS_STORE_ACCESS    \t\t : %10llu\n", sys->stat_store_access);
    printf("MEMSYS_IFETCH_AVGDELAY \t\t : %10.3f\n", ifetch_delay_avg);
    printf("MEMSYS_LOAD_AVGDELAY   \t\t : %10.3f\n", load_delay_avg);
    printf("MEMSYS_STORE_AVGDELAY  \t\t : %10.3f\n", store_delay_avg);

    if (SIM_MODE == SIM_MODE_A)
    {
        cache_print_stats(sys->dcache, "DCACHE");
    }

    if ((SIM_MODE == SIM_MODE_B) || (SIM_MODE == SIM_MODE_C))
    {
        cache_print_stats(sys->icache, "ICACHE");
        cache_print_stats(sys->dcache, "DCACHE");
        cache_print_stats(sys->l2cache, "L2CACHE");
        dram_print_stats(sys->dram);
    }

    if (SIM_MODE == SIM_MODE_DEF) 
    {
        assert(NUM_CORES == 2);
        cache_print_stats(sys->icache_coreid[0], "ICACHE_0");
        cache_print_stats(sys->dcache_coreid[0], "DCACHE_0");
        cache_print_stats(sys->icache_coreid[1], "ICACHE_1");
        cache_print_stats(sys->dcache_coreid[1], "DCACHE_1");
        cache_print_stats(sys->l2cache, "L2CACHE");
        dram_print_stats(sys->dram);
    }
}
