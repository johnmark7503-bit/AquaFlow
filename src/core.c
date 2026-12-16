#include "core.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

bool core_valid_household_id(const char *id) {
    if (!id || !*id || strlen(id) > 31) return false;
    for (const unsigned char *p = (const unsigned char *)id; *p; ++p) {
        if (!(isalnum(*p) || *p == '-' || *p == '_')) return false;
    }
    return true;
}

bool core_valid_name(const char *name) {
    return name && *name && strlen(name) <= 95;
}

bool core_valid_reading(double reading) {
    return reading >= 0.0 && reading <= 1000000000.0;
}

bool core_valid_period(int month, int year) {
    return month >= 1 && month <= 12 && year >= 2000 && year <= 9999;
}

double core_calculate_consumption(double previous, double current) {
    if (current < previous) return -1.0;
    return current - previous;
}

double core_calculate_bill(double consumption, double tier1, double tier2,
                           double tier3, double tier1_limit, double tier2_limit) {
    if (consumption <= 0.0) return 0.0;
    double amount = 0.0;
    double remaining = consumption;
    double first = remaining < tier1_limit ? remaining : tier1_limit;
    amount += first * tier1;
    remaining -= first;
    if (remaining > 0.0) {
        double second = remaining < (tier2_limit - tier1_limit)
                            ? remaining : (tier2_limit - tier1_limit);
        amount += second * tier2;
        remaining -= second;
    }
    if (remaining > 0.0) amount += remaining * tier3;
    return amount;
}

bool core_parse_double(const char *text, double *value) {
    if (!text || !value || !*text) return false;
    char *end = NULL;
    errno = 0;
    double parsed = strtod(text, &end);
    if (errno || end == text || *end != '\0') return false;
    *value = parsed;
    return true;
}

bool core_parse_int(const char *text, int *value) {
    if (!text || !value || !*text) return false;
    char *end = NULL;
    errno = 0;
    long parsed = strtol(text, &end, 10);
    if (errno || end == text || *end != '\0' || parsed < 0 || parsed > 2147483647L)
        return false;
    *value = (int)parsed;
    return true;
}
