#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bf.h"
#include "hp_file_structs.h"
#include "record.h"

#define CALL_BF(call)         \
  {                           \
    BF_ErrorCode code = call; \
    if (code != BF_OK)        \
    {                         \
      BF_PrintError(code);    \
      return 0;        \
    }                         \
  }

// How many records until block is full.
static int HP_Capacity(void) {  
  return (BF_BLOCK_SIZE - sizeof(PageHeader)) / sizeof(Record);
}

// Resets PageHeader for each new data block.
static void HP_PageHeaderInit(PageHeader* ph) {
  ph->recordCount = 0;
  ph->capacity    = HP_Capacity();
}

int HeapFile_Create(const char* fileName)
{
  return 1;
}

int HeapFile_Open(const char *fileName, int *file_handle, HeapFileHeader** header_info)
{
  return 1;
}

int HeapFile_Close(int file_handle, HeapFileHeader *hp_info)
{
  return 1;
}

int HeapFile_InsertRecord(int file_handle, HeapFileHeader *hp_info, const Record record)
{
  BF_Block *block = NULL; //pointer to BF_BLOCK
  int blocks = 0;         // counter

  BF_Block_Init(&block);

  CALL_BF(BF_GetBlockCounter(file_handle, &blocks)); // blocks == 1 -> No data block yet | blocks > 1 -> data block(s) exist.

  if (blocks == 1){ // 0 block included, so if no blocks yet
    CALL_BF(BF_AllocateBlock(file_handle, block)); //make new block at the end.

    char *data = BF_Block_GetData(block);

    //Add a pageheader at the beggining of the block
    PageHeader ph;
    HP_PageHeaderInit(&ph);
    memcpy(data, &ph, sizeof(PageHeader));

    //Setdirty & Clear cache
    BF_Block_SetDirty(block);
    CALL_BF(BF_UnpinBlock(block));    
  }

  //Fetch last data block 
  CALL_BF(BF_GetBlockCounter(file_handle, &blocks));
  int lastBlockNo = blocks - 1;                 // Last data block          
  CALL_BF(BF_GetBlock(file_handle, lastBlockNo, block));

  char *data = BF_Block_GetData(block);
  PageHeader *ph = (PageHeader*) data;          // First bytes are the pageheader

  char *activeData;

  //If last block is full, make a new one
  if (ph->recordCount >= ph->capacity) {
    CALL_BF(BF_UnpinBlock(block));              //unpin last block before making a new one

    CALL_BF(BF_AllocateBlock(file_handle, block));  //new data block
    char *dnew = BF_Block_GetData(block);

    PageHeader newph;   // new pageheader for the new block.
    HP_PageHeaderInit(&newph);  // helper
    memcpy(dnew, &newph, sizeof(PageHeader));

    BF_Block_SetDirty(block);

    activeData = dnew; // active data so we can handle it in either case.
  }else{
    activeData = data;
  }
  //Now we either have a not-full block pinned (from before the if) or a new empty block we just created.

  PageHeader *activeHeader = (PageHeader*) activeData;
  char *recStart = activeData + sizeof(PageHeader) + activeHeader -> recordCount * sizeof(Record); // calculate the exact position where the next record should be stored
  memcpy (recStart, &record, sizeof(Record));
  activeHeader->recordCount++;

  BF_Block_SetDirty(block);
  CALL_BF(BF_UnpinBlock(block));

  BF_Block_Destroy(&block); //clean

  return 1;
}


HeapFileIterator HeapFile_CreateIterator(    int file_handle, HeapFileHeader* header_info, int id)
{
  HeapFileIterator out;
  out.file_handle = file_handle;
  out.currentBlock = 1; // block 0 of the heap file is always the header
  out.indexinblock = 0;
  out.search_id = id; //getnextrecord here 
  BF_GetBlockCounter(file_handle, &out.totalBlocks);
  out.block = NULL; // we havent pinned a block Yet.
  return out;
}


int HeapFile_GetNextRecord(    HeapFileIterator* heap_iterator, Record** record)
{
    * record=NULL;

    //if no datablocks (only 0 block exists)
    if (heap_iterator->totalBlocks <=1){
      return 0; //no blocks to iterate so end HeapFile_GetNextRecord
    }

    //make sure the iterator has a BF_Block without pinning it yet
    if (heap_iterator->block == NULL) {
      BF_Block_Init(&heap_iterator->block);
    }

    char* data = NULL; 
    PageHeader* ph = NULL;

    while(1) {  //Scan data blocks one by one
      
      
      if(heap_iterator->currentBlock >= heap_iterator->totalBlocks) {
        return 0; //no blocks left so end HeapFile_GetNextRecord
      }
      if (heap_iterator->block == NULL){
        CALL_BF(BF_GetBlock(heap_iterator->file_handle, heap_iterator-> currentBlock, heap_iterator->block)); // if no block is pinned yet, pin current
      }

      data = BF_Block_GetData(heap_iterator->block); //read page header
      PageHeader* ph = (PageHeader*) data;

      if (ph->recordCount == 0){  //if block has no records, skip it.
        CALL_BF(BF_UnpinBlock(heap_iterator->block));
        heap_iterator->block = NULL;    //after unpinning the block, clear the handle.
        heap_iterator->currentBlock++;
        heap_iterator->indexinblock = 0; //reset index before moving on
        continue; //move on to the next block
      }
      if (heap_iterator->indexinblock >= ph->recordCount){  //if we used all records in the block, move to the next one
        CALL_BF(BF_UnpinBlock(heap_iterator->block));
        heap_iterator->block = NULL;
        heap_iterator->currentBlock++;
        heap_iterator->indexinblock = 0;
        continue;
      }
      //Now we must have a valid block.

      // calculate next record position in block and assign pointer (start of the block, skip page header, skip checked records)
      Record* r = (Record*)(data + sizeof(PageHeader)+ heap_iterator->indexinblock * sizeof(Record)); 

      heap_iterator->indexinblock++; //advance for next

      if(heap_iterator->search_id== -1 || r->id == heap_iterator->search_id){  // if -1 = no filter, if something else match the id.
        *record = r; //block remains pinned so the pointer is valid on the next call.
        return 1;
      }

      continue; //if theres no match keep scanning the same block
    }
    
  return 0;
}

