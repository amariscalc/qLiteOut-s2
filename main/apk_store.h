/*
 * apk_store.h — read access to the `launcher` flash partition.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* Locate and mmap the partition. Call once at startup, before any HTTP
 * traffic. A blank or missing partition simply leaves the store empty. */
void apk_store_init(void);

/* The launcher APK partition may be absent (never flashed): all accessors
 * then report "not present" and /launcher.apk answers 404. */
bool apk_store_present(void);

/* Size of the stored APK in bytes; 0 when not present. */
size_t apk_store_size(void);

/* Pointer to the first `len` bytes of the APK (mmap'd, read-only).
 * Valid only while apk_store_present() is true. NULL when not present. */
const uint8_t *apk_store_data(void);