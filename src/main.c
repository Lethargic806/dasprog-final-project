#include "inventory.h"
#include "ui.h"

#include <stdbool.h>
#include <stdlib.h>

int main(void)
{
    Inventory inventory;
    inventory.items = NULL;
    inventory.count = 0;
    inventory.capacity = 0;

    bool loaded = read_file(&inventory);
    if (loaded) {
        run_ui(&inventory);
    }

    free(inventory.items);

    if (!loaded) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
