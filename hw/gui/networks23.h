#ifndef NXBOOT_NETWORKS23_H
#define NXBOOT_NETWORKS23_H
#define NETWORKS23_MAX 5
/* A UI snapshot carries sanitized names, never passwords, keys or AP IDs. */
typedef struct {
    char names[NETWORKS23_MAX][33];
    unsigned char generation[16];
} networks23_t;
int list_saved23(networks23_t *view);
int change_saved23(const networks23_t *view,int slot,int forget);
#endif
