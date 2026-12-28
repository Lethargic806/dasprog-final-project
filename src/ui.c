#define _POSIX_C_SOURCE 200809L

#include "ui.h"

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

typedef enum InputStatus { INPUT_OK, INPUT_TOO_LONG, INPUT_EOF } InputStatus;

typedef enum MenuAction {
    ACTION_ADD,
    ACTION_EDIT,
    ACTION_DELETE,
    ACTION_SHOW,
    ACTION_QUIT
} MenuAction;

typedef enum MenuKey {
    KEY_NONE,
    KEY_UP,
    KEY_DOWN,
    KEY_ENTER,
    KEY_ADD,
    KEY_EDIT,
    KEY_DELETE,
    KEY_SHOW,
    KEY_QUIT
} MenuKey;

static const char *const menu_labels[] = {
    "(T)ambah Data",
    "(U)bah Data",
    "(H)apus Data",
    "Tampi(I)kan Data",
    "(K)eluar",
};
static const size_t menu_count = sizeof(menu_labels) / sizeof(menu_labels[0]);

static InputStatus read_input_line(const char *prompt, char *buffer, size_t buffer_size)
{
    if (buffer == NULL || buffer_size < 2 || buffer_size > (size_t)INT_MAX) {
        fprintf(stderr, "Invalid input buffer configuration.\n");
        return INPUT_EOF;
    }

    if (prompt != NULL) {
        fputs(prompt, stdout);
        // Flushing ensures prompts without a trailing newline appear before fgets blocks.
        fflush(stdout);
    }

    if (fgets(buffer, (int)buffer_size, stdin) == NULL) {
        // strerror(errno) is omitted so a stale errno value cannot mislabel a read failure.
        if (ferror(stdin)) {
            fprintf(stderr, "Failed to read input.\n");
        }
        return INPUT_EOF;
    }

    if (strchr(buffer, '\n') == NULL) {
        // next is an int so EOF does not collide with a valid byte value.
        int next = fgetc(stdin);
        if (next != EOF && next != '\n') {
            while (next != EOF && next != '\n') {
                next = fgetc(stdin);
            }
            return INPUT_TOO_LONG;
        }
    }

    size_t line_end = strcspn(buffer, "\r\n");
    buffer[line_end] = '\0';
    return INPUT_OK;
}

static bool
prompt_text_field(const char *prompt, char *destination, size_t destination_size, bool allow_empty)
{
    if (destination == NULL || destination_size < 2 || destination_size > MAX_DESCRIPTION) {
        fprintf(stderr, "Invalid text destination buffer.\n");
        return false;
    }

    // Validate in temp buffer so failed edits never overwrite existing text.
    char temp_buffer[MAX_DESCRIPTION];

    while (true) {
        InputStatus status = read_input_line(prompt, temp_buffer, destination_size);
        if (status == INPUT_EOF) {
            return false;
        }

        if (status == INPUT_TOO_LONG) {
            printf("Maksimal %zu karakter. Coba lagi.\n", destination_size - 1);
            continue;
        }

        if (temp_buffer[0] == '\0') {
            if (allow_empty) {
                return true;
            }
            printf("Field tidak boleh kosong.\n");
            continue;
        }

        // '|' is reserved as the column delimiter in data.txt.
        if (strchr(temp_buffer, '|') != NULL) {
            printf("Karakter '|' tidak diperbolehkan.\n");
            continue;
        }

        size_t length = strlen(temp_buffer);
        memcpy(destination, temp_buffer, length + 1);
        return true;
    }
}

