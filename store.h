#ifndef STORE_H_INCLUDED
#define STORE_H_INCLUDED

#include <stdio.h>

#define MAX_ID_LEN 16       /* 1-15 chars + '\0' */
#define MAX_NAME_LEN 32     /* 1-31 chars + '\0' */
#define MAX_PRODUCTS 100
#define MAX_CARTS 10

/* 單一進貨批次節點（每個商品各自維護一條 FIFO 鏈結串列） */
typedef struct Batch {
    int batch_id;           /* 全系統遞增的批次編號（1 起算） */
    int qty;                /* 該批次剩餘數量 */
    int unit_cost;          /* 該批次單位成本 */
    struct Batch *next;     /* 指向下一個（較新的）批次 */
} Batch;

/* 單一商品節點（商品主檔鏈結串列的一個節點） */
typedef struct Product {
    char pid[MAX_ID_LEN];           /* 商品 ID */
    char name[MAX_NAME_LEN];        /* 商品名稱（含空白與 '\0'） */
    int price;                      /* 售價；若尚未定價則為 -1 */
    int has_price;                  /* 1 表示已定價，0 表示尚未定價 */
    Batch *batch_head;              /* 最舊批次（FIFO 出貨起點） */
    Batch *batch_tail;              /* 最新批次（進貨接續終點） */
    struct Product *next;           /* 指向下一個商品節點 */
} Product;

/* 促銷活動設定 */
typedef struct {
    int active;                     /* 0：無促銷；1：有促銷 */
    char pid_a[MAX_ID_LEN];         /* 條件商品 A 的 ID */
    int min_qty_a;                  /* A 需達到的最少數量 N */
    char pid_b[MAX_ID_LEN];         /* 折扣商品 B 的 ID */
    int discount_pct;               /* 折扣百分比 P（如 80 代表 80%） */
} Promo;

/* 購物車內的單一商品項目 */
typedef struct {
    char pid[MAX_ID_LEN];           /* 商品 ID */
    int qty;                        /* 購物車內該商品數量 */
} CartItem;

/* 單一購物車 */
typedef struct {
    int is_open;                    /* 1：開啟中；0：已關閉或未使用 */
    char cid[MAX_ID_LEN];           /* 購物車 ID */
    CartItem items[MAX_PRODUCTS];   /* 車內商品清單 */
    int item_count;                 /* 車內不同商品的種類數 */
} Cart;

/* 整個商店系統狀態 */
typedef struct {
    Product *prod_head;             /* 商品鏈結串列起點 */
    int product_count;              /* 目前商品總數（最多 100） */
    int next_batch_id;              /* 下一個進貨批次編號（預設從 1 開始） */
    Promo promo;                    /* 當前促銷設定 */
    Cart carts[MAX_CARTS];          /* 購物車陣列（最多 10 個同時開啟） */
    int revenue;                    /* 累積營收 */
    int cogs;                       /* 累積銷貨成本（一般購買） */
    int gift_cost;                  /* 累積贈品成本 */
} Store;

/* 初始化與釋放 */
void store_init(Store *s);
void store_free(Store *s);
void free_product_batches(Product *p);

/* 商品與庫存操作（store.c） */
Product *find_product(Store *s, const char *pid);
int cmd_import(Store *s, const char *filename, int *imported_batches);
int cmd_price(Store *s, const char *pid, int price);
int cmd_promo(Store *s, const char *pid_a, int n, const char *pid_b, int p);
void cmd_query(const Store *s, const char *pid);
void cmd_report(const Store *s);
int cmd_save(const Store *s, const char *filename);
int cmd_load(Store *s, const char *filename);

/* 購物車與結帳操作（cart.c） */
int cmd_cart(Store *s, const char *cid);
int cmd_add(Store *s, const char *cid, const char *pid, int qty);
void cmd_checkout(Store *s, const char *cid);

#endif
