#include "src/rtklib.h"
#include <stdio.h>

int main() {
    printf("sizeof(raw_t)  = %zu (0x%zx)\n", sizeof(raw_t), sizeof(raw_t));
    printf("sizeof(rtcm_t) = %zu (0x%zx)\n", sizeof(rtcm_t), sizeof(rtcm_t));
    printf("sizeof(stream_t) = %zu (0x%zx)\n", sizeof(stream_t), sizeof(stream_t));
    printf("0x21f0 = %d bytes\n", 0x21f0);
    return 0;
}
