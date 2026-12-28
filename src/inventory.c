#include "inventory.h"

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DATA_FILE "data.txt"
#define DATA_TEMP_FILE "data.txt.tmp"
#define LINE_BUFFER_SIZE 512
#define INITIAL_CAPACITY 8
#define NUMERIC_BASE 10

const char *const VALID_CATEGORIES[] = {
    "semen",
    "cat",
    "keramik",
    "sanitasi",
    "elektronik",
};
const size_t CATEGORY_COUNT = sizeof(VALID_CATEGORIES) / sizeof(VALID_CATEGORIES[0]);

bool convert_price(const char *text, long long *out_price)
{
    if (text == NULL || out_price == NULL) {
        return false;
    }

    // Casting text[0] to unsigned char prevents undefined behavior if text[0] is a negative signed
    // char.
    if (!isdigit((unsigned char)text[0])) {
        return false;
    }

    char *end;
    errno = 0;

    long long price = strtoll(text, &end, NUMERIC_BASE);

    if (*end != '\0') {
        return false;
    }

    if (errno == ERANGE) {
        return false;
    }

    if (price <= 0) {
        return false;
    }

    *out_price = price;
    return true;
}

bool append_item(Inventory *inventory, const Item *item)
{
    if (inventory == NULL || item == NULL) {
        return false;
    }

    if (inventory->count == inventory->capacity) {
        size_t new_capacity = INITIAL_CAPACITY;

        if (inventory->capacity != 0) {
            if (inventory->capacity > SIZE_MAX / 2) {
                return false;
            }

            new_capacity = inventory->capacity * 2;
        }

        if (new_capacity > SIZE_MAX / sizeof(Item)) {
            return false;
        }

        // Passing NULL to realloc on first insert behaves like malloc.
        Item *resized_items = realloc(inventory->items, new_capacity * sizeof(Item));
        if (resized_items == NULL) {
            return false;
        }

        inventory->items = resized_items;
        inventory->capacity = new_capacity;
    }

    inventory->items[inventory->count] = *item;
    inventory->count++;

    return true;
}

bool is_valid_category(const char *category)
{
    if (category == NULL) {
        return false;
    }

    for (size_t i = 0; i < CATEGORY_COUNT; i++) {
        if (strcmp(VALID_CATEGORIES[i], category) == 0) {
            return true;
        }
    }

    return false;
}

static bool drain_oversized_line(FILE *file, const char *line_buffer)
{
    if (strchr(line_buffer, '\n') != NULL) {
        return false;
    }

    // next is an int so EOF does not collide with a valid byte value.
    int next = fgetc(file);
    if (next == EOF || next == '\n') {
        return false;
    }

    while (next != EOF && next != '\n') {
        next = fgetc(file);
    }

    return true;
}

bool read_file(Inventory *inventory)
{
    if (inventory == NULL) {
        return false;
    }

    errno = 0;
    FILE *file = fopen(DATA_FILE, "r");

    if (file == NULL) {
        // Copying errno prevents overwrites before it is checked and passed to strerror.
        int open_error = errno;

        // Missing file on first run means no inventory has been saved yet.
        if (open_error == ENOENT) {
            return true;
        }

        if (open_error != 0) {
            fprintf(stderr, "Failed to open " DATA_FILE ": %s\n", strerror(open_error));
        } else {
            fprintf(stderr, "Failed to open " DATA_FILE ": unknown error.\n");
        }

        return false;
    }

    char line_buffer[LINE_BUFFER_SIZE];
    char price_text[MAX_PRICE_TEXT];
    size_t line_number = 0;

    while (fgets(line_buffer, LINE_BUFFER_SIZE, file) != NULL) {
        line_number++;

        if (drain_oversized_line(file, line_buffer)) {
            fprintf(stderr, DATA_FILE ":%zu: Line is too long. Skipping.\n", line_number);
            continue;
        }

        size_t line_end = strcspn(line_buffer, "\n\r");
        line_buffer[line_end] = '\0';

        if (line_buffer[0] == '\0') {
            continue;
        }

        char trailing_char;
        Item parsed_item;
        // Widths stay one below buffer sizes for '\0'; trailing %c stays outside count 4 to catch
        // truncated prices and trailing characters.
        if (sscanf(line_buffer,
                   "%19[^|]|%99[^|]|%199[^|]|%32[^\n\r]%c",
                   parsed_item.category,
                   parsed_item.name,
                   parsed_item.description,
                   price_text,
                   &trailing_char) != 4) {
            fprintf(stderr, DATA_FILE ":%zu: Invalid row format. Skipping.\n", line_number);
            continue;
        }

        if (!is_valid_category(parsed_item.category)) {
            fprintf(stderr, DATA_FILE ":%zu: Invalid category. Skipping.\n", line_number);
            continue;
        }

        if (!convert_price(price_text, &parsed_item.price)) {
            fprintf(stderr, DATA_FILE ":%zu: Invalid price format. Skipping.\n", line_number);
            continue;
        }

        if (!append_item(inventory, &parsed_item)) {
            fprintf(stderr, DATA_FILE ":%zu: Failed to append item. Aborting load.\n", line_number);
            fclose(file);
            return false;
        }
    }

    // strerror(errno) is omitted because a stale ERANGE from price conversion may sit in errno.
    // ferror runs before fclose as checking a closed stream is undefined behavior.
    if (ferror(file)) {
        fprintf(stderr, "Failed to read: " DATA_FILE "\n");
        fclose(file);
        return false;
    }

    fclose(file);
    return true;
}

