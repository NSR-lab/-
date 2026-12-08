#include "store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int find_open_cart_index(const Store *s, const char *cid) {
    int i;
    for (i = 0; i < MAX_CARTS; i++) {
        if (s->carts[i].is_open && strcmp(s->carts[i].cid, cid) == 0) {
            return i;
        }
    }
    return -1;
}

static int find_free_cart_slot(const Store *s) {
    int i;
    for (i = 0; i < MAX_CARTS; i++) {
        if (!s->carts[i].is_open) {
            return i;
        }
    }
    return -1;
}

static int get_product_total_stock(const Product *p) {
    int total = 0;
    const Batch *b = p->batch_head;
    while (b != NULL) {
        total += b->qty;
        b = b->next;
    }
    return total;
}

/* 依 FIFO 從最舊批次扣除 needed 數量，回傳扣除的總成本 */
static int consume_fifo_stock(Product *p, int needed) {
    int cost = 0;
    int rem = needed;

    while (rem > 0 && p->batch_head != NULL) {
        Batch *b = p->batch_head;
        if (b->qty <= rem) {
            cost += b->qty * b->unit_cost;
            rem -= b->qty;
            p->batch_head = b->next;
            if (p->batch_head == NULL) {
                p->batch_tail = NULL;
            }
            free(b);
        } else {
            cost += rem * b->unit_cost;
            b->qty -= rem;
            rem = 0;
        }
    }
    return cost;
}

int cmd_cart(Store *s, const char *cid) {
    int slot = find_free_cart_slot(s);
    if (slot < 0) return -1;

    s->carts[slot].is_open = 1;
    strncpy(s->carts[slot].cid, cid, MAX_ID_LEN - 1);
    s->carts[slot].cid[MAX_ID_LEN - 1] = '\0';
    s->carts[slot].item_count = 0;
    return 0;
}

int cmd_add(Store *s, const char *cid, const char *pid, int qty) {
    int cidx = find_open_cart_index(s, cid);
    Cart *c;
    int i;

    if (cidx < 0) {
        return 1; /* ERR NO_CART */
    }
    if (find_product(s, pid) == NULL) {
        return 2; /* ERR NO_PRODUCT */
    }

    c = &s->carts[cidx];
    for (i = 0; i < c->item_count; i++) {
        if (strcmp(c->items[i].pid, pid) == 0) {
            c->items[i].qty += qty;
            return 0;
        }
    }

    if (c->item_count < MAX_PRODUCTS) {
        strncpy(c->items[c->item_count].pid, pid, MAX_ID_LEN - 1);
        c->items[c->item_count].pid[MAX_ID_LEN - 1] = '\0';
        c->items[c->item_count].qty = qty;
        c->item_count++;
    }
    return 0;
}

static int cmp_cart_items_by_pid(const void *a, const void *b) {
    const CartItem *ia = (const CartItem *)a;
    const CartItem *ib = (const CartItem *)b;
    return strcmp(ia->pid, ib->pid);
}

