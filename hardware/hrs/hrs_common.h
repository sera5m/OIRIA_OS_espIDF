/*
 * hrs_common.h — hardware registration system
 *
 * Each peripheral drops an hrs_<name>.h next to its driver (or here).
 * The file contains one or more HRS_ENTRY lines.
 * scripts/gen_hw_regtable.py scans hardware/ and components/ recursively
 * for hrs_*.h (skipping hrs_common.h and directories starting with
 * _deprecated, build, or "."), in relative-path order, and regenerates
 * os_code/core/com/hardware_auto_regtable.{h,c} every build. It only
 * rewrites them when the contents change. Two entries with the same
 * device name stop the build with an error naming both files.
 *
 * Immutable table: the generated registry (const, compile-time).
 * Mutable table: g_device_table in device_table.c (runtime status).
 */
#pragma once

/* HRS_ENTRY(name, class, criticality, does, probe_fn)
   name:        C identifier, becomes the device name string
   class:       DEV_CLASS_*
   criticality: DEV_CRIT_*
   does:        short string, what the hardware does
   probe_fn:    esp_err_t (*)(void*) or NULL
*/
#define HRS_ENTRY(name, class_, crit, does, probe)
