#pragma once

#include <Arduino.h>

enum QueueModes {
    QUEUE_DELAY_ABSOLUTE,   // delay time is from the time the message is queued
    QUEUE_DELAY_RELATIVE    // delay time is from the time the last message was popped
};

template<class DataType, int max_queue_size>
class Queue {
    public:

    DataType head_data; // a copy of the current head data, to be kept in scope

    bool queue_delay_mode = QUEUE_DELAY_ABSOLUTE;

    //DataType *queue = nullptr;    // for some reason dynamically allocating this causes crash on boot?
    DataType queue[max_queue_size];     // queue entry
    uint32_t *timeout = nullptr;        // timeout values per queued item
    uint32_t *delay_at = nullptr;       // earliest time to process each queued item

    uint32_t actual_timeout_at = 0;     // earliest time to timeout from current item
    uint32_t actual_delay_at = 0;

    int head = -1;      // read head
    int tail = -1;      // write head

    bool paused = false;    // true if queue should be held

    Queue(bool queue_delay_mode = QUEUE_DELAY_ABSOLUTE) {
        //queue     = (DataType*)calloc(max_queue_size, sizeof(DataType));  // for some reason dynamically allocating this causes crash on boot?
                                                                            // also, it seems that NOT dynamically allocating it frees up ~2k?!
        timeout   = (uint32_t*)CALLOC_FUNC(max_queue_size, sizeof(uint32_t));
        delay_at  = (uint32_t*)CALLOC_FUNC(max_queue_size, sizeof(uint32_t));

        // HUH... using extmem_calloc here instead of just calloc causes keyboard to be non-functional..?!
        //      is because extmem_calloc just uses extmem_malloc under the hood, so memory never actually gets cleared, so timeout+delay is set to garbage
        //      only in platform = teensy@4.17.0 - seems fixed in later versions https://forum.pjrc.com/index.php?threads/teensyduino-1-59-beta-2.72572/post-324473
        //                                         but we're not using that yet due to increased flash usage and just outright failure to start!
        // so... let's clear this memory manually             
        // WTFHUH..... still doesn't work even if we memset the memory here!
        //memset(timeout, 0, max_queue_size*sizeof(uint32_t));
        //memset(delay_at, 0, max_queue_size*sizeof(uint32_t));

        this->queue_delay_mode = queue_delay_mode;
    }

    // add an item to queue, with optional timeout and delay
    void push(DataType data, uint32_t timeout = 0, uint32_t delay = 0) {
        tail++;
        tail %= max_queue_size;
        memcpy(&queue[tail], &data, sizeof(DataType));

        if (queue_delay_mode==QUEUE_DELAY_ABSOLUTE) {
            this->delay_at[tail] = millis() + delay;    // record the time that we want to request this
        } else {
            this->delay_at[tail] = delay;
        }
        this->timeout[tail] = timeout;              // record the timeout to allow before pushing on
        //Serial.printf("pushed to tail %i\n", tail);
    }
    // dequeue first queued item, returning a pointer to the popped item or nullptr if queue is empty
    DataType *pop() {
        if (this->isEmpty()) // nothing to do 
            return nullptr;
        head++;
        head %= max_queue_size;
        memcpy(&head_data, &queue[head], sizeof(DataType));
        //Serial.printf("popped from head %i: %02x,%02x\n", head, head_data.pp, head_data.cc);
        this->actual_timeout_at = millis() + timeout[head]; // record time that item was popped, so we can timeout if still paused when that happens
        if (queue_delay_mode==QUEUE_DELAY_RELATIVE && ((head+1)%max_queue_size) != tail)
            this->actual_delay_at = millis() + delay_at[(head+1)%max_queue_size];
        else
            this->actual_delay_at = 0;
        // todo: set the paused flag here based on whether a timeout was requested, rather than requiring the calling code to handle this?

        return &head_data;
    }

    bool isEmpty() {
        return head==tail;
    }

    // is ready to deliver a value (ie queue not empty and not waiting on a delay; also checks+clears timeout flag if necessary)
    bool isReady() {
        if (this->isEmpty())            
            // not ready if nothing queued!
            return false;
        // use next=(head+1)%size to index the front item; head itself is the last *popped* index
        // (when head==-1 initially, (head+1)%size == 0, which is correct)
        int next = (head + 1) % max_queue_size;
        if ( (queue_delay_mode==QUEUE_DELAY_ABSOLUTE && delay_at[next] > millis()) || 
             (queue_delay_mode==QUEUE_DELAY_RELATIVE && this->actual_delay_at > millis())
        )
            // don't send message if we haven't reached its delay time yet
            return false;
        if (this->paused && timeout[next]!=0 && actual_timeout_at<=millis()) {  
            // break out of paused state if timeout has been reached
            Debug_printf("\tqueue timed out (%i vs %i)\n", actual_timeout_at, millis());
            this->paused = false;
        }
        return !paused;
        //return this->paused || this->isEmpty();
    }
    // set the pause override flag
    void setPaused(bool state) {
        this->paused = state;
    }

};