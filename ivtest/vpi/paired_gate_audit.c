/* SPDX-License-Identifier: GPL-2.0-or-later */
#define AUDIT_LABEL "paired gate"
#define AUDIT_TAG "GATE"
#define AUDIT_PREFIX "gate"
#define AUDIT_CHECK_TYPE(s) (!strcmp(s,"setuphold") ? vpiSetupHold : !strcmp(s,"recrem") ? vpiRecrem : 0)
#define AUDIT_LIMIT_COUNT(t) 2
#include "setup_hold_audit.c"
