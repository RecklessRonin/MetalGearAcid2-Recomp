#ifndef MGA2_TEXTURE_EXPORT_H
#define MGA2_TEXTURE_EXPORT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t width, height;         /* of the stored picture */
    uint32_t *rgba;
    uint64_t hash;                  /* names its replacement: see card_mods.cpp */
} Mga2Picture;

/* Unpacks a zlib stream that holds exactly `size` bytes. */
int mga2_inflate(const uint8_t *from, size_t length, uint8_t *to, size_t size);
/* The number of pictures in a pack from the disc, or -1 when it is damaged. */
int mga2_texture_pack_count(const uint8_t *pack, uint32_t size);
/* Reads one picture of a pack; the caller frees rgba. Returns 0 when it is damaged and 2, without
 * a picture, when it is too large to be replaced. */
int mga2_texture_pack_read(const uint8_t *pack, uint32_t size, uint32_t index, Mga2Picture *out);

/* Reads one picture of one pack, "name.txp", of a stage on the disc; the caller frees rgba. */
int mga2_texture_from_disc(const char *stage, const char *pack, uint32_t index, Mga2Picture *out);

/* Writes the pictures on the disc to a folder, one folder for each pack. Without a folder, to
 * mods\textures\originals beside the settings. Files already there are kept. */
int mga2_texture_export(const char *folder);

#ifdef __cplusplus
}
#endif

#endif
