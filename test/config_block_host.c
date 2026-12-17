/* In bảng địa chỉ sinh ra: "tên kind_id count stride span base rsv". */
#include <stdio.h>
#include "splc_config_block.h"
#ifndef SPLC_CFG_CHAIN_START   /* chuong trinh nay in dia chi nen bat buoc */
#error "Board phai khai SPLC_CFG_CHAIN_START"
#endif

int main(void)
{
#define P(n, id, al) printf("%s %d %d %d %d %d %d\n", #n, id, (int)(SPLC_COUNT_##n), \
    (int)(SPLC_STRIDE_##n), (int)SPLC_SPAN_##n, (int)SPLC_BASE_##n, (int)(SPLC_RSV_##n));
    SPLC_BLOCK_MAPPING(P)
    printf("END %d\n", (int)SPLC_CHAIN_END);
    return 0;
}