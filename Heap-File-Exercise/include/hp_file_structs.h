#ifndef HP_FILE_STRUCTS_H
#define HP_FILE_STRUCTS_H

#include "record.h"
#include "bf.h"

/**
 * @file hp_file_structs.h
 * @brief Data structures for heap file management
 */

/* -------------------------------------------------------------------------- */
/*                              Data Structures                               */
/* -------------------------------------------------------------------------- */

/**
 * @brief Heap file header containing metadata about the file organization
 */
typedef struct HeapFileHeader {
    int totalBlocks;
    int totalRecords;
    int finalblock;
    int capacity;
} HeapFileHeader;

/**
 * @brief Iterator for scanning through records in a heap file
 */
typedef struct HeapFileIterator{
    int file_handle;
    int currentBlock;
    int indexinblock;
    int totalBlocks;
    int search_id;
    BF_Block *block;
    int pinned;     // 0 = no pinned  1 = pinned
} HeapFileIterator;

/**
 * @brief PageHeader at the start of each data block, keeping a record count and capacity (BF_BLOCK_SIZE and sizeof)
 */

typedef struct PageHeader {
    int recordCount;
   
} PageHeader;

#endif /* HP_FILE_STRUCTS_H */