static bool prompt_category(const char *prompt, char *destination, size_t destination_size)
{
    if (destination == NULL || destination_size < MAX_CATEGORY) {
        fprintf(stderr, "Invalid category destination buffer.\n");
        return false;
    }

    printf("Kelompok valid: ");
    for (size_t i = 0; i < CATEGORY_COUNT; i++) {
        if (i > 0) {
            printf(", ");
        }
        printf("%s", VALID_CATEGORIES[i]);
    }
    putchar('\n');

    char temp_buffer[MAX_CATEGORY];

    while (true) {
        InputStatus status = read_input_line(prompt, temp_buffer, MAX_CATEGORY);
        if (status == INPUT_EOF) {
            return false;
        }

        if (status == INPUT_TOO_LONG) {
            printf("Maksimal %d karakter. Coba lagi.\n", MAX_CATEGORY - 1);
            continue;
        }

        if (temp_buffer[0] == '\0') {
            printf("Kelompok tidak boleh kosong.\n");
            continue;
        }

        if (!is_valid_category(temp_buffer)) {
            printf("Kelompok tidak valid. Gunakan salah satu nama huruf kecil di atas.\n");
            continue;
        }

        size_t length = strlen(temp_buffer);
        memcpy(destination, temp_buffer, length + 1);
        return true;
    }
}

static bool prompt_price(const char *prompt, long long *out_price, bool allow_empty)
{
    if (out_price == NULL) {
        fprintf(stderr, "Invalid price output pointer.\n");
        return false;
    }

    char temp_buffer[MAX_PRICE_TEXT];

    while (true) {
        InputStatus status = read_input_line(prompt, temp_buffer, MAX_PRICE_TEXT);
        if (status == INPUT_EOF) {
            return false;
        }

        if (status == INPUT_TOO_LONG) {
            printf("Maksimal %d karakter. Coba lagi.\n", MAX_PRICE_TEXT - 1);
            continue;
        }

        if (temp_buffer[0] == '\0') {
            if (allow_empty) {
                return true;
            }
            printf("Harga tidak boleh kosong.\n");
            continue;
        }

        if (!convert_price(temp_buffer, out_price)) {
            printf("Harga harus bilangan bulat positif tanpa spasi, tanda, titik, atau huruf.\n");
            continue;
        }

        return true;
    }
}

static bool prompt_item_index(const Inventory *inventory, const char *prompt, size_t *out_index)
{
    if (inventory == NULL || out_index == NULL || inventory->count == 0) {
        return false;
    }

    char temp_buffer[MAX_PRICE_TEXT];

    while (true) {
        InputStatus status = read_input_line(prompt, temp_buffer, MAX_PRICE_TEXT);
        if (status == INPUT_EOF) {
            return false;
        }

        if (status == INPUT_TOO_LONG) {
            printf("Masukkan nomor 1 sampai %zu.\n", inventory->count);
            continue;
        }

        if (temp_buffer[0] == '\0') {
            return false;
        }

        long long selected_number = 0;
        if (!convert_price(temp_buffer, &selected_number)) {
            printf("Nomor tidak valid. Masukkan 1 sampai %zu.\n", inventory->count);
            continue;
        }

        // Cast prevents signed/unsigned warnings and stays safe on 32-bit size_t.
        if ((unsigned long long)selected_number > inventory->count) {
            printf("Nomor di luar rentang. Masukkan 1 sampai %zu.\n", inventory->count);
            continue;
        }

        *out_index = (size_t)(selected_number - 1);
        return true;
    }
}

static void show_items(const Inventory *inventory)
{
    if (inventory == NULL) {
        return;
    }

    if (inventory->count > 0 && inventory->items == NULL) {
        fprintf(stderr, "Data inventory tidak valid.\n");
        return;
    }

    if (inventory->count == 0) {
        printf("\nData inventory masih kosong.\n");
        return;
    }

    for (size_t group_index = 0; group_index < CATEGORY_COUNT; group_index++) {
        const char *group_name = VALID_CATEGORIES[group_index];
        printf("\n=== %s ===\n", group_name);

        size_t matched_count = 0;
        for (size_t i = 0; i < inventory->count; i++) {
            if (strcmp(inventory->items[i].category, group_name) != 0) {
                continue;
            }

            printf("  [%zu] %s | %s | Rp %lld\n",
                   i + 1,
                   inventory->items[i].name,
                   inventory->items[i].description,
                   inventory->items[i].price);
            matched_count++;
        }

        if (matched_count == 0) {
            printf("  (kosong)\n");
        }
    }
}

