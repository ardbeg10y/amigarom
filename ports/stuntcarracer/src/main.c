#include "scr_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef SCR_REQUIRE_AROS_PPC64
#if !defined(__AROS__) || (!defined(__powerpc64__) && !defined(__ppc64__) && !defined(__PPC64__))
#error "This build requires a real AROS PPC64 compiler and SDK"
#endif
#include <exec/types.h>
_Static_assert(sizeof(void *) == 8 && sizeof(APTR) == 8, "AROS PPC64 pointers required");
_Static_assert(sizeof(ULONG) == 4, "AROS ULONG must remain 32-bit");
#endif

static int write_file(const char *path, const void *data, size_t size, int ppm) {
    FILE *file = fopen(path, "wb");
    int ok;
    if (!file) return 0;
    ok = !ppm || fprintf(file, "P6\n320 200\n255\n") > 0;
    if (ok) ok = fwrite(data, 1, size, file) == size;
    if (fclose(file) != 0) ok = 0;
    return ok;
}

int main(int argc, char **argv) {
    FILE *file;
    uint8_t *disk = NULL, *game = NULL, *planar = NULL, *rgb = NULL;
    scr_status status;
    unsigned i;
    size_t consumed, read_size;
    int result = 1, tail, read_error, close_error;
    if (argc != 2 && (argc != 4 || (strcmp(argv[2], "--menu") && strcmp(argv[2], "--background") && strcmp(argv[2], "--extract")))) {
        fprintf(stderr, "Usage: scr-assets Disk.1 [--menu output.ppm | --background output.ppm | --extract game-data.bin]\n"
                        "Data loader/decoder only; this program does not run the game.\n");
        return 2;
    }
    disk = malloc(SCR_DISK_SIZE); game = malloc(SCR_DATA_SIZE);
    if (!disk || !game) { fprintf(stderr, "Out of memory\n"); goto cleanup; }
    file = fopen(argv[1], "rb");
    if (!file) { perror(argv[1]); goto cleanup; }
    read_size = fread(disk, 1, SCR_DISK_SIZE, file);
    tail = fgetc(file); read_error = ferror(file); close_error = fclose(file);
    if (read_size != SCR_DISK_SIZE || tail != EOF || read_error || close_error) {
        fprintf(stderr, "Expected an intact %u-byte Disk.1 image\n", SCR_DISK_SIZE);
        goto cleanup;
    }
    status = scr_load_disk(disk, SCR_DISK_SIZE, game, SCR_DATA_SIZE);
    if (status != SCR_OK) goto failure;
    printf("Recovered %u bytes of game data; native pointer size: %zu\n", SCR_DATA_SIZE, sizeof(void *));
    for (i = 0; i < SCR_TRACK_COUNT; ++i) {
        scr_track track;
        status = scr_read_track(game, SCR_DATA_SIZE, i, &track);
        if (status != SCR_OK) goto failure;
        printf("%u  %.16s  offset 0x%05x  segments %u\n", i, track.name,
               (unsigned)track.data_offset, (unsigned)track.header[0]);
    }
    if (argc == 4 && !strcmp(argv[2], "--extract")) {
        if (!write_file(argv[3], game, SCR_DATA_SIZE, 0)) { perror(argv[3]); goto cleanup; }
    }
    if (argc == 4 && (!strcmp(argv[2], "--menu") || !strcmp(argv[2], "--background"))) {
        const uint8_t *palette;
        planar = malloc(SCR_PLANAR_SIZE); rgb = malloc(SCR_RGB_SIZE);
        if (!planar || !rgb) { fprintf(stderr, "Out of memory\n"); goto cleanup; }
        if (!strcmp(argv[2], "--menu")) {
            status = scr_deinterleave_words(game + 0x15552u, SCR_PLANAR_SIZE, planar, SCR_PLANAR_SIZE);
            consumed = SCR_PLANAR_SIZE;
            palette = game + 0x15532u;
        } else {
            status = scr_decode_image(game + 0x11aa4u, 0x15532u - 0x11aa4u,
                                      planar, SCR_PLANAR_SIZE, &consumed);
            palette = game + 0x11a84u;
        }
        if (status != SCR_OK) goto failure;
        status = scr_planar_rgb(planar, SCR_PLANAR_SIZE, palette, 32u, rgb, SCR_RGB_SIZE);
        if (status != SCR_OK) goto failure;
        if (!write_file(argv[3], rgb, SCR_RGB_SIZE, 1)) { perror(argv[3]); goto cleanup; }
        printf("Decoded %s: %zu source bytes\n", argv[2] + 2, consumed);
    }
    result = 0;
    goto cleanup;
failure:
    fprintf(stderr, "%s\n", scr_status_string(status));
cleanup:
    free(rgb); free(planar); free(game); free(disk);
    return result;
}
