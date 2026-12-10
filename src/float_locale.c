#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif

#include "float_locale.h"

#include <locale.h>
#include <stdatomic.h>
#include <stdio.h>

#ifdef _WIN32

static _locale_t c_numeric_locale;
static atomic_int locale_state = ATOMIC_VAR_INIT(0);

static int ensure_c_numeric_locale(void)
{
    int state = atomic_load_explicit(&locale_state, memory_order_acquire);

    if (state == 0) {
        int expected = 0;
        if (atomic_compare_exchange_strong_explicit(
                &locale_state, &expected, 1,
                memory_order_acq_rel, memory_order_acquire)) {
            c_numeric_locale = _create_locale(LC_NUMERIC, "C");
            atomic_store_explicit(&locale_state,
                                  c_numeric_locale != NULL ? 2 : -1,
                                  memory_order_release);
            state = c_numeric_locale != NULL ? 2 : -1;
        } else {
            state = expected;
        }
    }

    while (state == 1)
        state = atomic_load_explicit(&locale_state, memory_order_acquire);

    return state == 2;
}

int format_snprintf_c_locale(
    char *buffer,
    size_t capacity,
    const char *format,
    int precision,
    long double value)
{
    if (!ensure_c_numeric_locale())
        return -2;

    return _snprintf_l(buffer, capacity, format, c_numeric_locale,
                       precision, value);
}

#else

static locale_t c_numeric_locale;
static atomic_int locale_state = ATOMIC_VAR_INIT(0);

static int ensure_c_numeric_locale(void)
{
    int state = atomic_load_explicit(&locale_state, memory_order_acquire);

    if (state == 0) {
        int expected = 0;
        if (atomic_compare_exchange_strong_explicit(
                &locale_state, &expected, 1,
                memory_order_acq_rel, memory_order_acquire)) {
            c_numeric_locale = newlocale(LC_NUMERIC_MASK, "C",
                                         (locale_t)0);
            atomic_store_explicit(&locale_state,
                                  c_numeric_locale != (locale_t)0 ? 2 : -1,
                                  memory_order_release);
            state = c_numeric_locale != (locale_t)0 ? 2 : -1;
        } else {
            state = expected;
        }
    }

    while (state == 1)
        state = atomic_load_explicit(&locale_state, memory_order_acquire);

    return state == 2;
}

int format_snprintf_c_locale(
    char *buffer,
    size_t capacity,
    const char *format,
    int precision,
    long double value)
{
    locale_t previous;
    int result;

    if (!ensure_c_numeric_locale())
        return -2;

    previous = uselocale(c_numeric_locale);
    if (previous == (locale_t)0)
        return -2;

    result = snprintf(buffer, capacity, format, precision, value);

    if (uselocale(previous) == (locale_t)0)
        return -2;

    return result;
}

#endif
