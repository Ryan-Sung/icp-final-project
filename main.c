/*
 * main.c - reads one command per line from standard input and calls the
 * function that handles it in store.c, cart.c or fileio.c.
 */

#include <stdio.h>
#include <string.h>
#include "store.h"
#include "cart.h"
#include "fileio.h"

int main(void)
{
    Store store;
    CartList carts;
    char line[LINE_BUF];

    store_init(&store);
    carts_init(&carts);

    while (fgets(line, sizeof line, stdin) != NULL) {
        char cmd[LINE_BUF], a[LINE_BUF], b[LINE_BUF], c[LINE_BUF];
        int x, y;

        strip_newline(line);
        if (sscanf(line, "%1000s", cmd) != 1)
            continue;                                   /* empty line */

        if (strcmp(cmd, "QUIT") == 0) {
            printf("BYE\n");
            break;
        } else if (strcmp(cmd, "IMPORT") == 0 && sscanf(line, "%*s %1000s", a) == 1) {
            cmd_import(&store, a);
        } else if (strcmp(cmd, "PRICE") == 0 && sscanf(line, "%*s %1000s %d", a, &x) == 2) {
            cmd_price(&store, a, x);
        } else if (strcmp(cmd, "PROMO") == 0 &&
                   sscanf(line, "%*s %1000s %d %1000s %d", a, &x, b, &y) == 4) {
            cmd_promo(&store, a, x, b, y);
        } else if (strcmp(cmd, "CART") == 0 && sscanf(line, "%*s %1000s", a) == 1) {
            cmd_cart(&carts, a);
        } else if (strcmp(cmd, "ADD") == 0 && sscanf(line, "%*s %1000s %1000s %d", a, c, &x) == 3) {
            cmd_add(&carts, &store, a, c, x);
        } else if (strcmp(cmd, "CHECKOUT") == 0 && sscanf(line, "%*s %1000s", a) == 1) {
            cmd_checkout(&carts, &store, a);
        } else if (strcmp(cmd, "QUERY") == 0 && sscanf(line, "%*s %1000s", a) == 1) {
            cmd_query(&store, a);
        } else if (strcmp(cmd, "REPORT") == 0) {
            cmd_report(&store);
        } else if (strcmp(cmd, "SAVE") == 0 && sscanf(line, "%*s %1000s", a) == 1) {
            cmd_save(&store, a);
        } else if (strcmp(cmd, "LOAD") == 0 && sscanf(line, "%*s %1000s", a) == 1) {
            cmd_load(&store, &carts, a);
        }
    }

    carts_free(&carts);
    store_free(&store);
    return 0;
}
