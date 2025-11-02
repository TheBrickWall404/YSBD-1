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

// Resets PageHeader for each new data block.
static void HP_PageHeaderInit(PageHeader* ph) {
  ph->recordCount = 0;
}

int HeapFile_Create(char *fileName){
  int fd;
  BF_Block *block;
  BF_Block_Init(&block);
  //creates the file
  CALL_BF(BF_CreateFile(fileName));
  CALL_BF(BF_OpenFile(fileName, &fd));
  CALL_BF(BF_AllocateBlock(fd, block));              // block 0

  void* data = BF_Block_GetData(block);
  HeapFileHeader hdr;
  memset(&hdr, 0, sizeof hdr);  
  //initializes all data
  hdr.totalRecords = 0;
  hdr.finalblock = 0;                                // no data blocks yet
  hdr.capacity = (BF_BLOCK_SIZE -(int)sizeof(PageHeader)) / (int)sizeof(Record);

  memcpy(data, &hdr, sizeof hdr);
  BF_Block_SetDirty(block);                           // changed memory
  CALL_BF(BF_UnpinBlock(block));
  BF_Block_Destroy(&block);

  CALL_BF(BF_CloseFile(fd)); //closes file
  return 1;
}

int HeapFile_Open(char *fileName, int *file_handle, HeapFileHeader **header_info){
  BF_Block* block; 
  BF_Block_Init(&block);

  CALL_BF(BF_OpenFile(fileName, file_handle)); 
  CALL_BF(BF_GetBlock(*file_handle, 0, block)); 
  
  void* data = BF_Block_GetData(block);
  HeapFileHeader* hp = (HeapFileHeader*)malloc(sizeof *hp);
  if (hp == NULL){  //if hp doesn't exist, heapfile_open failed, destroy block and return 0.
  BF_Block_Destroy(&block); 
  return 0;
  }

  memcpy(hp, data, sizeof *hp);

  CALL_BF(BF_UnpinBlock(block));
  BF_Block_Destroy(&block);
  *header_info = hp; //makes changes to pointer 

  return 1;     // safe heap copy
}

int HeapFile_Close(int file_handle, HeapFileHeader* hp_info){
  BF_Block* b; BF_Block_Init(&b);

  // Write header back to block 0
  CALL_BF(BF_GetBlock(file_handle, 0, b));
  void* data = BF_Block_GetData(b);
  if(hp_info == NULL){ //check if heap exists
    return 0;
  }
  memcpy(data, hp_info, sizeof *hp_info);
  //unpin and destroy blocks
  BF_Block_SetDirty(b);
  CALL_BF(BF_UnpinBlock(b));
  BF_Block_Destroy(&b);

  free(hp_info); //free memory
  CALL_BF(BF_CloseFile(file_handle));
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
    hp_info->finalblock = 1;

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

  char *activeData = data;

  //If last block is full, make a new one
  if (ph->recordCount >= hp_info->capacity) {
    CALL_BF(BF_UnpinBlock(block));              //unpin last block before making a new one

    CALL_BF(BF_AllocateBlock(file_handle, block));  //new data block
    char *dnew = BF_Block_GetData(block);
    hp_info->totalRecords++;
    hp_info->finalblock++;
    

    PageHeader newph;   // new pageheader for the new block.
    HP_PageHeaderInit(&newph);  // helper
    memcpy(dnew, &newph, sizeof(PageHeader));

    hp_info->finalblock++;
    

    BF_Block_SetDirty(block);

    activeData = dnew; // active data so we can handle it in either case.
  }
  //Now we either have a not-full block pinned (from before the if) or a new empty block we just created.

  PageHeader *activeHeader = (PageHeader*) activeData;
  char *recStart = activeData + sizeof(PageHeader) + activeHeader -> recordCount * sizeof(Record); // calculate the exact position where the next record should be stored
  memcpy (recStart, &record, sizeof(Record));
  activeHeader->recordCount++;

  hp_info->totalRecords++;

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
  out.search_id = id; //-1 no filter
  BF_GetBlockCounter(file_handle, &out.totalBlocks);
  BF_Block_Init(&out.block); //allocate handle once
  out.pinned = 0; 
  return out;
}


int HeapFile_GetNextRecord(    HeapFileIterator* heap_iterator, Record** record)
{
    *record=NULL;

    //if no datablocks (only 0 block exists)
    if (heap_iterator->totalBlocks <=1){
      return 0; //no blocks to iterate so end HeapFile_GetNextRecord
    }


    char* data = NULL; 
    PageHeader* ph = NULL;

    while(1) {  //Scan data blocks one by one
      
      
      if(heap_iterator->currentBlock >= heap_iterator->totalBlocks) {
        if(heap_iterator->pinned){
          CALL_BF(BF_UnpinBlock(heap_iterator->block));
          heap_iterator->pinned = 0;
        }
        return 0; //no blocks left so end HeapFile_GetNextRecord
      }
      if(heap_iterator->pinned == 0){
        CALL_BF(BF_GetBlock(heap_iterator->file_handle, heap_iterator-> currentBlock, heap_iterator->block)); // if no block is pinned yet, pin current
        heap_iterator->pinned =1;
      }

      data = BF_Block_GetData(heap_iterator->block); //read page header
      PageHeader* ph = (PageHeader*) data;

      if (ph->recordCount == 0){  //if block has no records, skip it.
        CALL_BF(BF_UnpinBlock(heap_iterator->block));
        heap_iterator->pinned = 0;    //after unpinning the block, clear the handle.
        heap_iterator->currentBlock++;
        heap_iterator->indexinblock = 0; //reset index before moving on
        continue; //move on to the next block
      }
      if (heap_iterator->indexinblock >= ph->recordCount){  //if we used all records in the block, move to the next one
        CALL_BF(BF_UnpinBlock(heap_iterator->block)); 
        heap_iterator->pinned = 0;  //reset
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

