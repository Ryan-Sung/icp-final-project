/*
 * fileio.c - SAVE and LOAD.
 *
 * Save file sections, in this order:
 *   NEXT_BATCH <id>
 *   PRODUCTS <n>    then per product: "<pid> <price>" and "<name>"
 *   PROMO <0|1>     then "<A> <N> <B> <P>" if 1
 *   TOTALS <revenue> <cogs> <gift_cost>
 *   BATCHES <n>     then per batch: "<pid> <batch_id> <qty> <unit_cost>"
 */

#include <stdio.h>
#include <string.h>
#include "fileio.h"

/* ================= SAVE ================= */

void cmd_save(const Store *s, const char *file)
{
    FILE *fp = fopen(file, "w");
    const Product *p;
    const Batch *b;
    int products = 0, batches = 0;

    if (fp == NULL) {
        printf("ERR FILE_OPEN\n");
        return;
    }
    for (p = s->products; p != NULL; p = p->next) {
        products++;
        for (b = p->head; b != NULL; b = b->next)
            batches++;
    }

    fprintf(fp, "NEXT_BATCH %d\n", s->next_batch);

    fprintf(fp, "PRODUCTS %d\n", products);
    for (p = s->products; p != NULL; p = p->next) {
        fprintf(fp, "%s %d\n", p->id, p->price);    /* NO_PRICE is -1 */
        fprintf(fp, "%s\n", p->name);
    }

    if (s->promo.active) {
        fprintf(fp, "PROMO 1\n");
        fprintf(fp, "%s %d %s %d\n", s->promo.a, s->promo.n, s->promo.b, s->promo.percent);
    } else {
        fprintf(fp, "PROMO 0\n");
    }

    fprintf(fp, "TOTALS %lld %lld %lld\n", s->revenue, s->cogs, s->gift_cost);

    fprintf(fp, "BATCHES %d\n", batches);
    for (p = s->products; p != NULL; p = p->next)
        for (b = p->head; b != NULL; b = b->next)
            fprintf(fp, "%s %d %d %d\n", p->id, b->id, b->qty, b->cost);

    fclose(fp);
    printf("OK SAVE\n");
}

/* ================= LOAD ================= */

/* Read one line without its newline. Returns 0 at end of file. */
static int read_line(FILE *fp, char *buf, int size)
{
    if (fgets(buf, size, fp) == NULL)
        return 0;
    strip_newline(buf);
    return 1;
}

/* Build a store from the file. Returns 1 on success. */
static int parse_save(FILE *fp, Store *s)
{
    char line[LINE_BUF];
    char pid[LINE_BUF], a[LINE_BUF], b[LINE_BUF];
    int count, i;

    if (!read_line(fp, line, sizeof line) || sscanf(line, "NEXT_BATCH %d", &s->next_batch) != 1)
        return 0;

    if (!read_line(fp, line, sizeof line) || sscanf(line, "PRODUCTS %d", &count) != 1)
        return 0;
    for (i = 0; i < count; i++) {
        int price;
        Product *p;
        if (!read_line(fp, line, sizeof line) || sscanf(line, "%1000s %d", pid, &price) != 2)
            return 0;
        if (!read_line(fp, line, sizeof line))       /* the whole line is the name */
            return 0;
        p = store_add_product(s, pid, line);
        p->price = price;
    }

    if (!read_line(fp, line, sizeof line) || sscanf(line, "PROMO %d", &count) != 1)
        return 0;
    if (count == 1) {
        if (!read_line(fp, line, sizeof line) ||
            sscanf(line, "%1000s %d %1000s %d", a, &s->promo.n, b, &s->promo.percent) != 4)
            return 0;
        s->promo.active = 1;
        copy_text(s->promo.a, a, ID_LEN);
        copy_text(s->promo.b, b, ID_LEN);
    }

    if (!read_line(fp, line, sizeof line) ||
        sscanf(line, "TOTALS %lld %lld %lld", &s->revenue, &s->cogs, &s->gift_cost) != 3)
        return 0;

    if (!read_line(fp, line, sizeof line) || sscanf(line, "BATCHES %d", &count) != 1)
        return 0;
    for (i = 0; i < count; i++) {
        int id, qty, cost;
        Product *p;
        if (!read_line(fp, line, sizeof line) ||
            sscanf(line, "%1000s %d %d %d", pid, &id, &qty, &cost) != 4)
            return 0;
        p = store_find(s, pid);
        if (p == NULL)
            return 0;
        if (qty > 0)
            product_append_batch(p, id, qty, cost);  /* file order = FIFO order */
    }
    return 1;
}

/* The file is loaded into a new store first; the current data is replaced
 * only when that succeeds, so a failure changes nothing. */
void cmd_load(Store *s, CartList *carts, const char *file)
{
    FILE *fp = fopen(file, "r");
    Store loaded;
    int ok;

    if (fp == NULL) {
        printf("ERR FILE_OPEN\n");
        return;
    }
    store_init(&loaded);
    ok = parse_save(fp, &loaded) && !ferror(fp);
    fclose(fp);
    if (!ok) {
        store_free(&loaded);
        printf("ERR FILE_OPEN\n");
        return;
    }

    store_free(s);
    *s = loaded;
    carts_free(carts);
    printf("OK LOAD\n");
}
