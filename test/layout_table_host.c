/* In bảng 0x0A40 đọc qua splc_lt_read/splc_lt_write, để Python so từng thanh ghi. */
#include <stdio.h>
#include "splc_layout_table.h"

int main(void)
{
    splc_lt_t t;
    uint16_t v = 0;
    splc_lt_init(&t);

    printf("INIT");                                   /* thanh ghi chọn khi chưa ghi lần nào */
    printf(" %d %u\n", splc_lt_read(&t, SPLC_LT_SEL_ADDR, &v), v);

    printf("HDR");
    for (unsigned a = SPLC_LT_HDR_ADDR; a < SPLC_LT_SEL_ADDR; a++) {
        printf(" %d", splc_lt_read(&t, (uint16_t)a, &v) ? (int)v : -1);
    }
    printf("\n");

    for (unsigned i = 0; i < SPLC_BLOCK_KIND_COUNT; i++) {
        int rc = (int)splc_lt_write(&t, SPLC_LT_SEL_ADDR, (uint16_t)i);
        printf("ENT %u %d", i, rc);
        for (unsigned a = SPLC_LT_SEL_ADDR; a <= SPLC_LT_LAST_ADDR; a++) {
            printf(" %d", splc_lt_read(&t, (uint16_t)a, &v) ? (int)v : -1);
        }
        printf("\n");
    }

    /* sau vòng trên sel = mục cuối */
    printf("BADIDX %d", (int)splc_lt_write(&t, SPLC_LT_SEL_ADDR, (uint16_t)SPLC_BLOCK_KIND_COUNT));
    splc_lt_read(&t, SPLC_LT_SEL_ADDR, &v);
    printf(" %u\n", v);                               /* sel phải giữ nguyên = mục cuối */
    printf("BADIDX_MAX %d\n", (int)splc_lt_write(&t, SPLC_LT_SEL_ADDR, 0xFFFF));
    printf("RO %d %d %d\n", (int)splc_lt_write(&t, SPLC_LT_HDR_ADDR, 1),
           (int)splc_lt_write(&t, SPLC_LT_SEL_ADDR + 1, 1), (int)splc_lt_write(&t, 0x0A4C, 1));
    printf("OUT %d %d %d %d\n", (int)splc_lt_write(&t, 0x0A3F, 0), (int)splc_lt_write(&t, 0x0A5D, 0),
           splc_lt_read(&t, 0x0A3F, &v), splc_lt_read(&t, 0x0A5D, &v));
    printf("SIG %u\n", (unsigned)splc_lt_crc32());
    return 0;
}