static void add_item(Inventory *inventory)
{
    printf("\n--- Tambah Data ---\n");

    Item new_item;
    memset(&new_item, 0, sizeof(new_item));

    if (!prompt_category("Kelompok: ", new_item.category, sizeof(new_item.category))) {
        printf("Penambahan dibatalkan.\n");
        return;
    }

    if (!prompt_text_field("Nama: ", new_item.name, sizeof(new_item.name), false)) {
        printf("Penambahan dibatalkan.\n");
        return;
    }

    if (!prompt_text_field(
            "Deskripsi: ", new_item.description, sizeof(new_item.description), false)) {
        printf("Penambahan dibatalkan.\n");
        return;
    }

    if (!prompt_price("Harga: ", &new_item.price, false)) {
        printf("Penambahan dibatalkan.\n");
        return;
    }

    if (!append_item(inventory, &new_item)) {
        fprintf(stderr, "Gagal menambahkan data ke memori.\n");
        return;
    }

    if (!write_file(inventory)) {
        inventory->count--;
        fprintf(stderr, "Gagal menyimpan file. Data baru dibatalkan.\n");
        return;
    }

    printf("Data berhasil ditambahkan.\n");
}

static void edit_item(Inventory *inventory)
{
    if (inventory->count == 0) {
        printf("\nData inventory masih kosong. Tidak ada yang bisa diubah.\n");
        return;
    }

    printf("\n--- Ubah Data ---\n");
    show_items(inventory);

    size_t index = 0;
    if (!prompt_item_index(
            inventory, "\nPilih nomor item yang diubah (Enter untuk batal): ", &index)) {
        printf("Pengubahan dibatalkan.\n");
        return;
    }

    const Item original_item = inventory->items[index];
    Item updated_item = original_item;

    printf("Kelompok (tetap): %s\n", updated_item.category);
    printf("Tekan Enter untuk mempertahankan nilai lama.\n");

    printf("Nama saat ini: %s\n", updated_item.name);
    if (!prompt_text_field("Nama baru: ", updated_item.name, sizeof(updated_item.name), true)) {
        printf("Pengubahan dibatalkan.\n");
        return;
    }

    printf("Deskripsi saat ini: %s\n", updated_item.description);
    if (!prompt_text_field(
            "Deskripsi baru: ", updated_item.description, sizeof(updated_item.description), true)) {
        printf("Pengubahan dibatalkan.\n");
        return;
    }

    printf("Harga saat ini: %lld\n", updated_item.price);
    if (!prompt_price("Harga baru: ", &updated_item.price, true)) {
        printf("Pengubahan dibatalkan.\n");
        return;
    }

    bool unchanged = strcmp(original_item.name, updated_item.name) == 0 &&
                     strcmp(original_item.description, updated_item.description) == 0 &&
                     original_item.price == updated_item.price;
    if (unchanged) {
        printf("Tidak ada perubahan data.\n");
        return;
    }

    inventory->items[index] = updated_item;
    if (!write_file(inventory)) {
        inventory->items[index] = original_item;
        fprintf(stderr, "Gagal menyimpan file. Perubahan dikembalikan.\n");
        return;
    }

    printf("Data berhasil diubah.\n");
}

