#ifndef WINTERBRIDGE_PRINTK_H
#define WINTERBRIDGE_PRINTK_H

#include "types.h"

typedef enum {
    WB_LOG_DEBUG = 0,
    WB_LOG_INFO  = 1,
    WB_LOG_WARN  = 2,
    WB_LOG_ERROR = 3
} wb_log_level_t;

void printk_init(void);
void printk_set_level(wb_log_level_t min_level);
void printk(const char *fmt, ...);
void printk_log(wb_log_level_t level, const char *fmt, ...);
void vprintk(const char *fmt, va_list args);

#endif /* WINTERBRIDGE_PRINTK_H */
