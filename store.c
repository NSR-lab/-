#include "store.h"
#include <stdlib.h>
#include <string.h>

static void strip_newline(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

void store_init(Store *s) {
    int i;
    s->prod_head = NULL;
    s->product_count = 0;
    s->next_batch_id = 1;
    s->promo.active = 0;
    s->promo.pid_a[0] = '\0';
    s->promo.min_qty_a = 0;
    s->promo.pid_b[0] = '\0';
    s->promo.discount_pct = 100;
    for (i = 0; i < MAX_CARTS; i++) {
        s->carts[i].is_open = 0;
        s->carts[i].cid[0] = '\0';
        s->carts[i].item_count = 0;
    }
    s->revenue = 0;
    s->cogs = 0;
    s->gift_cost = 0;
}

void free_product_batches(Product *p) {
    Batch *cur;
    if (p == NULL) return;
    cur = p->batch_head;
    while (cur != NULL) {
        Batch *next = cur->next;
        free(cur);
        cur = next;
    }
    p->batch_head = NULL;
    p->batch_tail = NULL;
}

void store_free(Store *s) {
    Product *cur;
    if (s == NULL) return;
    cur = s->prod_head;
    while (cur != NULL) {
        Product *next = cur->next;
        free_product_batches(cur);
        free(cur);
        cur = next;
    }
    s->prod_head = NULL;
    s->product_count = 0;
}

Product *find_product(Store *s, const char *pid) {
    Product *cur = s->prod_head;
    while (cur != NULL) {
        if (strcmp(cur->pid, pid) == 0) {
            return cur;
        }
        cur = cur->next;
    }
    return NULL;
}

static Product *get_or_create_product(Store *s, const char *pid, const char *name) {
    Product *p = find_product(s, pid);
    Product *node, *cur, *prev;

    if (p != NULL) {
        return p;
    }

    node = (Product *)malloc(sizeof(Product));
    if (node == NULL) exit(1);

    strncpy(node->pid, pid, MAX_ID_LEN - 1);
    node->pid[MAX_ID_LEN - 1] = '\0';

    if (name != NULL) {
        strncpy(node->name, name, MAX_NAME_LEN - 1);
        node->name[MAX_NAME_LEN - 1] = '\0';
    } else {
        node->name[0] = '\0';
    }

    node->price = -1;
    node->has_price = 0;
    node->batch_head = NULL;
    node->batch_tail = NULL;
    node->next = NULL;

    /* 依 pid 的 ASCII 順序插入商品鏈結串列 */
    prev = NULL;
    cur = s->prod_head;
    while (cur != NULL && strcmp(cur->pid, node->pid) < 0) {
        prev = cur;
        cur = cur->next;
    }

    if (prev == NULL) {
        node->next = s->prod_head;
        s->prod_head = node;
    } else {
        node->next = cur;
        prev->next = node;
    }

    s->product_count++;
    return node;
}

static void append_batch_with_id(Product *p, int batch_id, int qty, int unit_cost) {
    Batch *b = (Batch *)malloc(sizeof(Batch));
    if (b == NULL) exit(1);

    b->batch_id = batch_id;
    b->qty = qty;
    b->unit_cost = unit_cost;
    b->next = NULL;

    if (p->batch_tail == NULL) {
        p->batch_head = b;
    } else {
        p->batch_tail->next = b;
    }
    p->batch_tail = b;
}

int cmd_import(Store *s, const char *filename, int *imported_batches) {
    FILE *fp = fopen(filename, "r");
    char line[256];
    int count = 0;

    if (fp == NULL) {
        return -1;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *sep1, *sep2, *sep3;
        char pid[MAX_ID_LEN];
        char name[MAX_NAME_LEN];
        int qty = 0, cost = 0;
        size_t pid_len, name_len;
        Product *p;

        strip_newline(line);
        if (line[0] == '\0') continue;

        sep1 = strstr(line, "###");
        if (sep1 == NULL) continue;
        sep2 = strstr(sep1 + 3, "@@@");
        if (sep2 == NULL) continue;
        sep3 = strstr(sep2 + 3, "&&&");
        if (sep3 == NULL) continue;

        pid_len = (size_t)(sep1 - line);
        if (pid_len >= MAX_ID_LEN) pid_len = MAX_ID_LEN - 1;
        memcpy(pid, line, pid_len);
        pid[pid_len] = '\0';

        name_len = (size_t)(sep2 - (sep1 + 3));
        if (name_len >= MAX_NAME_LEN) name_len = MAX_NAME_LEN - 1;
        memcpy(name, sep1 + 3, name_len);
        name[name_len] = '\0';

        qty = atoi(sep2 + 3);
        cost = atoi(sep3 + 3);

        p = get_or_create_product(s, pid, name);
        append_batch_with_id(p, s->next_batch_id, qty, cost);
        s->next_batch_id++;
        count++;
    }

    fclose(fp);
    *imported_batches = count;
    return 0;
}

int cmd_price(Store *s, const char *pid, int price) {
    Product *p = find_product(s, pid);
    if (p == NULL) {
        return -1;
    }
    p->price = price;
    p->has_price = 1;
    return 0;
}

int cmd_promo(Store *s, const char *pid_a, int n, const char *pid_b, int p) {
    s->promo.active = 1;
    strncpy(s->promo.pid_a, pid_a, MAX_ID_LEN - 1);
    s->promo.pid_a[MAX_ID_LEN - 1] = '\0';
    s->promo.min_qty_a = n;
    strncpy(s->promo.pid_b, pid_b, MAX_ID_LEN - 1);
    s->promo.pid_b[MAX_ID_LEN - 1] = '\0';
    s->promo.discount_pct = p;
    return 0;
}

void cmd_query(const Store *s, const char *pid) {
    const Product *p = s->prod_head;
    const Batch *b;
    int total_stock = 0;

    while (p != NULL && strcmp(p->pid, pid) != 0) {
        p = p->next;
    }
    if (p == NULL) return;

    b = p->batch_head;
    while (b != NULL) {
        total_stock += b->qty;
        b = b->next;
    }

    if (p->has_price) {
        printf("QUERY %s %s price=%d stock=%d\n", p->pid, p->name, p->price, total_stock);
    } else {
        printf("QUERY %s %s price=none stock=%d\n", p->pid, p->name, total_stock);
    }

    b = p->batch_head;
    while (b != NULL) {
        printf("  #%d qty=%d cost=%d\n", b->batch_id, b->qty, b->unit_cost);
        b = b->next;
    }
}

void cmd_report(const Store *s) {
    const Product *p = s->prod_head;
    int profit = s->revenue - s->cogs - s->gift_cost;

    printf("REPORT\n");
    while (p != NULL) {
        const Batch *b = p->batch_head;
        int stock = 0;
        int value = 0;
        while (b != NULL) {
            stock += b->qty;
            value += b->qty * b->unit_cost;
            b = b->next;
        }
        if (stock > 0) {
            printf("  %s stock=%d value=%d\n", p->pid, stock, value);
        }
        p = p->next;
    }

    printf("REVENUE %d\n", s->revenue);
    printf("COGS %d\n", s->cogs);
    printf("GIFTCOST %d\n", s->gift_cost);
    printf("PROFIT %d\n", profit);
}

int cmd_save(const Store *s, const char *filename) {
    FILE *fp = fopen(filename, "w");
    const Product *p;
    int batch_count = 0;

    if (fp == NULL) {
        return -1;
    }

    fprintf(fp, "NEXT_BATCH %d\n", s->next_batch_id);
    fprintf(fp, "PRODUCTS %d\n", s->product_count);

    p = s->prod_head;
    while (p != NULL) {
        int saved_price = p->has_price ? p->price : -1;
        fprintf(fp, "%s %d\n", p->pid, saved_price);
        fprintf(fp, "%s\n", p->name);
        p = p->next;
    }

    if (s->promo.active) {
        fprintf(fp, "PROMO 1\n");
        fprintf(fp, "%s %d %s %d\n",
                s->promo.pid_a, s->promo.min_qty_a,
                s->promo.pid_b, s->promo.discount_pct);
    } else {
        fprintf(fp, "PROMO 0\n");
    }

    fprintf(fp, "TOTALS %d %d %d\n", s->revenue, s->cogs, s->gift_cost);

    p = s->prod_head;
    while (p != NULL) {
        const Batch *b = p->batch_head;
        while (b != NULL) {
            if (b->qty > 0) batch_count++;
            b = b->next;
        }
        p = p->next;
    }

    fprintf(fp, "BATCHES %d\n", batch_count);
    p = s->prod_head;
    while (p != NULL) {
        const Batch *b = p->batch_head;
        while (b != NULL) {
            if (b->qty > 0) {
                fprintf(fp, "%s %d %d %d\n", p->pid, b->batch_id, b->qty, b->unit_cost);
            }
            b = b->next;
        }
        p = p->next;
    }

    fclose(fp);
    return 0;
}

int cmd_load(Store *s, const char *filename) {
    FILE *fp = fopen(filename, "r");
    Store temp;
    char line[256];
    int prod_count = 0, promo_count = 0, batch_count = 0;
    int i;

    if (fp == NULL) {
        return -1;
    }

    store_init(&temp);

    if (fgets(line, sizeof(line), fp) != NULL) {
        strip_newline(line);
        sscanf(line, "NEXT_BATCH %d", &temp.next_batch_id);
    }

    if (fgets(line, sizeof(line), fp) != NULL) {
        strip_newline(line);
        sscanf(line, "PRODUCTS %d", &prod_count);
    }

    for (i = 0; i < prod_count; i++) {
        char pid[MAX_ID_LEN];
        char name[MAX_NAME_LEN];
        int price_val = -1;
        Product *p;

        if (fgets(line, sizeof(line), fp) == NULL) break;
        strip_newline(line);
        sscanf(line, "%15s %d", pid, &price_val);

        if (fgets(line, sizeof(line), fp) == NULL) break;
        strip_newline(line);
        strncpy(name, line, MAX_NAME_LEN - 1);
        name[MAX_NAME_LEN - 1] = '\0';

        p = get_or_create_product(&temp, pid, name);
        if (price_val >= 0) {
            p->price = price_val;
            p->has_price = 1;
        } else {
            p->price = -1;
            p->has_price = 0;
        }
    }

    if (fgets(line, sizeof(line), fp) != NULL) {
        strip_newline(line);
        sscanf(line, "PROMO %d", &promo_count);
    }

    if (promo_count == 1 && fgets(line, sizeof(line), fp) != NULL) {
        char a[MAX_ID_LEN], b[MAX_ID_LEN];
        int n = 0, pct = 100;
        strip_newline(line);
        if (sscanf(line, "%15s %d %15s %d", a, &n, b, &pct) == 4) {
            temp.promo.active = 1;
            strcpy(temp.promo.pid_a, a);
            temp.promo.min_qty_a = n;
            strcpy(temp.promo.pid_b, b);
            temp.promo.discount_pct = pct;
        }
    }

    if (fgets(line, sizeof(line), fp) != NULL) {
        strip_newline(line);
        sscanf(line, "TOTALS %d %d %d", &temp.revenue, &temp.cogs, &temp.gift_cost);
    }

    if (fgets(line, sizeof(line), fp) != NULL) {
        strip_newline(line);
        sscanf(line, "BATCHES %d", &batch_count);
    }

    for (i = 0; i < batch_count; i++) {
        char pid[MAX_ID_LEN];
        int bid = 0, qty = 0, cost = 0;
        Product *p;

        if (fgets(line, sizeof(line), fp) == NULL) break;
        strip_newline(line);
        if (sscanf(line, "%15s %d %d %d", pid, &bid, &qty, &cost) == 4) {
            p = find_product(&temp, pid);
            if (p != NULL && qty > 0) {
                append_batch_with_id(p, bid, qty, cost);
            }
        }
    }

    fclose(fp);

    /* 全部成功讀取後才替換原資料並釋放舊記憶體 */
    store_free(s);
    *s = temp;
    return 0;
}
