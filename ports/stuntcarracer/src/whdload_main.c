#include "scr_whdload.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include <fcntl.h>
#include <unistd.h>
#endif

static size_t read_file(const char *path, uint8_t *buffer, size_t capacity) {
    FILE *file = fopen(path, "rb");
    size_t length;
    if (!file) return 0;
    length = fread(buffer, 1, capacity, file);
    if (fgetc(file) != EOF || ferror(file)) length = 0;
    if (fclose(file)) length = 0;
    return length;
}

static int write_new(const char *path, const void *bytes, size_t size) {
#ifdef __AROS__
    /* AROS stdc fopen ignores the C11 exclusive-create flag. */
    int file = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    int ok;
    if (file < 0) return 0;
    ok = write(file, bytes, size) == (ssize_t)size;
    if (close(file)) ok = 0;
#else
    FILE *file = fopen(path, "wbx");
    int ok;
    if (!file) return 0;
    ok = fwrite(bytes, 1, size, file) == size;
    if (fclose(file)) ok = 0;
#endif
    if (!ok) remove(path);
    return ok;
}

static scr_status initialize(uint8_t *game, scr_records *records) {
    scr_status status;
    memset(game + 0xd3f8, 0, 0xe2cfu - 0xd3f8u);
    game[0x4953c] = 0;
    status = scr_league_new_career(game, SCR_DATA_SIZE);
    if (status != SCR_OK) return status;
    status = scr_league_begin_season(game, SCR_DATA_SIZE);
    if (status != SCR_OK) return status;
    game[0xe333] = 0;
    return scr_records_init(records, game, SCR_DATA_SIZE);
}

int main(int argc, char **argv) {
    uint8_t *disk = NULL, *game = NULL, *archive = NULL;
    uint8_t state[SCR_LEAGUE_STATE_BYTES], checkpoint[SCR_LEAGUE_STATE_BYTES];
    uint8_t native[SCR_SAVE_BYTES], times[SCR_WHDLOAD_TIMES_BYTES];
    scr_records records;
    scr_status status = SCR_BAD_ARGUMENT;
    unsigned long slot;
    size_t length, i;
    char *end;
    int importing, active, have_checkpoint, result = 20;
    const char *failed = "conversion";

    if ((argc != 6 && argc != 7) ||
        (strcmp(argv[1], "import") && strcmp(argv[1], "export"))) {
        fputs("Usage: scr-whdload import Disk.1 input.save slot output.sav [input.times]\n"
              "       scr-whdload export Disk.1 input.sav slot output.save [output.times]\n", stderr);
        return 20;
    }
    importing = !strcmp(argv[1], "import");
    errno = 0;
    slot = strtoul(argv[4], &end, 10);
    if (errno || end == argv[4] || *end || slot < 1 || slot > SCR_WHDLOAD_SLOTS) {
        fputs("Slot must be 1 through 30\n", stderr);
        return 20;
    }

    disk = malloc(SCR_DISK_SIZE);
    game = malloc(SCR_DATA_SIZE);
    archive = malloc(SCR_WHDLOAD_SAVE_BYTES);
    if (!disk || !game || !archive) { status = SCR_NO_MEMORY; goto done; }
    failed = argv[2];
    length = read_file(argv[2], disk, SCR_DISK_SIZE);
    status = scr_load_disk(disk, length, game, SCR_DATA_SIZE);
    if (status != SCR_OK) goto done;
    failed = "initialize career";
    status = initialize(game, &records);
    if (status != SCR_OK) goto done;

    failed = argv[3];
    if (importing) {
        length = read_file(argv[3], archive, SCR_WHDLOAD_SAVE_BYTES);
        status = scr_whdload_read_career(archive, length, (unsigned)slot, state);
        if (status != SCR_OK) goto done;
        status = scr_league_import_state(game, SCR_DATA_SIZE, state, sizeof(state));
        if (status != SCR_OK) goto done;
        for (i = 0; i < 12u; ++i) game[0x1065bu + i] = (uint8_t)(state[i] ^ 0x3bu);
        if (argc == 7) {
            failed = argv[6];
            length = read_file(argv[6], times, sizeof(times));
            status = scr_whdload_read_times(&records, times, length);
            if (status != SCR_OK) goto done;
        }
        failed = "build native career";
        status = scr_save_encode(game, SCR_DATA_SIZE, &records, 0, state, 1,
            native, sizeof(native));
        if (status != SCR_OK) goto done;
    } else {
        length = read_file(argv[3], native, sizeof(native));
        status = scr_save_decode(game, SCR_DATA_SIZE, &records, &active,
            checkpoint, &have_checkpoint, native, length);
        if (status != SCR_OK) goto done;
        if (active && !have_checkpoint) {
            status = SCR_BAD_ARGUMENT;
            goto done;
        }
        if (active) {
            memcpy(state, checkpoint, sizeof(state));
        } else {
            status = scr_league_export_state(game, SCR_DATA_SIZE, state, sizeof(state));
            if (status != SCR_OK) goto done;
        }
        for (i = 0; i < 12u; ++i) state[i] = (uint8_t)(game[0x1065bu + i] ^ 0x3bu);
        status = scr_whdload_write_career(archive, SCR_WHDLOAD_SAVE_BYTES, (unsigned)slot, state);
        if (status != SCR_OK) goto done;
    }

    if (!write_new(argv[5], importing ? native : archive,
        importing ? sizeof(native) : SCR_WHDLOAD_SAVE_BYTES)) {
        fprintf(stderr, "Cannot create new file: %s\n", argv[5]);
        goto done;
    }
    if (!importing && argc == 7 && !write_new(argv[6], &records, sizeof(records))) {
        if (remove(argv[5])) fprintf(stderr, "Converted archive retained: %s\n", argv[5]);
        fprintf(stderr, "Cannot create new file: %s\n", argv[6]);
        goto done;
    }
    if (!importing && active) puts("Exported the start of the active season.");
    printf("Converted WHDLoad slot %lu: %s\n", slot, argv[5]);
    result = 0;

done:
    if (status != SCR_OK) fprintf(stderr, "%s: %s\n", failed, scr_status_string(status));
    free(disk);
    free(game);
    free(archive);
    return result;
}
