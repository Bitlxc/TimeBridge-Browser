#include "scroll_view.h"

#include <stddef.h>
#include <string.h>

void tb_scroll_view(uint32_t *view,
                    int width,
                    int height,
                    const uint32_t *document,
                    int old_offset,
                    int new_offset)
{
    size_t row_bytes;
    int distance;

    if (old_offset == new_offset) {
        return;
    }

    row_bytes = (size_t)width * sizeof(*view);

    if (new_offset > old_offset) {
        /* Wheel down: pixels move toward the top; expose the bottom band. */
        distance = new_offset - old_offset;
        if (distance >= height) {
            memcpy(view,
                   document + (size_t)new_offset * (size_t)width,
                   row_bytes * (size_t)height);
            return;
        }

        memmove(view,
                view + (size_t)distance * (size_t)width,
                row_bytes * (size_t)(height - distance));
        memcpy(view + (size_t)(height - distance) * (size_t)width,
               document + (size_t)(new_offset + height - distance) *
                          (size_t)width,
               row_bytes * (size_t)distance);
    } else {
        /* Wheel up: pixels move down; expose the top band. */
        distance = old_offset - new_offset;
        if (distance >= height) {
            memcpy(view,
                   document + (size_t)new_offset * (size_t)width,
                   row_bytes * (size_t)height);
            return;
        }

        memmove(view + (size_t)distance * (size_t)width,
                view,
                row_bytes * (size_t)(height - distance));
        memcpy(view,
               document + (size_t)new_offset * (size_t)width,
               row_bytes * (size_t)distance);
    }
}
