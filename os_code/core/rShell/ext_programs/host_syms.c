#include "host_syms.h"
#include "esp_log.h"
#include "os_code/core/com/device_table.h"
#include <string.h>

/*
 * Host symbols an ELF app may call.
 * Registered by component. An app resolves these by name.
 * Window, log, hardware check. Nothing else.
 *
 * Espressif: ESP_ELFSYM_EXPORT or esp_elf_register_symbol.
 * We keep the table here so the loader can hand it over.
 * See components.espressif.com/components/espressif/elf_loader
 */
static const char* TAG = "hostsym";

void oiria_log(const char* msg) {
    ESP_LOGI("app", "%s", msg ? msg : "");
}

int oiria_hw_present(const char* name) {
    const device_entry_t* e = device_table_find(name);
    return e && (e->status == DEV_STATUS_PRESENT || e->status == DEV_STATUS_VIRTUAL);
}

typedef struct { const char* name; void* sym; } host_sym_t;

static const host_sym_t s_syms[] = {
    { "oiria_log",        (void*)oiria_log },
    { "oiria_hw_present", (void*)oiria_hw_present },
    { NULL, NULL }
};

void* host_sym_find(const char* name) {
    if (!name) return NULL;
    for (int i = 0; s_syms[i].name; ++i)
        if (strcmp(s_syms[i].name, name) == 0) return s_syms[i].sym;
    return NULL;
}
