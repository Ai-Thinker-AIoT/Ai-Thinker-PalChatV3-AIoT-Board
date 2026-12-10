/********************************** (C) COPYRIGHT *******************************
* File Name          : ir_ac_db.h
* Description        : Full AC IR code index table (from HXD039B2 brand list xlsx).
*******************************************************************************/
#ifndef __IR_AC_DB_H
#define __IR_AC_DB_H

#include <stdint.h>

typedef struct
{
    const char     *name;
    const uint16_t *codes;
    uint16_t        count;
} ir_ac_brand_t;

extern const ir_ac_brand_t ir_ac_brands[];
extern const uint16_t      ir_ac_brand_count;

#endif /* __IR_AC_DB_H */
