#include "scr_whdload.h"

#include <string.h>

enum { SECTOR_BYTES = 512, DIRECTORY_SECTOR = 22, FIRST_SLOT_SECTOR = 23,
    DIRECTORY_ENTRY_BYTES = 16, SEED_BYTES = 5, NAME_BYTES = 12 };

static const uint8_t directory_magic[] = {0x47, 0x82, 0x66, 0x53};

/* The format records the number of steps between output bytes in a shared
 * 40-bit shift register. The two step bytes are stored in separate arrays. */
static uint8_t next_byte(uint8_t seed[SEED_BYTES]) {
    unsigned a = ((unsigned)seed[2] << 8) | seed[3];
    unsigned b = ((unsigned)seed[0] << 8) | seed[1];
    uint8_t byte = (uint8_t)((a >> 4) ^ (b >> 1));
    memmove(seed, seed + 1, SEED_BYTES - 1u);
    seed[SEED_BYTES - 1u] = byte;
    return byte;
}

static size_t slot_offset(unsigned slot) {
    return (FIRST_SLOT_SECTOR + (size_t)slot - 1u) * SECTOR_BYTES;
}

static int career_valid(const uint8_t *state) {
    unsigned i, drivers = 0;
    for (i = 0; i < NAME_BYTES; ++i) {
        unsigned ch = state[i] ^ 0x3bu;
        if (ch < 32u || ch > 126u) return 0;
    }
    for (i = 12; i < 24; ++i) {
        if (state[i] >= 12u) return 0;
        drivers |= 1u << state[i];
    }
    return drivers == 0xfffu && state[24] < 4u && state[25] <= 10u &&
        (state[26] == 0u || state[26] == 11u);
}

scr_status scr_whdload_read_career(const uint8_t *archive, size_t length,
    unsigned slot, uint8_t career[SCR_LEAGUE_STATE_BYTES]) {
    uint8_t decoded[SCR_LEAGUE_STATE_BYTES], seed[SEED_BYTES];
    const uint8_t *directory, *entry, *sector;
    unsigned i;
    if (!archive || !career || !slot || slot > SCR_WHDLOAD_SLOTS) return SCR_BAD_ARGUMENT;
    if (length % SECTOR_BYTES || length < slot_offset(slot) + SECTOR_BYTES ||
        length > SCR_WHDLOAD_SAVE_BYTES) return SCR_BAD_SIZE;
    directory = archive + DIRECTORY_SECTOR * SECTOR_BYTES;
    if (memcmp(directory + 26, directory_magic, sizeof(directory_magic))) return SCR_BAD_VERSION;
    entry = directory + (slot - 1u) * DIRECTORY_ENTRY_BYTES;
    if (entry[15] || entry[0] <= 32u) return SCR_BAD_ARGUMENT;
    sector = archive + slot_offset(slot);
    for (i = 0; i < SEED_BYTES; ++i) seed[i] = sector[31u - i];
    for (i = SCR_LEAGUE_STATE_BYTES; i-- > 0;) {
        unsigned count = (unsigned)sector[i] * 256u + sector[37u + i];
        uint8_t byte = 0;
        if (!count || count >= 32768u) return SCR_BAD_VERSION;
        while (count-- > 0) byte = next_byte(seed);
        decoded[i] = byte;
    }
    for (i = 0; i < SEED_BYTES; ++i) {
        if (seed[i] != sector[36u - i]) return SCR_BAD_VERSION;
    }
    if (!career_valid(decoded)) return SCR_BAD_ARGUMENT;
    memcpy(career, decoded, sizeof(decoded));
    return SCR_OK;
}

scr_status scr_whdload_write_career(uint8_t *archive, size_t length,
    unsigned slot, const uint8_t career[SCR_LEAGUE_STATE_BYTES]) {
    uint8_t sector[SECTOR_BYTES] = {0};
    uint8_t seed[SEED_BYTES] = {1, 2, 3, 0x3b, 5};
    uint8_t *directory, *entry;
    unsigned i;
    if (!archive || !career || !slot || slot > SCR_WHDLOAD_SLOTS) return SCR_BAD_ARGUMENT;
    if (length != SCR_WHDLOAD_SAVE_BYTES) return SCR_BAD_SIZE;
    if (!career_valid(career)) return SCR_BAD_ARGUMENT;
    for (i = 0; i < SEED_BYTES; ++i) sector[31u - i] = seed[i];
    for (i = SCR_LEAGUE_STATE_BYTES; i-- > 0;) {
        unsigned count;
        for (count = 1; count < 32768u; ++count) {
            if (next_byte(seed) == career[i]) break;
        }
        if (count == 32768u) return SCR_BAD_VERSION;
        sector[i] = (uint8_t)(count >> 8);
        sector[37u + i] = (uint8_t)count;
    }
    for (i = 0; i < SEED_BYTES; ++i) sector[36u - i] = seed[i];
    /* A new archive has no other populated slots. Directory metadata lies
     * in unused bytes of the first two entries. */
    memset(archive, 0, length);
    directory = archive + DIRECTORY_SECTOR * SECTOR_BYTES;
    for (i = 0; i < SCR_WHDLOAD_SLOTS; ++i) directory[i * DIRECTORY_ENTRY_BYTES + 15u] = 0xff;
    memcpy(directory + 26, directory_magic, sizeof(directory_magic));
    directory[10] = (uint8_t)(slot - 1u);
    directory[11] = (uint8_t)(slot % SCR_WHDLOAD_SLOTS);
    entry = directory + (slot - 1u) * DIRECTORY_ENTRY_BYTES;
    memcpy(entry, "PPC64   ", 8);
    entry[15] = 0;
    memcpy(archive + slot_offset(slot), sector, sizeof(sector));
    return SCR_OK;
}

static int bcd_in_range(uint8_t byte, unsigned tens_limit) {
    return (byte >> 4) <= tens_limit && (byte & 15u) <= 9u;
}

scr_status scr_whdload_read_times(scr_records *records, const uint8_t *data,
    size_t length) {
    size_t offset, c;
    if (!records || !data) return SCR_BAD_ARGUMENT;
    if (length != SCR_WHDLOAD_TIMES_BYTES) return SCR_BAD_SIZE;
    for (offset = 0; offset < length; offset += 16u) {
        const uint8_t *row = data + offset;
        for (c = 0; c < NAME_BYTES; ++c) {
            if (row[c] < 32u || row[c] > 126u) return SCR_BAD_ARGUMENT;
        }
        if (!bcd_in_range(row[12], 9) || !bcd_in_range(row[13], 5) ||
            !bcd_in_range(row[14], 9)) return SCR_BAD_ARGUMENT;
    }
    memcpy(records->lap, data, sizeof(records->lap));
    memcpy(records->race, data + sizeof(records->lap), sizeof(records->race));
    return SCR_OK;
}
