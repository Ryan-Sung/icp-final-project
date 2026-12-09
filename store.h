#ifndef STORE_H
#define STORE_H

/*
 * store.h - core data of the store: products, their FIFO batches,
 * the promotion and the accumulated totals, plus the commands that
 * work on them (IMPORT, PRICE, PROMO, QUERY, REPORT).
 */

#include <stddef.h>

#define ID_LEN    16    /* product / cart ID: 1-15 chars + '\0' */
#define NAME_LEN  32    /* product name: 1-31 chars + '\0' */
#define LINE_BUF  1024  /* lines are at most 128 chars; extra room is safe */
#define NO_PRICE  (-1)  /* price of a product that has no price yet */

/* One stock batch. Batches of a product form a FIFO queue. */
typedef struct Batch {
    int id;              /* global batch ID */
    int qty;             /* quantity still left in this batch (> 0) */
    int cost;            /* unit cost */
    struct Batch *next;  /* next (newer) batch */
} Batch;

/* One product. Products form a linked list sorted by ID (ASCII order). */
typedef struct Product {
    char id[ID_LEN];
    char name[NAME_LEN];   /* kept exactly as given, spaces included */
    int price;             /* NO_PRICE if not set */
    Batch *head;           /* oldest batch: taken first */
    Batch *tail;           /* newest batch: new imports go here */
    struct Product *next;
} Product;

/* The current promotion: when a cart has at least n of A, B costs percent% */
typedef struct {
    int active;            /* 0 = no promotion */
    char a[ID_LEN];
    int n;
    char b[ID_LEN];
    int percent;
} Promo;

/* Everything that SAVE writes and LOAD replaces (carts are not part of it). */
typedef struct {
    Product *products;     /* sorted by ID */
    Promo promo;
    long long revenue;     /* accumulated TOTAL of all checkouts */
    long long cogs;        /* accumulated COST of goods sold */
    long long gift_cost;   /* accumulated cost of gifts */
    int next_batch;        /* ID the next imported batch will get */
} Store;

/* ---- helpers ---- */
void *xmalloc(size_t size);
void strip_newline(char *s);
void copy_text(char *dst, const char *src, size_t size);

/* ---- store and product lists ---- */
void store_init(Store *s);
void store_free(Store *s);
Product *store_find(const Store *s, const char *id);
Product *store_add_product(Store *s, const char *id, const char *name);

void product_append_batch(Product *p, int batch_id, int qty, int cost);
int product_stock(const Product *p);
long long product_value(const Product *p);
long long product_take(Product *p, int qty);

/* ---- commands ---- */
void cmd_import(Store *s, const char *file);
void cmd_price(Store *s, const char *pid, int price);
void cmd_promo(Store *s, const char *a, int n, const char *b, int percent);
void cmd_query(const Store *s, const char *pid);
void cmd_report(const Store *s);

#endif
