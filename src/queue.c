#include "queue.h"

/*uint16_t key_pop() {
    // Queue is empty
    while (kev.head == kev.tail) {
        sleep_ms(10);   // Wait for an event to be pushed
    }
    uint16_t value = kev.q[kev.tail];
    kev.tail = (kev.tail + 1) % 32;
    return value;
}*/

int key_pop(uint16_t* value) {
    // Queue is empty
    if (kev.head == kev.tail)
        return 1;
    *value = kev.q[kev.tail];
    kev.tail = (kev.tail + 1) % 32;
    return 0;
}

void key_push(uint16_t value) {
    // Queue is full, drop new keys
    if ((kev.head + 1) % 32 == kev.tail) {
        return; 
    }
    kev.q[kev.head] = value;
    kev.head = (kev.head + 1) % 32;
}