static void delete_item(Inventory *inventory)
{
    if (inventory->count == 0) {
        printf("\nData inventory masih kosong. Tidak ada yang bisa dihapus.\n");
        return;
    }

    printf("\n--- Hapus Data ---\n");
    show_items(inventory);

    size_t index = 0;
    if (!prompt_item_index(
            inventory, "\nPilih nomor item yang dihapus (Enter untuk batal): ", &index)) {
        printf("Penghapusan dibatalkan.\n");
        return;
    }

    const Item deleted_item = inventory->items[index];
    printf("Akan menghapus [%s] %s (%s, Rp %lld).\n",
           deleted_item.category,
           deleted_item.name,
           deleted_item.description,
           deleted_item.price);

    char confirm[8];
    InputStatus status = read_input_line("Yakin hapus? (y/n): ", confirm, sizeof(confirm));
    if (status != INPUT_OK || strlen(confirm) != 1 || (confirm[0] != 'y' && confirm[0] != 'Y')) {
        printf("Penghapusan dibatalkan.\n");
        return;
    }

    for (size_t i = index; i + 1 < inventory->count; i++) {
        inventory->items[i] = inventory->items[i + 1];
    }
    inventory->count--;

    if (!write_file(inventory)) {
        // Stop strictly above index to prevent unsigned size_t underflow when index is 0.
        for (size_t i = inventory->count; i > index; i--) {
            inventory->items[i] = inventory->items[i - 1];
        }
        inventory->items[index] = deleted_item;
        inventory->count++;
        fprintf(stderr, "Gagal menyimpan file. Penghapusan dibatalkan.\n");
        return;
    }

    printf("Data berhasil dihapus.\n");
}

static int read_byte(unsigned char *out_byte)
{
    while (true) {
        ssize_t count = read(STDIN_FILENO, out_byte, 1);
        if (count >= 0) {
            return (int)count;
        }
        if (errno != EINTR) {
            return -1;
        }
    }
}

static MenuKey read_escape_key(const struct termios *raw_blocking)
{
    // Short timeout distinguishes bare Esc from multi-byte arrow sequences without blocking.
    struct termios raw_timed = *raw_blocking;
    raw_timed.c_cc[VMIN] = 0;
    raw_timed.c_cc[VTIME] = 1;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw_timed) != 0) {
        return KEY_NONE;
    }

    MenuKey result = KEY_NONE;
    unsigned char first = 0;
    unsigned char second = 0;

    if (read_byte(&first) == 1 && (first == '[' || first == 'O')) {
        if (read_byte(&second) == 1) {
            if (second == 'A') {
                result = KEY_UP;
            } else if (second == 'B') {
                result = KEY_DOWN;
            } else if (first == '[' && second >= 0x20 && second <= 0x3F) {
                // Drain remaining CSI parameter bytes so trailing bytes (e.g. '~') stay ignored.
                unsigned char extra = 0;
                while (read_byte(&extra) == 1 && extra >= 0x20 && extra <= 0x3F) {
                }
            }
        }
    }

    tcsetattr(STDIN_FILENO, TCSANOW, raw_blocking);
    return result;
}

static MenuKey map_byte_to_key(unsigned char byte, const struct termios *raw_blocking)
{
    switch (byte) {
    case '\x1b':
        return read_escape_key(raw_blocking);
    case '\r':
    case '\n':
        return KEY_ENTER;
    case 3:
    case 4:
        return KEY_QUIT;
    case 'T':
    case 't':
        return KEY_ADD;
    case 'U':
    case 'u':
        return KEY_EDIT;
    case 'H':
    case 'h':
        return KEY_DELETE;
    case 'I':
    case 'i':
        return KEY_SHOW;
    case 'K':
    case 'k':
        return KEY_QUIT;
    default:
        return KEY_NONE;
    }
}

static MenuAction action_for_index(size_t index)
{
    switch (index) {
    case 0:
        return ACTION_ADD;
    case 1:
        return ACTION_EDIT;
    case 2:
        return ACTION_DELETE;
    case 3:
        return ACTION_SHOW;
    default:
        return ACTION_QUIT;
    }
}

static void render_menu(size_t selected)
{
    printf("\033[2J\033[H=== Menu Toko Bangunan ===\n\n");
    for (size_t i = 0; i < menu_count; i++) {
        if (i == selected) {
            printf("\033[7m> %s\033[0m\n", menu_labels[i]);
        } else {
            printf("  %s\n", menu_labels[i]);
        }
    }
    printf("\nPanah Atas/Bawah + Enter, atau tekan T/U/H/I/K.\n");
    fflush(stdout);
}

