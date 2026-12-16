#ifndef AQUAFLOW_CORE_H
#define AQUAFLOW_CORE_H

#include <stdbool.h>

bool core_valid_household_id(const char *id);
bool core_valid_name(const char *name);
bool core_valid_reading(double reading);
bool core_valid_period(int month, int year);
double core_calculate_consumption(double previous, double current);
double core_calculate_bill(double consumption, double tier1, double tier2,
                           double tier3, double tier1_limit, double tier2_limit);
bool core_parse_double(const char *text, double *value);
bool core_parse_int(const char *text, int *value);

#endif