static void remove_temp_file(void)
{
    errno = 0;
    if (remove(DATA_TEMP_FILE) != 0) {
        int remove_error = errno;
        if (remove_error == ENOENT) {
            return;
        }

        if (remove_error != 0) {
            fprintf(stderr, "Failed to delete " DATA_TEMP_FILE ": %s\n", strerror(remove_error));
        } else {
            fprintf(stderr, "Failed to delete " DATA_TEMP_FILE ": unknown error.\n");
        }
    }
}

bool write_file(const Inventory *inventory)
{
    if (inventory == NULL) {
        return false;
    }

    if (inventory->count > 0 && inventory->items == NULL) {
        return false;
    }

    errno = 0;
    FILE *file = fopen(DATA_TEMP_FILE, "w");
    if (file == NULL) {
        // Copying errno prevents overwrites before it is checked and passed to strerror.
        int open_error = errno;

        if (open_error != 0) {
            fprintf(stderr, "Failed to open " DATA_TEMP_FILE ": %s\n", strerror(open_error));
        } else {
            fprintf(stderr, "Failed to open " DATA_TEMP_FILE ": unknown error.\n");
        }

        return false;
    }

    for (size_t i = 0; i < inventory->count; i++) {
        errno = 0;
        if (fprintf(file,
                    "%s|%s|%s|%lld\n",
                    inventory->items[i].category,
                    inventory->items[i].name,
                    inventory->items[i].description,
                    inventory->items[i].price) < 0) {
            int write_error = errno;
            fclose(file);
            if (write_error != 0) {
                fprintf(stderr,
                        DATA_TEMP_FILE ":%zu: Error writing line: %s\n",
                        i + 1,
                        strerror(write_error));
            } else {
                fprintf(stderr, DATA_TEMP_FILE ":%zu: Error writing line: unknown error.\n", i + 1);
            }
            remove_temp_file();
            return false;
        }
    }

    // Buffered writes may fail only when flushed by fclose; remove temp file after closing.
    errno = 0;
    if (fclose(file) != 0) {
        int close_error = errno;
        if (close_error != 0) {
            fprintf(stderr, "Failed to close " DATA_TEMP_FILE ": %s\n", strerror(close_error));
        } else {
            fprintf(stderr, "Failed to close " DATA_TEMP_FILE ": unknown error.\n");
        }

        remove_temp_file();
        return false;
    }

    errno = 0;
    if (rename(DATA_TEMP_FILE, DATA_FILE) != 0) {
        int rename_error = errno;
        if (rename_error != 0) {
            fprintf(stderr,
                    "Failed to rename " DATA_TEMP_FILE " to " DATA_FILE ": %s\n",
                    strerror(rename_error));
        } else {
            fprintf(stderr,
                    "Failed to rename " DATA_TEMP_FILE " to " DATA_FILE ": unknown error.\n");
        }

        remove_temp_file();
        return false;
    }

    return true;
}
