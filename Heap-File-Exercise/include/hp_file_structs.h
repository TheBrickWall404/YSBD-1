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
    char heapID[4]; // "HEAP"
    int recordSize; // = sizeof(Record)
    int totalBlocks;
    int totalRecords;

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
} HeapFileIterator;

/**
 * @brief PageHeader at the start of each data block, keeping a record count and capacity (BF_BLOCK_SIZE and sizeof)
 */

typedef struct PageHeader {
    int recordCount;
    int capacity;
} PageHeader;

#endif /* HP_FILE_STRUCTS_H */
