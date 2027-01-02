// Internal: runs one job on several threads at once and waits for all of them.
#pragma once

void rg_in_parallel(void (*work)(void *job), void *job, int threads);
// For sharing numbered pieces of work out: gives 0, 1, 2... to whichever thread asks.
long rg_next(volatile long *counter);
