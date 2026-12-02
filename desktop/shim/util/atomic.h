// Desktop sim: the program is single-threaded, so an atomic block is just a block.
#pragma once

#define ATOMIC_RESTORESTATE 0
#define ATOMIC_FORCEON 0
#define ATOMIC_BLOCK(type) for (int atomic_block_once = 1; atomic_block_once; atomic_block_once = 0)
