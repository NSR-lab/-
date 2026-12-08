#include "store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void trim_line_end(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}
int main(void) {
    Store store;
    char line[256];

    store_init(&store);

    while (fgets(line, sizeof(line), stdin) != NULL) {
        char cmd[32];
        trim_line_end(line);
        if (line[0] == '\0') continue;

        cmd[0] = '\0';
        sscanf(line, "%31s", cmd);

        if (strcmp(cmd, "IMPORT") == 0) {
            char fname[129];
            int imported = 0;
            if (sscanf(line, "%*s %128s", fname) == 1) {
                if (cmd_import(&store, fname, &imported) != 0) {
                    printf("ERR FILE_OPEN\n");
                } else {
                    printf("OK IMPORT %d\n", imported);
                }
            }
        } else if (strcmp(cmd, "PRICE") == 0) {
            char pid[MAX_ID_LEN];
            int price = 0;
            if (sscanf(line, "%*s %15s %d", pid, &price) == 2) {
                if (cmd_price(&store, pid, price) != 0) {
                    printf("ERR NO_PRODUCT\n");
                } else {
                    printf("OK PRICE %s %d\n", pid, price);
                }
            }
        } else if (strcmp(cmd, "PROMO") == 0) {
            char a[MAX_ID_LEN], b[MAX_ID_LEN];
            int n = 0, p = 100;
            if (sscanf(line, "%*s %15s %d %15s %d", a, &n, b, &p) == 4) {
                cmd_promo(&store, a, n, b, p);
                printf("OK PROMO\n");
            }
        } else if (strcmp(cmd, "CART") == 0) {
            char cid[MAX_ID_LEN];
            if (sscanf(line, "%*s %15s", cid) == 1) {
                cmd_cart(&store, cid);
                printf("OK CART %s\n", cid);
            }
        } else if (strcmp(cmd, "ADD") == 0) {
            char cid[MAX_ID_LEN], pid[MAX_ID_LEN];
            int qty = 0;
            if (sscanf(line, "%*s %15s %15s %d", cid, pid, &qty) == 3) {
                int rc = cmd_add(&store, cid, pid, qty);
                if (rc == 1) {
                    printf("ERR NO_CART\n");
                } else if (rc == 2) {
                    printf("ERR NO_PRODUCT\n");
                } else {
                    int cidx = -1, i, total_in_cart = qty;
                    for (i = 0; i < MAX_CARTS; i++) {
                        if (store.carts[i].is_open && strcmp(store.carts[i].cid, cid) == 0) {
                            cidx = i;
                            break;
                        }
                    }
                    if (cidx >= 0) {
                        for (i = 0; i < store.carts[cidx].item_count; i++) {
                            if (strcmp(store.carts[cidx].items[i].pid, pid) == 0) {
                                total_in_cart = store.carts[cidx].items[i].qty;
                                break;
                            }
                        }
                    }
                    printf("OK ADD %s %s %d\n", cid, pid, total_in_cart);
                }
            }
        } else if (strcmp(cmd, "CHECKOUT") == 0) {
            char cid[MAX_ID_LEN];
            if (sscanf(line, "%*s %15s", cid) == 1) {
                cmd_checkout(&store, cid);
            }
        } else if (strcmp(cmd, "QUERY") == 0) {
            char pid[MAX_ID_LEN];
            if (sscanf(line, "%*s %15s", pid) == 1) {
                if (find_product(&store, pid) == NULL) {
                    printf("ERR NO_PRODUCT\n");
                } else {
                    cmd_query(&store, pid);
                }
            }
        } else if (strcmp(cmd, "REPORT") == 0) {
            cmd_report(&store);
        } else if (strcmp(cmd, "SAVE") == 0) {
            char fname[129];
            if (sscanf(line, "%*s %128s", fname) == 1) {
                if (cmd_save(&store, fname) != 0) {
                    printf("ERR FILE_OPEN\n");
                } else {
                    printf("OK SAVE\n");
                }
            }
        } else if (strcmp(cmd, "LOAD") == 0) {
            char fname[129];
            if (sscanf(line, "%*s %128s", fname) == 1) {
                if (cmd_load(&store, fname) != 0) {
                    printf("ERR FILE_OPEN\n");
                } else {
                    printf("OK LOAD\n");
                }
            }
        } else if (strcmp(cmd, "QUIT") == 0) {
            printf("BYE\n");
            break;
        }
    }
    store_free(&store);
    return 0;
}