void cmd_checkout(Store *s, const char *cid) {
    int cidx = find_open_cart_index(s, cid);
    Cart *c;
    CartItem sorted_items[MAX_PRODUCTS];
    int n_items;
    int i;
    int qty_a = 0;
    int promo_applies = 0;
    int total = 0;
    int cost = 0;
    int gift_count;
    int gifts_given = 0;
    int gift_cost_sum = 0;
    int profit;

    /* 贈品紀錄陣列（最多 1,000,000 理論上限，這裡動態或安全配置） */
    char (*gift_pids)[MAX_ID_LEN] = NULL;
    int *gift_costs = NULL;

    if (cidx < 0) {
        printf("ERR NO_CART\n");
        return;
    }

    c = &s->carts[cidx];
    n_items = c->item_count;
    for (i = 0; i < n_items; i++) {
        sorted_items[i] = c->items[i];
    }
    qsort(sorted_items, (size_t)n_items, sizeof(CartItem), cmp_cart_items_by_pid);

    /* 1. 依商品 ID 順序檢查是否有價格與足夠庫存 */
    for (i = 0; i < n_items; i++) {
        Product *p = find_product(s, sorted_items[i].pid);
        if (p == NULL || !p->has_price) {
            printf("ERR NO_PRICE\n");
            c->is_open = 0;
            c->item_count = 0;
            return;
        }
        if (get_product_total_stock(p) < sorted_items[i].qty) {
            printf("ERR INSUFFICIENT %s\n", sorted_items[i].pid);
            c->is_open = 0;
            c->item_count = 0;
            return;
        }
    }

    /* 統計促銷條件商品 A 的數量 */
    if (s->promo.active) {
        for (i = 0; i < n_items; i++) {
            if (strcmp(sorted_items[i].pid, s->promo.pid_a) == 0) {
                qty_a = sorted_items[i].qty;
                break;
            }
        }
        if (qty_a >= s->promo.min_qty_a) {
            promo_applies = 1;
        }
    }

    /* 2 & 3. 計算小計、TOTAL，並依 FIFO 扣庫存與計算 COST */
    printf("RECEIPT %s\n", c->cid);
    for (i = 0; i < n_items; i++) {
        Product *p = find_product(s, sorted_items[i].pid);
        int q = sorted_items[i].qty;
        int pct = (promo_applies && strcmp(p->pid, s->promo.pid_b) == 0)
                      ? s->promo.discount_pct
                      : 100;
        int subtotal = (p->price * q * pct + 50) / 100;
        int item_cost = consume_fifo_stock(p, q);

        total += subtotal;
        cost += item_cost;

        if (pct != 100) {
            printf("  %s x%d @%d *%d%% = %d\n", p->pid, q, p->price, pct, subtotal);
        } else {
            printf("  %s x%d @%d = %d\n", p->pid, q, p->price, subtotal);
        }
    }

    printf("TOTAL %d\n", total);
    printf("COST %d\n", cost);

    /* 4. 發放贈品：每滿 1,000 元送 1 件 */
    gift_count = total / 1000;
    if (gift_count > 0) {
        gift_pids = (char (*)[MAX_ID_LEN])malloc((size_t)gift_count * MAX_ID_LEN);
        gift_costs = (int *)malloc((size_t)gift_count * sizeof(int));
        if (gift_pids == NULL || gift_costs == NULL) exit(1);

        while (gifts_given < gift_count) {
            Product *best_p = NULL;
            int best_diff = 0;
            Product *cur = s->prod_head;

            while (cur != NULL) {
                if (cur->has_price && cur->batch_head != NULL) {
                    int diff = cur->price - cur->batch_head->unit_cost;
                    if (best_p == NULL ||
                        diff < best_diff ||
                        (diff == best_diff && strcmp(cur->pid, best_p->pid) < 0)) {
                        best_p = cur;
                        best_diff = diff;
                    }
                }
                cur = cur->next;
            }

            if (best_p == NULL) {
                break; /* 沒有可送的商品了，提前停止 */
            }

            {
                int g_cost = consume_fifo_stock(best_p, 1);
                strcpy(gift_pids[gifts_given], best_p->pid);
                gift_costs[gifts_given] = g_cost;
                gift_cost_sum += g_cost;
                gifts_given++;
            }
        }
    }

    if (gifts_given == 0) {
        printf("GIFT none\n");
    } else {
        for (i = 0; i < gifts_given; i++) {
            printf("GIFT %s @%d\n", gift_pids[i], gift_costs[i]);
        }
    }

    if (gifts_given < gift_count) {
        printf("GIFT_SHORT %d\n", gift_count - gifts_given);
    }

    free(gift_pids);
    free(gift_costs);

    /* 5. 更新累計總計與印出利潤，並關閉購物車 */
    profit = total - cost - gift_cost_sum;
    printf("PROFIT %d\n", profit);

    s->revenue += total;
    s->cogs += cost;
    s->gift_cost += gift_cost_sum;

    c->is_open = 0;
    c->item_count = 0;
}
