/* z5mod - state that outlives one module load. */
#include "z5/state.h"

/* The first 32 bytes are reserved: the bump offset plus the fixed slots the
 * hook image reads (see state.h and hook.c). */
#define USED_OFFSET 0u
#define DATA_START  Z5_STATE_RESERVED

void *z5_state(void)
{
    volatile u32 *anchor = (volatile u32 *)Z5_ANCHOR;
    u32 p = anchor[0];
    /* The anchor starts as RAM garbage: trust it only with its check word. */
    if (p >= 0xC1800000u && p < 0xC8700000u && anchor[1] == ~p) return (void *)p;

    u8 *block = (u8 *)z5_alloc(Z5_STATE_SIZE, 0);
    if (!block) return 0;
    for (u32 i = 0; i < Z5_STATE_SIZE; i++) block[i] = 0;
    /* A new block means a new session: the other anchor words are garbage. */
    for (u32 i = 2; i < Z5_ANCHOR_WORDS; i++) anchor[i] = 0u;
    anchor[1] = ~(u32)block;
    anchor[0] = (u32)block;
    return block;
}

void *z5_state_alloc(u32 bytes)
{
    u8 *block = (u8 *)z5_state();
    if (!block) return 0;

    u32 used = *(u32 *)(block + USED_OFFSET);
    u32 need = (bytes + 7u) & ~7u;
    if (DATA_START + used + need > Z5_STATE_SIZE) return 0;
    *(u32 *)(block + USED_OFFSET) = used + need;
    return block + DATA_START + used;
}

/* Reserved words remembering the z5_state_user() block (see state.h). */
#define USER_PTR   0x0Cu
#define USER_SIZE  0x10u

void *z5_state_user(u32 bytes)
{
    u8 *block = (u8 *)z5_state();
    if (!block) return 0;
    u32 *ptr = (u32 *)(block + USER_PTR);
    u32 *size = (u32 *)(block + USER_SIZE);
    if (*ptr && *size >= bytes) return (void *)*ptr;
    void *user = z5_state_alloc(bytes);
    if (!user) return 0;
    *ptr = (u32)user;
    *size = bytes;
    return user;
}
