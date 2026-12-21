#ifndef NX_BATCH23_OPS_H
#define NX_BATCH23_OPS_H
/* A byte copy of a component journal pins its exact backup slot.  Version
 * alone is ambiguous after a reinstall or a previous manual rollback. */
typedef struct { u32 journal[60]; } Part23;
enum {
    PLAN23, STAGE23, INSTALL23, HAS23, CHECK_MANUAL23, CHECK_AUTO23, UNDO23
};
typedef int BatchOp23(int op, Part23 *part, const u8 *zip, u32 size, u32 version);
extern BatchOp23 nx_batch23, hk_batch23, self_batch23;
#endif
