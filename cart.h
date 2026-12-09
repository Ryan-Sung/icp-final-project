#ifndef CART_H
#define CART_H

/*
 * cart.h - shopping carts and checkout (CART, ADD, CHECKOUT).
 * Carts are not saved; a closed cart is removed and freed.
 */

#include "store.h"

/* One product line of a cart. Items are kept sorted by product ID. */
typedef struct CartItem {
    char pid[ID_LEN];
    int qty;                 /* total quantity after all ADDs */
    struct CartItem *next;
} CartItem;

typedef struct Cart {
    char id[ID_LEN];
    CartItem *items;
    struct Cart *next;
} Cart;

/* All open carts. */
typedef struct {
    Cart *head;
} CartList;

void carts_init(CartList *list);
void carts_free(CartList *list);   /* closes (frees) every open cart */

void cmd_cart(CartList *list, const char *cid);
void cmd_add(CartList *list, const Store *s, const char *cid, const char *pid, int qty);
void cmd_checkout(CartList *list, Store *s, const char *cid);

#endif
