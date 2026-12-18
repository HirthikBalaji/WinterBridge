#ifndef WINTERBRIDGE_TYPES_H
#define WINTERBRIDGE_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

#define WB_PAGE_SIZE 4096ULL
#define WB_PAGE_SHIFT 12

#define WB_ALIGN_UP(val, align)   (((val) + ((align) - 1)) & ~((align) - 1))
#define WB_ALIGN_DOWN(val, align) ((val) & ~((align) - 1))

#define WB_ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))

#define WB_UNUSED(x) ((void)(x))

#endif /* WINTERBRIDGE_TYPES_H */
