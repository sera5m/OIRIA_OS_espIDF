#pragma once
/*
 * Sort by payload, then pick a service.
 * Given a mode and a size, walk the service list, keep the ones whose
 * transports can carry that mode, apply the size budget, estimate time
 * from TransmitterSpeeds, and rank fastest first.
 *
 * Does not send. The send path is a stub.
 */
#include "yap_payload.h"
#include "messanger_services.h"
#include <string.h>

typedef struct {
    msg_service_id_t         service;
    msg_comm_type_t          via;            /* best transport this service has for the payload */
    yap_Attatchment_compat_t compat;
    uint32_t                 est_seconds;
    bool                     needs_split;
    bool                     needs_override;
} yap_route_t;

static inline uint32_t yap_est_seconds(uint32_t bytes, uint32_t bps) {
    if (bps == 0) return 0xFFFFFFFFu;
    uint64_t bits = (uint64_t)bytes * 8u;
    uint32_t s = (uint32_t)((bits + bps - 1) / bps);
    return s == 0 ? 1 : s;
}

/* Best transport a service owns that can carry this mode. */
static inline bool yap_best_via(const msg_service_info_t *svc, OFV_Mode mode,
                                uint32_t size, msg_comm_type_t *out_via,
                                yap_Attatchment_compat_t *out_compat,
                                uint32_t *out_seconds) {
    const yap_payload_desc_t *pd = yap_payload_get(mode);
    if (!svc || !pd) return false;
    if (pd->max_hard_bytes && size > pd->max_hard_bytes) return false;

    bool found = false;
    uint32_t best_s = 0xFFFFFFFFu;
    msg_comm_type_t best = COMM_NONE;
    yap_Attatchment_compat_t best_c = YAP_NO;

    for (int c = 1; c < COMM_COUNT; ++c) {
        if ((svc->transports & (1u << c)) == 0) continue;
        yap_Attatchment_compat_t k = yap_compat[c][mode];
        if (k == YAP_NO) continue;
        uint32_t s = yap_est_seconds(size, TransmitterSpeeds[c].typical_bps);
        if (!found || s < best_s) {
            found = true;
            best = (msg_comm_type_t)c;
            best_c = k;
            best_s = s;
        }
    }
    if (!found) return false;
    if (out_via) *out_via = best;
    if (out_compat) *out_compat = best_c;
    if (out_seconds) *out_seconds = best_s;
    return true;
}

/*
 * Fill out[] with viable routes, sorted fastest first.
 * Returns the count written. max is the capacity of out.
 * STUB: does not send. Caller decides.
 */
static inline int yap_sort_routes(OFV_Mode mode, uint32_t size,
                                  yap_route_t *out, int max) {
    if (!out || max <= 0) return 0;
    const yap_payload_desc_t *pd = yap_payload_get(mode);
    if (!pd) return 0;

    int n = 0;
    /* Built-ins */
    for (int i = 0; i < SVC_COUNT && n < max; ++i) {
        const msg_service_info_t *svc = &builtin_services[i];
        msg_comm_type_t via;
        yap_Attatchment_compat_t k;
        uint32_t secs;
        if (!yap_best_via(svc, mode, size, &via, &k, &secs)) continue;
        out[n].service = svc->id;
        out[n].via = via;
        out[n].compat = k;
        out[n].est_seconds = secs;
        out[n].needs_override = (k == YAP_OVERRIDE);
        out[n].needs_split = (pd->split_chunk && size > pd->split_chunk);
        ++n;
    }
    /* User-registered internet services */
    for (size_t i = 0; i < user_services.size() && n < max; ++i) {
        const msg_service_info_t *svc = &user_services[i];
        msg_comm_type_t via;
        yap_Attatchment_compat_t k;
        uint32_t secs;
        if (!yap_best_via(svc, mode, size, &via, &k, &secs)) continue;
        out[n].service = svc->id;
        out[n].via = via;
        out[n].compat = k;
        out[n].est_seconds = secs;
        out[n].needs_override = (k == YAP_OVERRIDE);
        out[n].needs_split = (pd->split_chunk && size > pd->split_chunk);
        ++n;
    }

    /* Insertion sort by est_seconds. Small n. */
    for (int i = 1; i < n; ++i) {
        yap_route_t key = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].est_seconds > key.est_seconds) {
            out[j+1] = out[j];
            --j;
        }
        out[j+1] = key;
    }
    return n;
}
