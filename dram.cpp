// dram.cpp
// Defines the functions used to implement DRAM.

#include "dram.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>

// Constants
#define DELAY_SIM_MODE_B 100
#define DELAY_ACT 45
#define DELAY_CAS 45
#define DELAY_PRE 45
#define DELAY_BUS 10
#define ROW_BUFFER_SIZE 1024
#define NUM_BANKS 16

// Externally defined global variables
extern Mode SIM_MODE;
extern uint64_t CACHE_LINESIZE;
extern DRAMPolicy DRAM_PAGE_POLICY;

/**
 * Allocate and initialize a DRAM module.
 *
 * @return A pointer to the DRAM module.
 */
DRAM *dram_new()
{
    DRAM *dram = (DRAM *)calloc(1, sizeof(DRAM));

    for (unsigned int i = 0; i < NUM_BANKS; i++)
    {
        dram->banks[i].valid = false;
        dram->banks[i].row_id = 0;
    }

    // Initialize statistics
    dram->stat_read_access = 0;
    dram->stat_read_delay = 0;
    dram->stat_write_access = 0;
    dram->stat_write_delay = 0;

    return dram;
}

/**
 * Access the DRAM at the given cache line address.
 *
 * @param dram The DRAM module to access.
 * @param line_addr The address of the cache line to access (in units of the cache line size).
 * @param is_dram_write Whether this access writes to DRAM.
 * @return The delay in cycles incurred by this DRAM access.
 */
uint64_t dram_access(DRAM *dram, uint64_t line_addr, bool is_dram_write)
{
    uint64_t delay = 0;

    if (SIM_MODE == SIM_MODE_B)
    {
        // Part B: Fixed DRAM latency
        delay = DELAY_SIM_MODE_B;
    }
    else
    {
        // Parts C-F: Use detailed DRAM timing model
        delay = dram_access_mode_CDEF(dram, line_addr, is_dram_write);
    }

    // Update statistics
    if (is_dram_write)
    {
        dram->stat_write_access++;
        dram->stat_write_delay += delay;
    }
    else
    {
        dram->stat_read_access++;
        dram->stat_read_delay += delay;
    }

    return delay;
}

/**
 * For parts C through F, access the DRAM at the given cache line address.
 *
 * @param dram The DRAM module to access.
 * @param line_addr The address of the cache line to access (in units of the cache line size).
 * @param is_dram_write Whether this access writes to DRAM.
 * @return The delay in cycles incurred by this DRAM access.
 */
uint64_t dram_access_mode_CDEF(DRAM *dram, uint64_t line_addr, bool is_dram_write) {
    uint64_t delay = 0;
    const uint64_t row_buffer_size_bytes = 1024;
    uint64_t lines_per_row = row_buffer_size_bytes / CACHE_LINESIZE;
    uint64_t bank_id = (line_addr / lines_per_row) % NUM_BANKS;
    uint64_t row_id = (line_addr / lines_per_row) / NUM_BANKS;

    RowbufEntry *bank = &dram->banks[bank_id];

    if (DRAM_PAGE_POLICY == OPEN_PAGE) {
        if (bank->valid && bank->row_id == row_id) {
            // Row hit - only need column access and data transfer
            delay = DELAY_CAS + DELAY_BUS;
        } else {
            // Row miss - need to:
            // 1. Precharge current row (if valid)
            // 2. Activate new row
            // 3. Column access
            // 4. Data transfer
            if (bank->valid) {
                delay += DELAY_PRE;  // Precharge current row
            }
            delay += DELAY_ACT;      // Activate new row
            delay += DELAY_CAS;      // Column access
            delay += DELAY_BUS;      // Data transfer
            
            // Update row buffer state
            bank->valid = true;
            bank->row_id = row_id;
        }
    } else if (DRAM_PAGE_POLICY == CLOSE_PAGE) {
        // Close-page policy always:
        // 1. Precharges current row (if valid)
        // 2. Activates new row
        // 3. Column access
        // 4. Data transfer
        // 5. Precharges new row
       
        delay += DELAY_ACT;      // Activate new row
        delay += DELAY_CAS;      // Column access
        delay += DELAY_BUS;      // Data transfer
        
        // Mark row buffer as invalid since we're closing it
        bank->valid = false;
        bank->row_id = 0;        // Optional: clear row_id
    }

    return delay;
}

/**
 * Print the statistics of the DRAM module.
 *
 * @param dram The DRAM module to print the statistics of.
 */
void dram_print_stats(DRAM *dram)
{
    double avg_read_delay = 0.0;
    double avg_write_delay = 0.0;

    if (dram->stat_read_access)
    {
        avg_read_delay = (double)(dram->stat_read_delay) /
                         (double)(dram->stat_read_access);
    }

    if (dram->stat_write_access)
    {
        avg_write_delay = (double)(dram->stat_write_delay) /
                          (double)(dram->stat_write_access);
    }

    printf("\n");
    printf("DRAM_READ_ACCESS     \t\t : %10llu\n", dram->stat_read_access);
    printf("DRAM_WRITE_ACCESS    \t\t : %10llu\n", dram->stat_write_access);
    printf("DRAM_READ_DELAY_AVG  \t\t : %10.3f\n", avg_read_delay);
    printf("DRAM_WRITE_DELAY_AVG \t\t : %10.3f\n", avg_write_delay);
}
