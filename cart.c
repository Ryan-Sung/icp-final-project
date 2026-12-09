/*
 * cart.c - shopping carts and checkout.
 * Commands: CART, ADD, CHECKOUT.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cart.h"

void carts_init(CartList *list)
{
    list->head = NULL;
}

static void cart_destroy(Cart *c)
{
    CartItem *it = c->items;
    while (it != NULL) {
        CartItem *next = it->next;
        free(it);
        it = next;
    }
    free(c);
}

void carts_free(CartList *list)
{
    Cart *c = list->head;
    while (c != NULL) {
        Cart *next = c->next;
        cart_destroy(c);
        c = next;
    }
    list->head = NULL;
}

/* Return the link that points to the open cart cid, or to NULL if there
 * is none; this lets CHECKOUT unlink the cart. */
static Cart **cart_slot(CartList *list, const char *cid)
{
    Cart **cp = &list->head;
    while (*cp != NULL && strcmp((*cp)->id, cid) != 0)
        cp = &(*cp)->next;
    return cp;
}

/* Quantity of a product in a cart (0 if absent). */
static int cart_qty(const Cart *c, const char *pid)
{
    const CartItem *it;
    for (it = c->items; it != NULL; it = it->next)
        if (strcmp(it->pid, pid) == 0)
            return it->qty;
    return 0;
}

/* ================= CART / ADD ================= */

void cmd_cart(CartList *list, const char *cid)
{
    Cart *c = xmalloc(sizeof *c);
    copy_text(c->id, cid, ID_LEN);
    c->items = NULL;
    c->next = list->head;
    list->head = c;
    printf("OK CART %s\n", c->id);
}

void cmd_add(CartList *list, const Store *s, const char *cid, const char *pid, int qty)
{
    Cart *c = *cart_slot(list, cid);
    CartItem **ip, *it;

    if (c == NULL) {                    /* the cart is checked first */
        printf("ERR NO_CART\n");
        return;
    }
    if (store_find(s, pid) == NULL) {
        printf("ERR NO_PRODUCT\n");
        return;
    }

    ip = &c->items;                     /* keep items sorted by ID */
    while (*ip != NULL && strcmp((*ip)->pid, pid) < 0)
        ip = &(*ip)->next;
    if (*ip != NULL && strcmp((*ip)->pid, pid) == 0) {
        it = *ip;
    } else {
        it = xmalloc(sizeof *it);
        copy_text(it->pid, pid, ID_LEN);
        it->qty = 0;
        it->next = *ip;
        *ip = it;
    }
    it->qty += qty;
    printf("OK ADD %s %s %d\n", c->id, it->pid, it->qty);
}

/* ================= CHECKOUT ================= */

/* Gift choice: among products with a price and stock, the smallest
 * "price - unit cost of the oldest batch"; on a tie the smallest ID
 * (the list is sorted, so the first one found wins a tie). */
static Product *choose_gift(const Store *s)
{
    Product *p, *best = NULL;
    long long best_diff = 0;

    for (p = s->products; p != NULL; p = p->next) {
        long long diff;
        if (p->price == NO_PRICE || p->head == NULL)
            continue;
        diff = (long long)p->price - p->head->cost;
        if (best == NULL || diff < best_diff) {
            best = p;
            best_diff = diff;
        }
    }
    return best;
}

/* Steps 1-5 of Section 3.1 for one cart. */
static void run_checkout(Store *s, const Cart *c)
{
    const CartItem *it;
    int promo_on;
    long long total = 0, cost = 0, gift_cost = 0;
    long long gifts_due, given = 0;

    /* 1. Check, in product ID order: price first, then stock.
     *    Nothing has changed yet, so an error simply stops here. */
    for (it = c->items; it != NULL; it = it->next) {
        Product *p = store_find(s, it->pid);
        if (p == NULL || p->price == NO_PRICE) {
            printf("ERR NO_PRICE\n");
            return;
        }
        if (product_stock(p) < it->qty) {
            printf("ERR INSUFFICIENT %s\n", it->pid);
            return;
        }
    }

    /* 2. Price each line. */
    promo_on = s->promo.active && cart_qty(c, s->promo.a) >= s->promo.n;
    printf("RECEIPT %s\n", c->id);
    for (it = c->items; it != NULL; it = it->next) {
        Product *p = store_find(s, it->pid);
        int percent = 100;
        long long subtotal;

        if (promo_on && strcmp(it->pid, s->promo.b) == 0)
            percent = s->promo.percent;
        subtotal = ((long long)p->price * it->qty * percent + 50) / 100;
        total += subtotal;
        if (percent != 100)
            printf("  %s x%d @%d *%d%% = %lld\n", it->pid, it->qty, p->price, percent, subtotal);
        else
            printf("  %s x%d @%d = %lld\n", it->pid, it->qty, p->price, subtotal);
    }

    /* 3. Take stock by FIFO. */
    for (it = c->items; it != NULL; it = it->next)
        cost += product_take(store_find(s, it->pid), it->qty);
    printf("TOTAL %lld\n", total);
    printf("COST %lld\n", cost);

    /* 4. Gifts: 1 per full 1,000 of TOTAL, chosen again each time. */
    gifts_due = total / 1000;
    while (given < gifts_due) {
        Product *g = choose_gift(s);
        int unit_cost;
        if (g == NULL)
            break;
        unit_cost = g->head->cost;
        product_take(g, 1);
        gift_cost += unit_cost;
        given++;
        printf("GIFT %s @%d\n", g->id, unit_cost);
    }
    if (given == 0)
        printf("GIFT none\n");
    if (given < gifts_due)
        printf("GIFT_SHORT %lld\n", gifts_due - given);

    /* 5. Totals. */
    s->revenue += total;
    s->cogs += cost;
    s->gift_cost += gift_cost;
    printf("PROFIT %lld\n", total - cost - gift_cost);
}

void cmd_checkout(CartList *list, Store *s, const char *cid)
{
    Cart **cp = cart_slot(list, cid);
    Cart *c = *cp;

    if (c == NULL) {
        printf("ERR NO_CART\n");
        return;
    }
    *cp = c->next;          /* the cart is closed whether checkout succeeds or not */
    run_checkout(s, c);
    cart_destroy(c);
}
