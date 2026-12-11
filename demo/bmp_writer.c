#include "bmp_writer.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static void bmp_put_le16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value & 255U);
    p[1] = (uint8_t)(value >> 8);
}

static void bmp_put_le32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value & 255U);
    p[1] = (uint8_t)((value >> 8) & 255U);
    p[2] = (uint8_t)((value >> 16) & 255U);
    p[3] = (uint8_t)(value >> 24);
}

int save_bmp_24(const uint32_t *canvas,
                int width,
                int height,
                const char *filename)
{
    uint8_t header[54] = { 0 };
    uint8_t buffer[256];
    size_t row_stride;
    size_t image_size;
    size_t padding;
    FILE *file;
    int y;

    if (canvas == NULL || filename == NULL || width <= 0 || height <= 0) {
        return -1;
    }
    if ((size_t)width > (SIZE_MAX - 3U) / 3U) {
        return -1;
    }
    row_stride = ((size_t)width * 3U + 3U) & ~(size_t)3U;
    padding = row_stride - (size_t)width * 3U;
    if ((size_t)height > (UINT32_MAX - 54U) / row_stride) {
        return -1;
    }
    image_size = row_stride * (size_t)height;

    header[0] = (uint8_t)'B';
    header[1] = (uint8_t)'M';
    bmp_put_le32(header + 2, (uint32_t)(54U + image_size));
    bmp_put_le32(header + 10, 54U);
    bmp_put_le32(header + 14, 40U); /* BITMAPINFOHEADER size. */
    bmp_put_le32(header + 18, (uint32_t)width);
    bmp_put_le32(header + 22, (uint32_t)height); /* Positive: bottom-up. */
    bmp_put_le16(header + 26, 1U);
    bmp_put_le16(header + 28, 24U);
    bmp_put_le32(header + 30, 0U); /* BI_RGB, no compression. */
    bmp_put_le32(header + 34, (uint32_t)image_size);
    bmp_put_le32(header + 38, 2835U); /* 72 DPI, informational only. */
    bmp_put_le32(header + 42, 2835U);

    file = fopen(filename, "wb");
    if (file == NULL) {
        return -1;
    }
    if (fwrite(header, 1U, sizeof(header), file) != sizeof(header)) {
        fclose(file);
        return -1;
    }

    /* A fixed 256-byte scratch buffer handles any width without malloc. */
    for (y = height; y > 0; --y) {
        const uint32_t *src = canvas +
            (size_t)(y - 1) * (size_t)width;
        int x = 0;

        while (x < width) {
            int count = width - x;
            int i;

            if ((size_t)count > sizeof(buffer) / 3U) {
                count = (int)(sizeof(buffer) / 3U);
            }
            for (i = 0; i < count; ++i) {
                uint32_t pixel = src[x + i];
                buffer[i * 3] = (uint8_t)(pixel & 255U);       /* B. */
                buffer[i * 3 + 1] = (uint8_t)((pixel >> 8) & 255U);
                buffer[i * 3 + 2] = (uint8_t)((pixel >> 16) & 255U);
            }
            if (fwrite(buffer, 3U, (size_t)count, file) != (size_t)count) {
                fclose(file);
                return -1;
            }
            x += count;
        }

        if (padding != 0U) {
            buffer[0] = 0;
            buffer[1] = 0;
            buffer[2] = 0;
            if (fwrite(buffer, 1U, padding, file) != padding) {
                fclose(file);
                return -1;
            }
        }
    }

    if (fclose(file) != 0) {
        return -1;
    }
    return 0;
}
