/*
 * store.c - products, FIFO batches, promotion and totals.
 * Commands: IMPORT, PRICE, PROMO, QUERY, REPORT.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "store.h"

/* ================= helpers ================= */

void *xmalloc(size_t size)
{
    void *p = malloc(size);
    if (p == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

/* Remove a trailing "\n" or "\r\n"; spaces are kept. */
void strip_newline(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r'))
        s[--n] = '\0';
}

/* Copy at most size-1 chars and always end with '\0'. */
void copy_text(char *dst, const char *src, size_t size)
{
    strncpy(dst, src, size - 1);
    dst[size - 1] = '\0';
}

/* ================= store ================= */

void store_init(Store *s)
{
    s->products = NULL;
    s->promo.active = 0;
    s->revenue = 0;
    s->cogs = 0;
    s->gift_cost = 0;
    s->next_batch = 1;
}

/* Remove and free the oldest batch of a product. */
static void product_remove_head(Product *p)
{
    Batch *b = p->head;
    if (b == NULL)
        return;
    p->head = b->next;
    if (p->head == NULL)
        p->tail = NULL;          /* it was the only batch */
    free(b);
}

/* Free all batches of all products, then the products. */
void store_free(Store *s)
{
    Product *p = s->products;
    while (p != NULL) {
        Product *next = p->next;
        while (p->head != NULL)
            product_remove_head(p);
        free(p);
        p = next;
    }
    store_init(s);
}

Product *store_find(const Store *s, const char *id)
{
    Product *p;
    for (p = s->products; p != NULL; p = p->next) {
        int c = strcmp(p->id, id);
        if (c == 0)
            return p;
        if (c > 0)
            break;               /* list is sorted: id is not there */
    }
    return NULL;
}

/* Return the product with this ID, creating it (no price, no stock) in
 * sorted position if it does not exist yet. */
Product *store_add_product(Store *s, const char *id, const char *name)
{
    Product **pp = &s->products;
    Product *p;

    while (*pp != NULL && strcmp((*pp)->id, id) < 0)
        pp = &(*pp)->next;
    if (*pp != NULL && strcmp((*pp)->id, id) == 0)
        return *pp;

    p = xmalloc(sizeof *p);
    copy_text(p->id, id, ID_LEN);
    copy_text(p->name, name, NAME_LEN);
    p->price = NO_PRICE;
    p->head = NULL;
    p->tail = NULL;
    p->next = *pp;
    *pp = p;
    return p;
}

/* ================= batches ================= */

/* Add a batch at the end (newest) of the product's FIFO queue. */
void product_append_batch(Product *p, int batch_id, int qty, int cost)
{
    Batch *b = xmalloc(sizeof *b);
    b->id = batch_id;
    b->qty = qty;
    b->cost = cost;
    b->next = NULL;
    if (p->tail == NULL)
        p->head = b;
    else
        p->tail->next = b;
    p->tail = b;
}

int product_stock(const Product *p)
{
    const Batch *b;
    int total = 0;
    for (b = p->head; b != NULL; b = b->next)
        total += b->qty;
    return total;
}

long long product_value(const Product *p)
{
    const Batch *b;
    long long total = 0;
    for (b = p->head; b != NULL; b = b->next)
        total += (long long)b->qty * b->cost;
    return total;
}

/* Take qty units by FIFO; used-up batches are freed at once.
 * Returns the cost of the units taken. The caller checks the stock first. */
long long product_take(Product *p, int qty)
{
    long long cost = 0;
    while (qty > 0 && p->head != NULL) {
        Batch *b = p->head;
        int take = b->qty < qty ? b->qty : qty;
        cost += (long long)take * b->cost;
        b->qty -= take;
        qty -= take;
        if (b->qty == 0)
            product_remove_head(p);
    }
    return cost;
}

/* ================= IMPORT ================= */

/* A parsed stock-file line, kept until the whole file has been read. */
typedef struct Pending {
    char pid[ID_LEN];
    char name[NAME_LEN];
    int qty;
    int cost;
    struct Pending *next;
} Pending;

/* Split "<pid>###<name>@@@<qty>&&&<unit_cost>". Returns 1 on success. */
static int parse_stock_line(const char *line, Pending *out)
{
    const char *s1 = strstr(line, "###");
    const char *s2, *s3;
    size_t id_len, name_len;

    if (s1 == NULL)
        return 0;
    s2 = strstr(s1 + 3, "@@@");
    if (s2 == NULL)
        return 0;
    s3 = strstr(s2 + 3, "&&&");
    if (s3 == NULL)
        return 0;

    id_len = (size_t)(s1 - line);
    name_len = (size_t)(s2 - (s1 + 3));
    if (id_len == 0 || id_len >= ID_LEN || name_len == 0 || name_len >= NAME_LEN)
        return 0;

    memcpy(out->pid, line, id_len);
    out->pid[id_len] = '\0';
    memcpy(out->name, s1 + 3, name_len);    /* spaces kept exactly */
    out->name[name_len] = '\0';
    if (sscanf(s2 + 3, "%d", &out->qty) != 1)
        return 0;
    if (sscanf(s3 + 3, "%d", &out->cost) != 1)
        return 0;
    return 1;
}

static void free_pending(Pending *list)
{
    while (list != NULL) {
        Pending *next = list->next;
        free(list);
        list = next;
    }
}

/* The file is read completely before anything changes, so a read error
 * leaves the store untouched. */
void cmd_import(Store *s, const char *file)
{
    FILE *fp = fopen(file, "r");
    char line[LINE_BUF];
    Pending *head = NULL, *tail = NULL, *pd;
    int count = 0;

    if (fp == NULL) {
        printf("ERR FILE_OPEN\n");
        return;
    }
    while (fgets(line, sizeof line, fp) != NULL) {
        Pending tmp;
        strip_newline(line);
        if (line[0] == '\0' || !parse_stock_line(line, &tmp))
            continue;
        pd = xmalloc(sizeof *pd);
        *pd = tmp;
        pd->next = NULL;
        if (tail == NULL)
            head = pd;
        else
            tail->next = pd;
        tail = pd;
    }
    if (ferror(fp)) {
        fclose(fp);
        free_pending(head);
        printf("ERR FILE_OPEN\n");
        return;
    }
    fclose(fp);

    for (pd = head; pd != NULL; pd = pd->next) {
        Product *p = store_add_product(s, pd->pid, pd->name);
        product_append_batch(p, s->next_batch++, pd->qty, pd->cost);
        count++;
    }
    free_pending(head);
    printf("OK IMPORT %d\n", count);
}

/* ================= PRICE / PROMO ================= */

void cmd_price(Store *s, const char *pid, int price)
{
    Product *p = store_find(s, pid);
    if (p == NULL) {
        printf("ERR NO_PRODUCT\n");
        return;
    }
    p->price = price;
    printf("OK PRICE %s %d\n", p->id, price);
}

void cmd_promo(Store *s, const char *a, int n, const char *b, int percent)
{
    s->promo.active = 1;
    copy_text(s->promo.a, a, ID_LEN);
    s->promo.n = n;
    copy_text(s->promo.b, b, ID_LEN);
    s->promo.percent = percent;
    printf("OK PROMO\n");
}

/* ================= QUERY / REPORT ================= */

void cmd_query(const Store *s, const char *pid)
{
    const Product *p = store_find(s, pid);
    const Batch *b;

    if (p == NULL) {
        printf("ERR NO_PRODUCT\n");
        return;
    }
    printf("QUERY %s %s price=", p->id, p->name);
    if (p->price == NO_PRICE)
        printf("none");
    else
        printf("%d", p->price);
    printf(" stock=%d\n", product_stock(p));
    for (b = p->head; b != NULL; b = b->next)
        printf("  #%d qty=%d cost=%d\n", b->id, b->qty, b->cost);
}

void cmd_report(const Store *s)
{
    const Product *p;

    printf("REPORT\n");
    for (p = s->products; p != NULL; p = p->next) {
        int stock = product_stock(p);
        if (stock > 0)
            printf("  %s stock=%d value=%lld\n", p->id, stock, product_value(p));
    }
    printf("REVENUE %lld\n", s->revenue);
    printf("COGS %lld\n", s->cogs);
    printf("GIFTCOST %lld\n", s->gift_cost);
    printf("PROFIT %lld\n", s->revenue - s->cogs - s->gift_cost);
}
