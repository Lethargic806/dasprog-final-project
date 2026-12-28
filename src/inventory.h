#ifndef INVENTORY_H
#define INVENTORY_H

#include <stdbool.h>
#include <stddef.h>

#define MAX_CATEGORY 20
#define MAX_NAME 100
#define MAX_DESCRIPTION 200
#define MAX_PRICE_TEXT 33

typedef struct Item {
    char category[MAX_CATEGORY];
    char name[MAX_NAME];
    char description[MAX_DESCRIPTION];
    long long price;
} Item;

typedef struct Inventory {
    Item *items;
    size_t count;
    size_t capacity;
} Inventory;

extern const char *const VALID_CATEGORIES[];
extern const size_t CATEGORY_COUNT;

bool convert_price(const char *text, long long *out_price);
bool append_item(Inventory *inventory, const Item *item);
bool read_file(Inventory *inventory);
bool write_file(const Inventory *inventory);
bool is_valid_category(const char *category);

#endif
