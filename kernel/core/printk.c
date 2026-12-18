#include "printk.h"
#include "arch.h"

static wb_log_level_t g_min_log_level = WB_LOG_DEBUG;

void printk_init(void) {
    arch_serial_init();
}

void printk_set_level(wb_log_level_t min_level) {
    g_min_log_level = min_level;
}

static void print_uint(uint64_t value, uint32_t base, bool uppercase, int width, char pad_char) {
    char buf[65];
    const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    int idx = 0;

    if (value == 0) {
        buf[idx++] = '0';
    } else {
        while (value > 0) {
            buf[idx++] = digits[value % base];
            value /= base;
        }
    }

    while (idx < width) {
        buf[idx++] = pad_char;
    }

    while (idx > 0) {
        arch_serial_putc(buf[--idx]);
    }
}

static void print_int(int64_t value, int width, char pad_char) {
    if (value < 0) {
        arch_serial_putc('-');
        uint64_t abs_val = (uint64_t)(-(value + 1)) + 1ULL;
        print_uint(abs_val, 10, false, (width > 0) ? (width - 1) : 0, pad_char);
    } else {
        print_uint((uint64_t)value, 10, false, width, pad_char);
    }
}

void vprintk(const char *fmt, va_list args) {
    if (!fmt) {
        return;
    }

    for (const char *p = fmt; *p != '\0'; p++) {
        if (*p != '%') {
            arch_serial_putc(*p);
            continue;
        }

        p++;
        if (*p == '\0') {
            break;
        }

        bool left_align = false;
        if (*p == '-') {
            left_align = true;
            p++;
        }

        char pad_char = ' ';
        if (*p == '0') {
            pad_char = '0';
            p++;
        }

        int width = 0;
        while (*p >= '0' && *p <= '9') {
            width = width * 10 + (*p - '0');
            p++;
        }

        int long_count = 0;
        while (*p == 'l') {
            long_count++;
            p++;
        }

        switch (*p) {
            case '%':
                arch_serial_putc('%');
                break;
            case 'c': {
                char c = (char)va_arg(args, int);
                arch_serial_putc(c);
                break;
            }
            case 's': {
                const char *s = va_arg(args, const char *);
                const char *str = s ? s : "(null)";
                int len = 0;
                while (str[len] != '\0') {
                    len++;
                }
                if (!left_align) {
                    for (int i = len; i < width; i++) {
                        arch_serial_putc(' ');
                    }
                }
                arch_serial_puts(str);
                if (left_align) {
                    for (int i = len; i < width; i++) {
                        arch_serial_putc(' ');
                    }
                }
                break;
            }
            case 'd':
            case 'i': {
                int64_t val = (long_count >= 1) ? va_arg(args, int64_t) : (int64_t)va_arg(args, int);
                print_int(val, width, pad_char);
                break;
            }
            case 'u': {
                uint64_t val = (long_count >= 1) ? va_arg(args, uint64_t) : (uint64_t)va_arg(args, unsigned int);
                print_uint(val, 10, false, width, pad_char);
                break;
            }
            case 'x': {
                uint64_t val = (long_count >= 1) ? va_arg(args, uint64_t) : (uint64_t)va_arg(args, unsigned int);
                print_uint(val, 16, false, width, pad_char);
                break;
            }
            case 'X': {
                uint64_t val = (long_count >= 1) ? va_arg(args, uint64_t) : (uint64_t)va_arg(args, unsigned int);
                print_uint(val, 16, true, width, pad_char);
                break;
            }
            case 'p': {
                uint64_t val = (uint64_t)(uintptr_t)va_arg(args, void *);
                arch_serial_puts("0x");
                print_uint(val, 16, false, 16, '0');
                break;
            }
            default:
                arch_serial_putc('%');
                arch_serial_putc(*p);
                break;
        }
    }
}

void printk(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vprintk(fmt, args);
    va_end(args);
}

void printk_log(wb_log_level_t level, const char *fmt, ...) {
    if (level < g_min_log_level) {
        return;
    }

    const char *prefix = "[INFO] ";
    switch (level) {
        case WB_LOG_DEBUG: prefix = "[DEBUG] "; break;
        case WB_LOG_INFO:  prefix = "[INFO]  "; break;
        case WB_LOG_WARN:  prefix = "[WARN]  "; break;
        case WB_LOG_ERROR: prefix = "[ERROR] "; break;
    }

    arch_serial_puts(prefix);
    va_list args;
    va_start(args, fmt);
    vprintk(fmt, args);
    va_end(args);
}