static bool read_interactive_action(size_t *selected, MenuAction *out_action)
{
    struct termios orig_termios;
    if (tcgetattr(STDIN_FILENO, &orig_termios) != 0) {
        return false;
    }

    struct termios raw = orig_termios;
    raw.c_lflag &= (tcflag_t) ~(ICANON | ECHO | ISIG);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) {
        return false;
    }

    bool needs_redraw = true;
    while (true) {
        if (needs_redraw) {
            render_menu(*selected);
            needs_redraw = false;
        }

        unsigned char byte = 0;
        if (read_byte(&byte) <= 0) {
            *out_action = ACTION_QUIT;
            break;
        }

        MenuKey key = map_byte_to_key(byte, &raw);
        if (key == KEY_UP) {
            *selected = (*selected == 0) ? (menu_count - 1) : (*selected - 1);
            needs_redraw = true;
            continue;
        }
        if (key == KEY_DOWN) {
            *selected = (*selected + 1) % menu_count;
            needs_redraw = true;
            continue;
        }
        if (key == KEY_ENTER) {
            *out_action = action_for_index(*selected);
            break;
        }
        if (key == KEY_ADD) {
            *selected = 0;
            *out_action = ACTION_ADD;
            break;
        }
        if (key == KEY_EDIT) {
            *selected = 1;
            *out_action = ACTION_EDIT;
            break;
        }
        if (key == KEY_DELETE) {
            *selected = 2;
            *out_action = ACTION_DELETE;
            break;
        }
        if (key == KEY_SHOW) {
            *selected = 3;
            *out_action = ACTION_SHOW;
            break;
        }
        if (key == KEY_QUIT) {
            *out_action = ACTION_QUIT;
            break;
        }
    }

    // Restore canonical mode and echo before prompts run or process exits.
    tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
    return true;
}

static MenuAction read_plain_action(void)
{
    char choice_buffer[16];

    while (true) {
        printf("\n=== Menu Toko Bangunan ===\n");
        for (size_t i = 0; i < menu_count; i++) {
            printf("%s\n", menu_labels[i]);
        }

        InputStatus status = read_input_line("Pilih menu: ", choice_buffer, sizeof(choice_buffer));
        if (status == INPUT_EOF) {
            putchar('\n');
            return ACTION_QUIT;
        }

        if (status == INPUT_TOO_LONG || strlen(choice_buffer) != 1) {
            printf("Pilihan tidak valid. Masukkan T, U, H, I, atau K.\n");
            continue;
        }

        switch (choice_buffer[0]) {
        case 'T':
        case 't':
            return ACTION_ADD;
        case 'U':
        case 'u':
            return ACTION_EDIT;
        case 'H':
        case 'h':
            return ACTION_DELETE;
        case 'I':
        case 'i':
            return ACTION_SHOW;
        case 'K':
        case 'k':
            return ACTION_QUIT;
        default:
            printf("Pilihan tidak valid. Masukkan T, U, H, I, atau K.\n");
            break;
        }
    }
}

static bool pause_for_enter(void)
{
    char dummy[8];
    InputStatus status =
        read_input_line("\nTekan Enter untuk kembali ke menu...", dummy, sizeof(dummy));
    while (status == INPUT_TOO_LONG) {
        status = read_input_line("", dummy, sizeof(dummy));
    }
    return status != INPUT_EOF;
}

void run_ui(Inventory *inventory)
{
    if (inventory == NULL) {
        fprintf(stderr, "Inventory tidak valid.\n");
        return;
    }

    bool interactive = isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
    size_t selected = 0;

    while (true) {
        MenuAction action = ACTION_QUIT;
        if (!interactive || !read_interactive_action(&selected, &action)) {
            interactive = false;
            action = read_plain_action();
        }

        switch (action) {
        case ACTION_ADD:
            add_item(inventory);
            break;
        case ACTION_EDIT:
            edit_item(inventory);
            break;
        case ACTION_DELETE:
            delete_item(inventory);
            break;
        case ACTION_SHOW:
            show_items(inventory);
            break;
        case ACTION_QUIT:
            printf("Keluar dari program.\n");
            return;
        }

        if (interactive && !pause_for_enter()) {
            putchar('\n');
            return;
        }
    }
}
